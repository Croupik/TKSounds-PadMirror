#include "EpFileClient.h"
#include "Midi/MidiBridge.h"

namespace pm::ep
{
    EpFileClient::~EpFileClient()
    {
        close();
    }

    juce::Result EpFileClient::open (const juce::String& preferredName)
    {
        close();

        auto pick = [&preferredName] (const juce::Array<juce::MidiDeviceInfo>& list)
        {
            for (auto& d : list)
                if (preferredName.isNotEmpty() && d.name == preferredName)
                    return d;
            for (auto& d : list)
                if (MidiBridge::looksLikeTargetDevice (d.name))
                    return d;
            return juce::MidiDeviceInfo();
        };

        const auto in = pick (juce::MidiInput::getAvailableDevices());
        const auto out = pick (juce::MidiOutput::getAvailableDevices());

        if (in.identifier.isEmpty() || out.identifier.isEmpty())
            return juce::Result::fail (juce::String::fromUTF8 ("device not found (usb midi)"));

        output = juce::MidiOutput::openDevice (out.identifier);
        if (output == nullptr)
            return juce::Result::fail (juce::String::fromUTF8 ("cannot open midi output: ") + out.name);

        input = juce::MidiInput::openDevice (in.identifier, this);
        if (input == nullptr)
        {
            output.reset();
            return juce::Result::fail (juce::String::fromUTF8 ("cannot open midi input: ") + in.name);
        }

        input->start();
        deviceName = out.name;
        return juce::Result::ok();
    }

    void EpFileClient::close()
    {
        if (input != nullptr)
            input->stop();
        input.reset();
        output.reset();
    }

    void EpFileClient::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
    {
        if (! m.isSysEx())
            return;

        const juce::ScopedLock sl (lock);
        int status = 0;
        std::vector<uint8_t> payload;
        std::string debug;
        const auto match = matchResponse (m.getSysExData(), (size_t) m.getSysExDataSize(), pendingId < 0 ? 0 : pendingId,
                                          status, payload, debug, pendingCommand);

        if (match == Match::debugFrame)
        {
            if (debugText.empty())
                debugText = debug;
            responseEvent.signal();
        }
        else if (match == Match::response && pendingId >= 0 && ! gotResponse)
        {
            gotResponse = true;
            pendingStatus = status;
            pendingPayload = std::move (payload);
            responseEvent.signal();
        }
        else if (match == Match::none && onUnsolicited != nullptr)
        {
            onUnsolicited (m.getSysExData(), (size_t) m.getSysExDataSize());
        }
    }

    juce::Result EpFileClient::preflight (int ms)
    {
        if (output == nullptr)
            return juce::Result::fail ("port closed");

        juce::Thread::sleep (ms);
        const juce::ScopedLock sl (lock);
        if (! debugText.empty())
            return juce::Result::fail (juce::String::fromUTF8 ("device reports an error (")
                                       + juce::String (debugText).trim()
                                       + juce::String::fromUTF8 (") - power-cycle the device"));
        return juce::Result::ok();
    }

    juce::Result EpFileClient::request (const std::vector<uint8_t>& raw, std::vector<uint8_t>& payload, int timeoutMs, uint8_t command)
    {
        if (output == nullptr)
            return juce::Result::fail ("port closed");

        int id;
        {
            const juce::ScopedLock sl (lock);
            if (! debugText.empty())
                return juce::Result::fail (juce::String::fromUTF8 ("device reports an error: ") + juce::String (debugText).trim());
            id = nextRequestId++ & 0x0FFF;
            pendingId = id;
            pendingCommand = command;
            gotResponse = false;
            pendingPayload.clear();
            responseEvent.reset();
        }

        const auto frame = buildFileRequest (id, raw, product.load(), command);
        output->sendMessageNow (juce::MidiMessage (frame.data(), (int) frame.size()));

        const bool signalled = responseEvent.wait (timeoutMs);

        const juce::ScopedLock sl (lock);
        pendingId = -1;

        if (! debugText.empty())
            return juce::Result::fail (juce::String::fromUTF8 ("device reports an error (") + juce::String (debugText).trim()
                                       + juce::String::fromUTF8 (") - aborted; power-cycle the device"));

        if (! signalled || ! gotResponse)
            return juce::Result::fail (juce::String::fromUTF8 ("no response from device"));

        if (pendingStatus != 0)
        {
            const juce::String reason (juce::CharPointer_UTF8 ((const char*) pendingPayload.data()), pendingPayload.size());
            return juce::Result::fail (juce::String::fromUTF8 ("device rejected: ") + reason.trim());
        }

        payload = pendingPayload;
        return juce::Result::ok();
    }

    juce::Result EpFileClient::greet (juce::String& info)
    {
        std::vector<uint8_t> p;
        auto r = request ({}, p, 2000, cmdGreet);
        if (r.failed())
            return r;
        std::string text;
        for (auto b : p)
            if (b >= 0x20 && b < 0x7F)
                text += (char) b;
        info = juce::String (text);
        return juce::Result::ok();
    }

    juce::Result EpFileClient::init (bool write, int* chunkSize)
    {
        std::vector<uint8_t> p;
        auto r = request (fileInit (write), p);
        if (r.wasOk() && chunkSize != nullptr)
        {
            int c = 0;
            if (p.size() >= 5)
                c = (p[1] << 24) | (p[2] << 16) | (p[3] << 8) | p[4];
            *chunkSize = c > 0 ? c : 512;
        }
        return r;
    }

    juce::Result EpFileClient::listSounds (std::vector<Node>& out)
    {
        return listChildren (soundsNode, out);
    }

    juce::Result EpFileClient::listChildren (int node, std::vector<Node>& out)
    {
        out.clear();
        for (int page = 0; page < 200; ++page)
        {
            std::vector<uint8_t> p;
            auto r = request (listNodes (page, node), p);
            if (r.failed())
                return r;
            if (! parseListPage (p, page, out))
                break;
        }
        return juce::Result::ok();
    }

    juce::Result EpFileClient::getMetadata (int fid, const std::string& key, std::string& json)
    {
        json.clear();
        for (int page = 0; page < 64; ++page)
        {
            std::vector<uint8_t> p;
            auto r = request (metadataGet (fid, page, key), p);
            if (r.failed())
                return r;
            if (p.size() <= 2)
                break;
            for (size_t i = 2; i < p.size() && p[i] != 0; ++i)
                json.push_back ((char) p[i]);
            if (p.back() == 0)
                break;
        }
        return juce::Result::ok();
    }

    juce::Result EpFileClient::setMetadata (int fid, const std::string& json)
    {
        std::vector<uint8_t> p;
        return request (metadataSet (fid, json), p);
    }

    juce::Result EpFileClient::activeProjectFid (int& fid)
    {
        std::string json;
        auto r = getMetadata (projectsNode, "active", json);
        if (r.failed())
            return r;

        fid = (int) jsonNumber (json, "active", -1);
        if (fid < projectFid (1) || fid > projectFid (99) || (fid - 3000) % 1000 != 0)
            return juce::Result::fail ("unknown active project: " + juce::String (json));
        return juce::Result::ok();
    }

    juce::Result EpFileClient::deleteSound (int slot)
    {
        if (slot < minDeviceSlot || slot > maxDeviceSlot)
            return juce::Result::fail ("slot out of range");
        std::vector<uint8_t> p;
        return request ({ 0x06, (uint8_t) (slot >> 8), (uint8_t) (slot & 0xFF) }, p);   // jak "delete" w Sample Tool (sprawdzone na OS 2.6)
    }

    juce::Result EpFileClient::play (int fid)
    {
        std::vector<uint8_t> p;
        return request (playFile (fid), p);
    }

    juce::Result EpFileClient::writeSound (int slot, const std::vector<uint8_t>& pcm, const std::string& name, PageProgress progress)
    {
        if (slot < minDeviceSlot || slot > maxDeviceSlot)
            return juce::Result::fail ("slot out of range 1-999");

        int chunk = 512;
        auto r = init (true, &chunk);
        if (r.failed())
            return r;

        const int perPage = putPayloadBytes (chunk);
        char nodeName[16];
        std::snprintf (nodeName, sizeof (nodeName), "%03d.pcm", slot);

        std::vector<uint8_t> p;
        r = request (putOpen (slot, soundsNode, (uint32_t) pcm.size(), nodeName), p, 15000);
        if (r.failed())
            return r;

        int page = 0;
        for (size_t offset = 0; offset < pcm.size(); offset += (size_t) perPage, ++page)
        {
            const size_t n = juce::jmin ((size_t) perPage, pcm.size() - offset);
            r = request (putData (page, pcm.data() + offset, n), p, 15000);
            if (r.failed())
                return juce::Result::fail (r.getErrorMessage() + juce::String::fromUTF8 (" (page ") + juce::String (page) + ")");

            if (progress != nullptr)
                progress ((float) (offset + n) / (float) juce::jmax ((size_t) 1, pcm.size()));
            juce::Thread::sleep (6);
        }

        r = request (putData (page, nullptr, 0), p, 15000);    // pusta strona = koniec pliku
        if (r.failed())
            return r;

        juce::Thread::sleep (50);
        r = init (true);
        if (r.failed())
            return r;

        auto meta = [] (const std::string& n)
        {
            return "{\"samplerate\":" + std::to_string (deviceSampleRate)
                 + ",\"channels\":1,\"format\":\"s16\",\"name\":\"" + n + "\"}";
        };
        r = setMetadata (slot, meta (sanitizeName (name)));
        if (r.failed())    // nazwa odrzucona: sampel i tak ma mieć format i dać się przypisać
            r = setMetadata (slot, meta ("slot " + std::to_string (slot)));
        return r;
    }

    juce::Result EpFileClient::writeProject (int project, const std::vector<uint8_t>& tar)
    {
        if (project < projectFid (1) || project > projectFid (99) || (project - 3000) % 1000 != 0 || tar.empty())
            return juce::Result::fail ("bad project");

        int chunk = 512;
        auto r = init (true, &chunk);
        if (r.failed())
            return r;

        const int perPage = putPayloadBytes (chunk);
        char nodeName[8];
        std::snprintf (nodeName, sizeof (nodeName), "%02d", (project - 3000) / 1000 + 1);

        std::vector<uint8_t> p;
        r = request (putOpen (project, projectsNode, (uint32_t) tar.size(), nodeName, 0x06), p, 15000);
        if (r.failed())
            return juce::Result::fail ("project open: " + r.getErrorMessage());

        int page = 0;
        for (size_t offset = 0; offset < tar.size(); offset += (size_t) perPage, ++page)
        {
            const size_t n = juce::jmin ((size_t) perPage, tar.size() - offset);
            r = request (putData (page, tar.data() + offset, n), p, 15000);
            if (r.failed())
                return juce::Result::fail (r.getErrorMessage() + juce::String::fromUTF8 (" (page ") + juce::String (page) + ")");
            juce::Thread::sleep (6);
        }

        r = request (putData (page, nullptr, 0), p, 15000);
        if (r.failed())
            return r;
        juce::Thread::sleep (50);
        return init (false);
    }

    juce::Result EpFileClient::readFile (int fid, std::vector<uint8_t>& data, PageProgress progress)
    {
        // Zawsze do końca pliku: odczyt przerwany w połowie zawiesza urządzenie przy następnym otwarciu (err 8200, OS 2.6.1).
        data.clear();
        std::vector<uint8_t> p;
        auto r = request (getOpen (fid), p);
        if (r.failed())
            return r;
        if (p.size() < 7)
            return juce::Result::fail (juce::String::fromUTF8 ("unexpected response to file open"));

        const uint32_t size = ((uint32_t) p[3] << 24) | ((uint32_t) p[4] << 16) | ((uint32_t) p[5] << 8) | p[6];
        if (size > 64u * 1024u * 1024u)
            return juce::Result::fail ("file too large");
        data.reserve (size);

        for (int page = 0; data.size() < size; ++page)
        {
            r = request (getData (page), p);
            if (r.failed())
                return r;
            if (p.size() <= 2 || ((p[0] << 8) | p[1]) != page)
                return juce::Result::fail (juce::String::fromUTF8 ("bad read page ") + juce::String (page));
            const size_t n = juce::jmin (p.size() - 2, (size_t) size - data.size());
            data.insert (data.end(), p.begin() + 2, p.begin() + 2 + (std::ptrdiff_t) n);
            if (progress != nullptr)
                progress ((float) data.size() / (float) juce::jmax (1u, size));
        }
        return juce::Result::ok();
    }

    juce::Result EpFileClient::padSlot (int projectFileId, int pad, int& slot)
    {
        std::string json;
        auto r = getMetadata (padFid (projectFileId, pad), "sym", json);
        slot = r.wasOk() ? (int) jsonNumber (json, "sym", 0) : 0;
        return r;
    }

    juce::Result EpFileClient::assignPad (int projectFileId, int pad, int slot)
    {
        if (! isValidPad (pad))
            return juce::Result::fail ("pad out of range");
        return setMetadata (padFid (projectFileId, pad), "{\"sym\":" + std::to_string (slot) + "}");
    }
}
