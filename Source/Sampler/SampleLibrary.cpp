#include "SampleLibrary.h"

namespace pm
{
    const juce::Identifier SampleLibrary::treeType ("Pads");

    namespace
    {
        const juce::Identifier padTag ("Pad"), indexAttr ("index"), pathAttr ("path"), gainAttr ("gainDb"),
                               panAttr ("pan"), pitchAttr ("pitch"), gateAttr ("gate"), outputAttr ("output"),
                               characterAttr ("character"), slotAttr ("deviceSlot"),
                               trimStartAttr ("trimStart"), trimEndAttr ("trimEnd"), attackAttr ("attack"),
                               releaseAttr ("release"), chokeAttr ("choke");

        constexpr double retireDelayMs = 3000.0;
    }

    SampleLibrary::SampleLibrary() : juce::Thread ("PadMirror sample loader")
    {
        formats.registerBasicFormats();
        resetToDefaults();
        startThread (juce::Thread::Priority::normal);
        startTimer (1000);
    }

    SampleLibrary::~SampleLibrary()
    {
        stopTimer();
        signalThreadShouldExit();
        notify();
        stopThread (4000);

        for (auto& s : slots)
            s.current.store (nullptr, std::memory_order_release);

        const juce::ScopedLock sl (poolLock);
        retired.clear();
        pool.clear();
    }

    bool SampleLibrary::isSupportedFile (const juce::String& path)
    {
        const auto ext = juce::File (path).getFileExtension().toLowerCase();
        return ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac";
    }

    void SampleLibrary::resetToDefaults()
    {
        for (int pad = 0; pad < numPads; ++pad)
        {
            auto& s = slots[(size_t) pad].settings;
            s.gainDb = 0.0f;
            s.pan = 0.0f;
            s.pitch = 0.0f;
            s.gate = 0;
            s.output = defaultOutputForPad (pad);
            s.character = 0;
            s.deviceSlot = 0;
            s.trimStart = 0.0f;
            s.trimEnd = 1.0f;
            s.attack = 0;
            s.release = 255;
            s.choke = 0;
        }
    }

    void SampleLibrary::notifyChange()
    {
        sendChangeMessage();   // asynchronicznie na wątku wiadomości
    }

    void SampleLibrary::loadFile (int pad, const juce::File& file, bool keepTrim)
    {
        if (! isValidPad (pad))
            return;

        if (! keepTrim)    // nowy sampel = cały sampel
        {
            slots[(size_t) pad].settings.trimStart = 0.0f;
            slots[(size_t) pad].settings.trimEnd = 1.0f;
            slots[(size_t) pad].settings.attack = 0;     // obwiednia / dławienie z urządzenia - tylko dla sampli z urządzenia
            slots[(size_t) pad].settings.release = 255;
            slots[(size_t) pad].settings.choke = 0;
        }

        {
            const juce::ScopedLock sl (infoLock);
            auto& slot = slots[(size_t) pad];
            ++slot.generation;
            slot.info.state = PadState::loading;
            slot.info.path = file.getFullPathName();
            slot.info.name = file.getFileNameWithoutExtension();
            slot.info.error.clear();
            jobs.add ({ pad, file, slot.generation });
        }

        notify();
        notifyChange();
    }

    void SampleLibrary::clearPad (int pad)
    {
        if (! isValidPad (pad))
            return;

        {
            const juce::ScopedLock sl (infoLock);
            auto& slot = slots[(size_t) pad];
            ++slot.generation;
            slot.info = {};
        }

        install (pad, nullptr);
        notifyChange();
    }

    SampleLibrary::PadInfo SampleLibrary::getPadInfo (int pad) const
    {
        const juce::ScopedLock sl (infoLock);
        return isValidPad (pad) ? slots[(size_t) pad].info : PadInfo {};
    }

    void SampleLibrary::setSampleNow (int pad, SampleData::Ptr data)
    {
        {
            const juce::ScopedLock sl (infoLock);
            auto& slot = slots[(size_t) pad];
            ++slot.generation;
            slot.info.state = data != nullptr ? PadState::loaded : PadState::empty;
            slot.info.name = data != nullptr ? data->name : juce::String();
            slot.info.lengthSeconds = data != nullptr ? data->getLengthSeconds() : 0.0;
        }

        install (pad, data);
    }

    void SampleLibrary::install (int pad, SampleData::Ptr data)
    {
        const juce::ScopedLock sl (poolLock);

        if (data != nullptr)
            pool.add (data);

        auto* old = slots[(size_t) pad].current.exchange (data.get(), std::memory_order_acq_rel);

        if (old != nullptr)
            retired.add ({ old, juce::Time::getMillisecondCounterHiRes() });
    }

    void SampleLibrary::timerCallback()
    {
        // Zwalnianie starych sampli: tylko gdy trzyma je wyłącznie pula (żaden głos) i po czasie karencji.
        juce::ReferenceCountedArray<SampleData> toFree;
        const auto now = juce::Time::getMillisecondCounterHiRes();

        {
            const juce::ScopedLock sl (poolLock);

            for (int i = retired.size(); --i >= 0;)
            {
                auto r = retired.getReference (i);
                bool stillInstalled = false;

                for (auto& s : slots)
                    stillInstalled = stillInstalled || s.current.load (std::memory_order_acquire) == r.data;

                if (stillInstalled)
                {
                    retired.remove (i);   // ten sam sampel wrócił na pad
                    continue;
                }

                if (now - r.since > retireDelayMs && r.data->getReferenceCount() == 1)
                {
                    toFree.add (r.data);
                    pool.removeObject (r.data);
                    retired.remove (i);
                }
            }
        }

        toFree.clear();   // faktyczne usunięcie poza blokadą
    }

    void SampleLibrary::run()
    {
        while (! threadShouldExit())
        {
            Job job { -1, {}, 0 };

            {
                const juce::ScopedLock sl (infoLock);
                if (! jobs.isEmpty())
                    job = jobs.removeAndReturn (0);
            }

            if (job.pad < 0)
            {
                wait (500);
                continue;
            }

            {
                const juce::ScopedLock sl (infoLock);
                if (slots[(size_t) job.pad].generation != job.generation)
                    continue;   // użytkownik w międzyczasie wrzucił inny plik
            }

            juce::String error;
            auto data = SampleData::loadFromFile (job.file, formats, error);

            {
                const juce::ScopedLock sl (infoLock);
                auto& slot = slots[(size_t) job.pad];

                if (slot.generation != job.generation)
                    continue;

                if (data != nullptr)
                {
                    slot.info.state = PadState::loaded;
                    slot.info.name = data->name;
                    slot.info.lengthSeconds = data->getLengthSeconds();
                    slot.info.error.clear();
                }
                else
                {
                    slot.info.state = job.file.existsAsFile() ? PadState::error : PadState::missing;
                    slot.info.error = error;
                    slot.info.lengthSeconds = 0.0;
                }
            }

            install (job.pad, data);
            notifyChange();
        }
    }

    juce::ValueTree SampleLibrary::toValueTree() const
    {
        juce::ValueTree tree (treeType);

        for (int pad = 0; pad < numPads; ++pad)
        {
            const auto& s = slots[(size_t) pad].settings;
            juce::ValueTree p (padTag);
            p.setProperty (indexAttr, pad, nullptr);
            p.setProperty (pathAttr, getPadInfo (pad).path, nullptr);
            p.setProperty (gainAttr, s.gainDb.load(), nullptr);
            p.setProperty (panAttr, s.pan.load(), nullptr);
            p.setProperty (pitchAttr, s.pitch.load(), nullptr);
            p.setProperty (gateAttr, s.gate.load(), nullptr);
            p.setProperty (outputAttr, s.output.load(), nullptr);
            p.setProperty (characterAttr, s.character.load(), nullptr);
            p.setProperty (slotAttr, s.deviceSlot.load(), nullptr);
            p.setProperty (trimStartAttr, s.trimStart.load(), nullptr);
            p.setProperty (trimEndAttr, s.trimEnd.load(), nullptr);
            p.setProperty (attackAttr, s.attack.load(), nullptr);
            p.setProperty (releaseAttr, s.release.load(), nullptr);
            p.setProperty (chokeAttr, s.choke.load(), nullptr);
            tree.appendChild (p, nullptr);
        }

        return tree;
    }

    void SampleLibrary::fromValueTree (const juce::ValueTree& tree)
    {
        resetToDefaults();

        std::array<juce::String, numPads> paths;

        for (const auto& p : tree)
        {
            if (! p.hasType (padTag))
                continue;

            const int pad = p.getProperty (indexAttr, -1);
            if (! isValidPad (pad))
                continue;

            auto& s = slots[(size_t) pad].settings;
            s.gainDb = juce::jlimit (-48.0f, 12.0f, (float) p.getProperty (gainAttr, 0.0f));
            s.pan = juce::jlimit (-1.0f, 1.0f, (float) p.getProperty (panAttr, 0.0f));
            s.pitch = juce::jlimit (-24.0f, 24.0f, (float) p.getProperty (pitchAttr, 0.0f));
            s.gate = (int) p.getProperty (gateAttr, 0) != 0 ? 1 : 0;
            s.output = juce::jlimit (0, numAuxOutputs, (int) p.getProperty (outputAttr, defaultOutputForPad (pad)));
            s.character = juce::jlimit (0, numCharacterRates, (int) p.getProperty (characterAttr, 0));
            s.deviceSlot = juce::jlimit (0, maxDeviceSlot, (int) p.getProperty (slotAttr, 0));
            s.trimStart = juce::jlimit (0.0f, 1.0f, (float) p.getProperty (trimStartAttr, 0.0f));
            s.trimEnd = juce::jlimit (s.trimStart.load(), 1.0f, (float) p.getProperty (trimEndAttr, 1.0f));
            s.attack = juce::jlimit (0, 255, (int) p.getProperty (attackAttr, 0));
            s.release = juce::jlimit (0, 255, (int) p.getProperty (releaseAttr, 255));
            s.choke = (int) p.getProperty (chokeAttr, 0) != 0 ? 1 : 0;
            paths[(size_t) pad] = p.getProperty (pathAttr).toString();
        }

        // Pliki ładujemy w tle; brakujący plik zostawia ścieżkę (zapisze się dalej) i stan "missing".
        for (int pad = 0; pad < numPads; ++pad)
        {
            const auto& path = paths[(size_t) pad];

            if (path.isEmpty() || ! juce::File::isAbsolutePath (path))
            {
                clearPad (pad);
                continue;
            }

            if (juce::File (path).existsAsFile())
            {
                loadFile (pad, juce::File (path), true);
            }
            else
            {
                {
                    const juce::ScopedLock sl (infoLock);
                    auto& slot = slots[(size_t) pad];
                    ++slot.generation;
                    slot.info.state = PadState::missing;
                    slot.info.path = path;
                    slot.info.name = juce::File (path).getFileNameWithoutExtension();
                    slot.info.error = "file not found";
                    slot.info.lengthSeconds = 0.0;
                }
                install (pad, nullptr);
            }
        }

        notifyChange();
    }
}
