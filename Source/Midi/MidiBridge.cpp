#include "MidiBridge.h"
#include "PreciseTime.h"

namespace pm
{
    namespace
    {
        juce::String pl (const char* utf8) { return juce::String::fromUTF8 (utf8); }

        const juce::MidiDeviceInfo* findById (const juce::Array<juce::MidiDeviceInfo>& list, const juce::String& id)
        {
            for (auto& d : list)
                if (d.identifier == id)
                    return &d;
            return nullptr;
        }

        const juce::MidiDeviceInfo* findByName (const juce::Array<juce::MidiDeviceInfo>& list, const juce::String& name)
        {
            for (auto& d : list)
                if (d.name == name)
                    return &d;
            return nullptr;
        }

        juce::String busyMessage (const juce::String& name)
        {
            return pl ("Cannot open port \"") + name
                 + pl ("\". On Windows a MIDI port can usually be opened by one program only: disable this device "
                       "as a MIDI output in the DAW settings (FL Studio: Options > MIDI settings > Output) "
                       "or switch midi out to \"host\".");
        }
    }

    MidiBridge::MidiBridge() = default;

    MidiBridge::~MidiBridge()
    {
        closeInput();
        closePort();
    }

    juce::String MidiBridge::getInputMessage() const
    {
        const juce::ScopedLock sl (infoLock);
        return inputMessage;
    }

    void MidiBridge::closeInput()
    {
        if (input != nullptr)
            input->stop();

        input.reset();
        inputForDevice.clear();
        inputOpen.store (false, std::memory_order_release);
    }

    void MidiBridge::updateInput (bool wanted, const juce::String& deviceName)
    {
        if (! wanted || deviceName.isEmpty())
        {
            closeInput();
            const juce::ScopedLock sl (infoLock);
            inputMessage.clear();
            failedInputName.clear();
            return;
        }

        if (input != nullptr && inputForDevice == deviceName)
            return;

        closeInput();

        // Wejście tego samego urządzenia: ta sama nazwa, a gdy jej nie ma - pierwsze rozpoznane po nazwie.
        juce::MidiDeviceInfo target;
        for (auto& d : juce::MidiInput::getAvailableDevices())
            if (d.name == deviceName || (target.identifier.isEmpty() && looksLikeTargetDevice (d.name)))
                target = d;

        juce::String msg;

        if (target.identifier.isEmpty())
            msg = pl ("midi in: no device input");
        else if (auto in = juce::MidiInput::openDevice (target.identifier, &inputCallback))
        {
            in->start();
            input = std::move (in);
            inputForDevice = deviceName;
            inputOpen.store (true, std::memory_order_release);
            msg = pl ("midi in: ") + target.name;
        }
        else
        {
            msg = pl ("midi in busy - disable the device input in the DAW MIDI settings");
        }

        const juce::ScopedLock sl (infoLock);
        inputMessage = msg;
    }

    bool MidiBridge::looksLikeTargetDevice (const juce::String& deviceName)
    {
        const auto n = deviceName.toLowerCase().removeCharacters (" _-.");
        return n.contains ("ep133") || n.contains ("ep1320") || n.contains ("ep40") || n.contains ("koii")
                || n.contains ("riddim") || n.contains ("medieval");
    }

    juce::Array<juce::MidiDeviceInfo> MidiBridge::getDevices() const
    {
        const juce::ScopedLock sl (infoLock);
        return devices;
    }

    MidiBridge::Status MidiBridge::getStatus() const
    {
        const juce::ScopedLock sl (infoLock);
        return { state, selectedName, message };
    }

    juce::String MidiBridge::getSelectedName() const
    {
        const juce::ScopedLock sl (infoLock);
        return selectedName;
    }

    juce::String MidiBridge::getSelectedIdentifier() const
    {
        const juce::ScopedLock sl (infoLock);
        return selectedIdentifier;
    }

    void MidiBridge::restoreSelection (const juce::String& identifier, const juce::String& name, bool shouldAutoDetect)
    {
        {
            const juce::ScopedLock sl (infoLock);
            selectedIdentifier = identifier;
            selectedName = name;
            autoDetect = shouldAutoDetect;
            userChoseNone = identifier.isEmpty() && name.isEmpty() && ! shouldAutoDetect;
            lastFailedIdentifier.clear();
        }

        closePort();
        refresh();
    }

    void MidiBridge::setAutoDetect (bool shouldAutoDetect)
    {
        {
            const juce::ScopedLock sl (infoLock);
            autoDetect = shouldAutoDetect;
            if (shouldAutoDetect)
                userChoseNone = false;
        }
        refresh();
    }

    void MidiBridge::setPortWanted (bool shouldBeOpen)
    {
        {
            const juce::ScopedLock sl (infoLock);
            if (portWanted == shouldBeOpen)
                return;
            portWanted = shouldBeOpen;
            lastFailedIdentifier.clear();
        }

        if (! shouldBeOpen)
            closePort();

        refresh();
    }

    void MidiBridge::setInputWanted (bool shouldBeOpen)
    {
        {
            const juce::ScopedLock sl (infoLock);
            if (inputWanted == shouldBeOpen)
                return;
            inputWanted = shouldBeOpen;
        }

        refresh();
    }

    bool MidiBridge::selectDevice (const juce::String& identifier)
    {
        const auto list = juce::MidiOutput::getAvailableDevices();

        {
            const juce::ScopedLock sl (infoLock);
            devices = list;
            selectedIdentifier = identifier;
            selectedName = identifier.isEmpty() ? juce::String() : [&] {
                auto* d = findById (list, identifier);
                return d != nullptr ? d->name : juce::String();
            }();
            userChoseNone = identifier.isEmpty();
            lastFailedIdentifier.clear();
        }

        closePort();
        refresh();
        return isOpen();
    }

    void MidiBridge::refresh()
    {
        const auto list = juce::MidiOutput::getAvailableDevices();
        const auto now = hiResNowMs();

        juce::MidiDeviceInfo target;
        bool haveTarget = false, wanted = true, inWanted = true;
        juce::String openId;

        {
            const juce::ScopedLock sl (infoLock);
            devices = list;
            wanted = portWanted;
            inWanted = inputWanted;

            if (selectedIdentifier.isNotEmpty() || selectedName.isNotEmpty())
            {
                auto* d = findById (list, selectedIdentifier);
                if (d == nullptr && selectedName.isNotEmpty())
                    d = findByName (list, selectedName);

                if (d != nullptr)
                {
                    target = *d;
                    haveTarget = true;
                    selectedIdentifier = d->identifier;
                    selectedName = d->name;
                }
            }
            else if (autoDetect && ! userChoseNone)
            {
                for (auto& d : list)
                {
                    if (looksLikeTargetDevice (d.name))
                    {
                        target = d;
                        haveTarget = true;
                        selectedIdentifier = d.identifier;
                        selectedName = d.name;
                        break;
                    }
                }
            }
        }

        {
            const juce::ScopedLock sl (portLock);
            if (port != nullptr)
                openId = port->getIdentifier();
        }

        if (! wanted)
        {
            closePort();
            updateInput (inWanted && haveTarget, haveTarget ? target.name : juce::String());
            const juce::ScopedLock sl (infoLock);
            state = State::off;
            message = "midi idzie przez hosta (port zwolniony dla DAW-a)";
            return;
        }

        if (openId.isNotEmpty() && (! haveTarget || openId != target.identifier))
        {
            closePort();     // urządzenie odłączone albo zmieniony wybór
            openId.clear();
        }

        if (openId.isEmpty() && haveTarget)
        {
            bool retry = true;
            {
                const juce::ScopedLock sl (infoLock);
                retry = ! (lastFailedIdentifier == target.identifier && now - lastFailedOpenMs < 5000.0);
            }

            if (retry && ! openPort (target))
            {
                const juce::ScopedLock sl (infoLock);
                lastFailedIdentifier = target.identifier;
                lastFailedOpenMs = now;
            }
        }

        updateInput (inWanted && haveTarget, haveTarget ? target.name : juce::String());

        const juce::ScopedLock sl (infoLock);

        if (isOpen())
        {
            state = State::connected;
            message = pl ("connected: ") + selectedName;
            lastFailedIdentifier.clear();
        }
        else if (haveTarget)
        {
            state = State::busy;
            message = busyMessage (target.name);
        }
        else if (selectedName.isNotEmpty())
        {
            state = State::missing;
            message = pl ("device \"") + selectedName + pl ("\" is not connected - the mirror keeps working on its own");
        }
        else
        {
            state = State::off;
            message = autoDetect ? pl ("device not found - mirror only") : pl ("no midi port selected");
        }
    }

    bool MidiBridge::openPort (const juce::MidiDeviceInfo& info)
    {
        auto newPort = juce::MidiOutput::openDevice (info.identifier);

        if (newPort == nullptr)
            return false;

        {
            const juce::ScopedLock sl (portLock);
            port = std::move (newPort);
            portOpen.store (true, std::memory_order_release);
        }

        connectionGeneration.fetch_add (1, std::memory_order_acq_rel);
        return true;
    }

    void MidiBridge::closePort()
    {
        std::unique_ptr<juce::MidiOutput> old;

        {
            const juce::ScopedLock sl (portLock);
            portOpen.store (false, std::memory_order_release);
            old = std::move (port);
        }

        old.reset();   // zamknięcie poza blokadą
    }

    void MidiBridge::setTestSink (TestSink sink)
    {
        const juce::ScopedLock sl (portLock);
        testSink = std::move (sink);
        portOpen.store (testSink != nullptr || port != nullptr, std::memory_order_release);
        connectionGeneration.fetch_add (1, std::memory_order_acq_rel);
    }

    bool MidiBridge::sendNow (const uint8_t* bytes, int size)
    {
        const juce::ScopedLock sl (portLock);

        if (testSink != nullptr && size > 0)
        {
            testSink (bytes, size);
            return true;
        }

        if (port == nullptr || size <= 0)
            return false;

        juce::MidiMessage msg;

        switch (size)
        {
            case 1:  msg = juce::MidiMessage (bytes[0]); break;
            case 2:  msg = juce::MidiMessage (bytes[0], bytes[1]); break;
            default: msg = juce::MidiMessage (bytes[0], bytes[1], bytes[2]); break;
        }

        return port->sendMessageNow (msg);
    }
}
