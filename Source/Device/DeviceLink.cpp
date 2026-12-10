#include "DeviceLink.h"
#include "EpFileClient.h"
#include "EpAudio.h"
#include <set>

namespace pm
{
    /** Porty urządzenia otwarte na czas pracy (jedna sesja systemu plików naraz). */
    class EpFileClientHolder
    {
    public:
        ep::EpFileClient client;
        bool ready = false;
    };

    namespace
    {
        juce::String padName (int pad)
        {
            return juce::String::charToString ((juce::juce_wchar) groupLetter (groupOfPad (pad))) + " " + padLabel (indexInGroup (pad));
        }

        constexpr double pollIntervalMs = 2000.0;
        constexpr double retryIntervalMs = 5000.0;
    }

    DeviceLink::DeviceLink() : juce::Thread ("PadMirror device link"), client (std::make_unique<EpFileClientHolder>())
    {
        startThread (juce::Thread::Priority::low);
    }

    DeviceLink::~DeviceLink()
    {
        signalThreadShouldExit();
        wake.signal();
        stopThread (30000);    // przerwanie w połowie pliku zostawia urządzenie w złym stanie - czekamy na koniec
    }

    void DeviceLink::setSysexProduct (uint8_t product)
    {
        client->client.setProduct (product);
    }

    juce::File DeviceLink::getCacheFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("TKSounds").getChildFile ("PadMirror").getChildFile ("DeviceSamples");
    }

    //==============================================================================================
    void DeviceLink::enqueue (const Job& job)
    {
        {
            const juce::ScopedLock sl (lock);
            for (auto& j : jobs)
                if (j.pad == job.pad)
                {
                    // ten pad już czeka: nowsze przycięcie wygrywa, upload zostaje uploadem
                    if (job.trimOnly && ! j.clearOnly)
                    {
                        // tylko metadane: dopisz do czekającego zadania (upload wyśle je razem z samplem)
                        if (job.writeTrim)
                        {
                            j.writeTrim = true;
                            j.trimStart = job.trimStart;
                            j.trimEnd = job.trimEnd;
                        }
                        if (job.writeSettings)
                        {
                            j.writeSettings = true;
                            j.gainDb = job.gainDb;
                            j.pitch = job.pitch;
                            j.pan = job.pan;
                        }
                    }
                    else
                        j = job;
                    return;
                }
            jobs.push_back (job);
            status.queued = (int) jobs.size();
            if (! status.busy)
            {
                status.text = juce::String::fromUTF8 ("queued");
                status.error = false;
                status.lastPad = job.pad;
            }
        }
        wake.signal();
    }

    void DeviceLink::cancelQueued()
    {
        const juce::ScopedLock sl (lock);
        jobs.clear();
        status.queued = 0;
    }

    DeviceLink::Status DeviceLink::getStatus() const
    {
        const juce::ScopedLock sl (lock);
        return status;
    }

    void DeviceLink::setSyncEnabled (bool enabled, const std::array<int, numPads>& mirrorSlots, const juce::String& deviceName)
    {
        {
            const juce::ScopedLock sl (lock);
            if (enabled == syncEnabled && deviceName == syncDeviceName)
                return;
            syncEnabled = enabled;
            syncRestart = enabled;
            startSlots = mirrorSlots;
            syncDeviceName = deviceName;
            status.syncText = enabled ? juce::String ("sync: start...") : juce::String();
            status.syncError = false;
        }
        wake.signal();
    }

    std::vector<DeviceLink::Uploaded> DeviceLink::takeUploaded()
    {
        const juce::ScopedLock sl (lock);
        std::vector<Uploaded> r;
        r.swap (uploaded);
        return r;
    }

    std::vector<DeviceLink::Pulled> DeviceLink::takePulled()
    {
        const juce::ScopedLock sl (lock);
        std::vector<Pulled> r;
        r.swap (pulled);
        return r;
    }

    void DeviceLink::setStatus (const juce::String& text, bool error, int pad)
    {
        const juce::ScopedLock sl (lock);
        status.text = text;
        status.error = error;
        status.lastPad = pad;
    }

    void DeviceLink::setSyncStatus (const juce::String& text, bool error)
    {
        const juce::ScopedLock sl (lock);
        status.syncText = text;
        status.syncError = error;
    }

    bool DeviceLink::ensureOpen (const juce::String& deviceName)
    {
        if (client->ready)
            return true;

        auto& ep = client->client;
        auto r = ep.open (deviceName);
        if (r.wasOk()) r = ep.preflight (1200);
        if (r.wasOk()) r = ep.init (false);
        if (r.failed())
        {
            ep.close();
            return false;
        }
        client->ready = true;
        return true;
    }

    void DeviceLink::closeClient()
    {
        client->client.close();
        client->ready = false;
    }

    //==============================================================================================
    void DeviceLink::run()
    {
        while (! threadShouldExit())
        {
            Job job;
            bool have = false, sync = false;
            {
                const juce::ScopedLock sl (lock);
                sync = syncEnabled;
                if (! jobs.empty())
                {
                    job = jobs.front();
                    jobs.pop_front();
                    have = true;
                    status.busy = true;
                    status.pad = job.pad;
                    status.progress = 0.0f;
                    status.queued = (int) jobs.size();
                }
            }

            if (have)
            {
                if (! (job.clearOnly ? sendClear (job) : job.trimOnly ? sendTrim (job) : upload (job)))
                {
                    // po błędzie urządzenia nie wysyłamy reszty kolejki
                    closeClient();
                    cancelQueued();
                }

                const juce::ScopedLock sl (lock);
                status.busy = false;
                status.pad = -1;
                continue;
            }

            if (sync)
            {
                if (juce::Time::getMillisecondCounterHiRes() >= nextPollMs)
                    poll();
            }
            else if (client->ready)
            {
                closeClient();    // nic do roboty: zwolnij porty urządzenia
            }

            wake.wait (100);
        }

        closeClient();
    }

    //==============================================================================================
    bool DeviceLink::upload (const Job& job)
    {
        auto& ep = client->client;
        const auto name = padName (job.pad);

        auto fail = [&] (const juce::String& text)
        {
            setStatus (text, true, job.pad);
            return false;
        };

        setStatus (juce::String::fromUTF8 ("preparing sample..."), false, job.pad);
        juce::String error;
        const auto pcm = ep::makeDevicePcm (job.file, error);
        if (pcm.empty())
        {
            setStatus (error, true, job.pad);
            return true;    // problem z plikiem, nie z urządzeniem - kolejka idzie dalej
        }

        setStatus (juce::String::fromUTF8 ("connecting to device..."), false, job.pad);
        if (! ensureOpen (job.deviceName))
            return fail (juce::String::fromUTF8 ("cannot connect to device (usb midi)"));

        // slot (tylko 700-899): poprzedni slot tego pada, jeśli wciąż ma ten sam sampel (ta sama nazwa), inaczej pierwszy wolny
        const std::string sampleName = ep::sanitizeName (job.file.getFileNameWithoutExtension().toStdString());
        std::vector<ep::Node> sounds;
        auto r = ep.listSounds (sounds);
        if (r.failed())
            return fail (r.getErrorMessage());

        std::set<int> used;
        for (auto& n : sounds)
            used.insert (n.fid);

        int slot = 0;
        if (job.preferredSlot >= firstUploadSlot && job.preferredSlot <= lastUploadSlot)
        {
            if (used.count (job.preferredSlot) == 0)
                slot = job.preferredSlot;
            else
            {
                std::string json;
                if (ep.getMetadata (job.preferredSlot, "name", json).wasOk()
                    && json.find ("\"" + sampleName + "\"") != std::string::npos)
                    slot = job.preferredSlot;
            }
        }

        for (int s = firstUploadSlot; slot == 0 && s <= lastUploadSlot; ++s)
            if (used.count (s) == 0)
                slot = s;

        if (slot == 0)
            return fail ("no free slot on device (" + juce::String (firstUploadSlot) + "-" + juce::String (lastUploadSlot) + ")");

        setStatus (juce::String::fromUTF8 ("sending to slot ") + juce::String (slot) + "...", false, job.pad);
        r = ep.writeSound (slot, pcm, sampleName, [this] (float f)
        {
            const juce::ScopedLock sl (lock);
            status.progress = f;
        });
        if (r.failed())
            return fail (r.getErrorMessage());

        int projectFileId = 0;
        r = ep.activeProjectFid (projectFileId);
        if (r.wasOk())
            r = ep.assignPad (projectFileId, job.pad, slot);
        if (r.wasOk())
            r = writePadMeta (projectFileId, job.pad, slot, job, pcm.size() / 2);
        if (r.failed())
            return fail (juce::String::fromUTF8 ("sample in slot ") + juce::String (slot)
                         + juce::String::fromUTF8 (", but not assigned to pad: ") + r.getErrorMessage());

        // sync nie traktuje własnego uploadu jako zmiany w urządzeniu
        if (projectFileId == lastProject)
        {
            std::string json;
            if (ep.getMetadata (ep::padFid (projectFileId, job.pad), {}, json).wasOk())
                lastJson[(size_t) job.pad] = json;
            lastSlot[(size_t) job.pad] = slot;
        }

        {
            const juce::ScopedLock sl (lock);
            uploaded.push_back ({ job.pad, slot });
        }

        setStatus ("pad " + name + juce::String::fromUTF8 (" <- slot ") + juce::String (slot)
                       + " (project " + juce::String ((projectFileId - 3000) / 1000 + 1) + ")",
                   false, job.pad);
        return true;
    }

    //==============================================================================================
    void DeviceLink::poll()
    {
        nextPollMs = juce::Time::getMillisecondCounterHiRes() + pollIntervalMs;

        bool restart = false;
        std::array<int, numPads> mirrorSlots {};
        juce::String deviceName;
        {
            const juce::ScopedLock sl (lock);
            restart = syncRestart;
            syncRestart = false;
            mirrorSlots = startSlots;
            deviceName = syncDeviceName;
        }

        if (restart)
        {
            lastProject = 0;
            for (auto& j : lastJson) j.clear();
            for (auto& f : lastFile) f.clear();
            lastSlot = mirrorSlots;
        }

        auto& ep = client->client;
        auto failed = [&] (const juce::String& text)
        {
            setSyncStatus (text, true);
            closeClient();
            nextPollMs = juce::Time::getMillisecondCounterHiRes() + retryIntervalMs;
        };

        if (! ensureOpen (deviceName))
            return failed (juce::String::fromUTF8 ("sync: no device"));

        int project = 0;
        auto r = ep.activeProjectFid (project);
        if (r.failed())
            return failed ("sync: " + r.getErrorMessage());

        const bool firstPass = project != lastProject;
        if (firstPass && lastProject != 0)
            for (auto& j : lastJson) j.clear();      // inny projekt w urządzeniu: wszystko od nowa
        lastProject = project;

        int assigned = 0;
        for (int pad = 0; pad < numPads && ! threadShouldExit(); ++pad)
        {
            {
                const juce::ScopedLock sl (lock);
                if (! jobs.empty() || syncRestart || ! syncEnabled)
                    return;    // upload / zmiana ustawień ma pierwszeństwo - dokończymy w następnym przebiegu
            }

            std::string json;
            r = ep.getMetadata (ep::padFid (project, pad), {}, json);
            if (r.failed())
                return failed ("sync: " + r.getErrorMessage());

            const int slot = (int) ep::jsonNumber (json, "sym", 0);
            if (slot > 0)
                ++assigned;

            auto& last = lastJson[(size_t) pad];
            if (json == last)
                continue;

            const bool firstSeen = last.empty();
            const int previousSlot = lastSlot[(size_t) pad];
            last = json;
            lastSlot[(size_t) pad] = slot;

            // Pierwszy odczyt: pad, który w lustrze pochodzi już z tego slotu, zostaje (z ustawieniami z okna).
            if (firstSeen && slot == previousSlot)
                continue;

            Pulled pl;
            pl.pad = pad;
            pl.slot = slot;
            pl.gainDb = ep::amplitudeToDb (ep::jsonDouble (json, "sound.amplitude", 100.0));
            pl.pitch = (float) ep::jsonDouble (json, "sound.pitch", 0.0);
            pl.pan = (float) juce::jlimit (-1.0, 1.0, ep::jsonDouble (json, "sound.pan", 0.0) / 16.0);
            pl.gate = ep::jsonString (json, "sound.playmode") == "key";

            if (slot == 0)
            {
                lastFile[(size_t) pad].clear();
                if (previousSlot == 0)
                    continue;    // pusty w urządzeniu i lokalny plik w lustrze - nie ruszamy
            }
            else
            {
                // sampel: plik w pamięci podręcznej wg slotu, sumy kontrolnej i przycięcia
                std::string meta;
                r = ep.getMetadata (slot, {}, meta);
                if (r.failed())
                    return failed ("sync: " + r.getErrorMessage());

                const auto crc = (long long) ep::jsonDouble (meta, "crc", 0.0);
                const int channels = (int) ep::jsonNumber (meta, "channels", 1);
                const int rate = (int) ep::jsonNumber (meta, "samplerate", ep::deviceSampleRate);
                const long start = ep::jsonNumber (json, "sample.start", 0);
                const long end = ep::jsonNumber (json, "sample.end", 0);
                auto name = juce::File::createLegalFileName (juce::String (ep::jsonString (meta, "name")));
                if (name.isEmpty())
                    name = "slot";

                // cały sampel (przycięcie pada idzie do ustawień lustra, nie do pliku)
                const auto file = getCacheFolder().getChildFile (juce::String (slot).paddedLeft ('0', 3) + " " + name + " "
                                                                 + juce::String::toHexString ((juce::int64) crc) + ".wav");
                size_t frames = 0;
                if (file.existsAsFile())
                {
                    juce::WavAudioFormat wav;
                    std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (file.createInputStream().release(), true));
                    frames = reader != nullptr ? (size_t) reader->lengthInSamples : 0;
                }
                if (frames == 0)
                {
                    setSyncStatus ("sync: downloading " + padName (pad) + " (slot " + juce::String (slot) + ")...", false);
                    std::vector<uint8_t> pcm;
                    r = ep.readFile (slot, pcm);
                    if (r.failed())
                        return failed ("sync: " + r.getErrorMessage());

                    frames = pcm.size() / ((size_t) juce::jlimit (1, 2, channels) * 2);
                    if (frames == 0 || ! ep::writeDeviceWav (file, pcm, channels, rate))
                        return failed (juce::String::fromUTF8 ("sync: cannot write sample ") + file.getFileName());
                }

                if (frames > 0)
                {
                    const double n = (double) frames;
                    pl.trimStart = (float) juce::jlimit (0.0, 1.0, (double) start / n);
                    pl.trimEnd = end > 0 ? (float) juce::jlimit ((double) pl.trimStart, 1.0, (double) end / n) : 1.0f;
                }

                pl.newSample = file.getFullPathName() != lastFile[(size_t) pad];
                pl.file = file;
                lastFile[(size_t) pad] = file.getFullPathName();
            }

            const juce::ScopedLock sl (lock);
            pulled.push_back (pl);
        }

        setSyncStatus ("sync: project " + juce::String ((project - 3000) / 1000 + 1) + ", "
                       + juce::String (assigned) + juce::String::fromUTF8 (" pads with sound"), false);
    }

    //==============================================================================================
    juce::Result DeviceLink::writePadMeta (int projectFileId, int pad, int slot, const Job& job, size_t frames)
    {
        std::string json;
        auto add = [&json] (const std::string& kv) { json += (json.empty() ? "{" : ",") + kv; };

        if (job.writeTrim && frames > 0)
        {
            const auto s0 = (long long) juce::jlimit (0.0, (double) frames - 1.0, std::floor ((double) job.trimStart * (double) frames));
            const auto s1 = (long long) juce::jlimit ((double) s0 + 1.0, (double) frames, std::ceil ((double) job.trimEnd * (double) frames));
            add ("\"sample.start\":" + std::to_string (s0));
            add ("\"sample.end\":" + std::to_string (s1));
        }
        if (job.writeSettings)
        {
            // gain -> sound.amplitude (krzywa 2.5.1), pitch w półtonach, pan -16..16
            const double pitch = std::round (juce::jlimit (-24.0, 24.0, (double) job.pitch) * 10.0) / 10.0;
            add ("\"sound.amplitude\":" + std::to_string (ep::dbToAmplitude (job.gainDb)));
            add ("\"sound.pitch\":" + juce::String (pitch, 1).toStdString());
            add ("\"sound.pan\":" + std::to_string (juce::roundToInt (juce::jlimit (-1.0f, 1.0f, job.pan) * 16.0f)));
        }
        if (json.empty())
            return juce::Result::ok();
        json += "}";

        auto r = client->client.setMetadata (ep::padFid (projectFileId, pad), json);

        // sync nie traktuje własnej zmiany jako zmiany w urządzeniu
        if (r.wasOk() && projectFileId == lastProject)
        {
            std::string now;
            if (client->client.getMetadata (ep::padFid (projectFileId, pad), {}, now).wasOk())
                lastJson[(size_t) pad] = now;
            lastSlot[(size_t) pad] = slot;
        }
        return r;
    }

    bool DeviceLink::sendTrim (const Job& job)
    {
        auto& ep = client->client;
        const int slot = job.preferredSlot;
        if (slot < minDeviceSlot || slot > maxDeviceSlot)
            return true;

        setStatus ("pad settings -> device...", false, job.pad);
        if (! ensureOpen (job.deviceName))
        {
            setStatus (juce::String::fromUTF8 ("cannot connect to device (usb midi)"), true, job.pad);
            return false;
        }

        std::vector<ep::Node> sounds;
        auto r = ep.listSounds (sounds);
        size_t bytes = 0;
        for (auto& n : sounds)
            if (n.fid == slot)
                bytes = n.size;

        std::string meta;
        if (r.wasOk())
            r = ep.getMetadata (slot, "channels", meta);
        const size_t frames = bytes / ((size_t) juce::jlimit (1, 2, (int) ep::jsonNumber (meta, "channels", 1)) * 2);

        int project = 0;
        if (r.wasOk())
            r = ep.activeProjectFid (project);

        // pad w urządzeniu musi nadal grać ten slot - inaczej przycięcie dotyczyłoby innego dźwięku
        int padSlot = 0;
        if (r.wasOk())
            r = ep.padSlot (project, job.pad, padSlot);
        if (r.wasOk() && padSlot != slot)
        {
            setStatus ("pad " + padName (job.pad) + ": device plays another sound - not sent", false, job.pad);
            return true;
        }

        if (r.wasOk())
            r = (frames > 0 || ! job.writeTrim) ? writePadMeta (project, job.pad, slot, job, frames)
                           : juce::Result::fail ("slot " + juce::String (slot) + " not found");
        if (r.failed())
        {
            setStatus (r.getErrorMessage(), true, job.pad);
            return false;
        }

        setStatus ("pad " + padName (job.pad) + (job.writeTrim ? ": trim" : ": gain / pitch") + " sent to device", false, job.pad);
        return true;
    }

    bool DeviceLink::sendClear (const Job& job)
    {
        auto& ep = client->client;
        setStatus ("clearing pad on device...", false, job.pad);
        if (! ensureOpen (job.deviceName))
        {
            setStatus (juce::String::fromUTF8 ("cannot connect to device (usb midi)"), true, job.pad);
            return false;
        }

        int project = 0, padSlot = 0;
        auto r = ep.activeProjectFid (project);
        if (r.wasOk())
            r = ep.padSlot (project, job.pad, padSlot);
        if (r.wasOk() && padSlot != 0)
            r = ep.assignPad (project, job.pad, 0);    // tylko odpięcie dźwięku od pada, sampel zostaje w bibliotece urządzenia
        if (r.failed())
        {
            setStatus (r.getErrorMessage(), true, job.pad);
            return false;
        }

        // sync nie traktuje własnej zmiany jako zmiany w urządzeniu
        if (project == lastProject)
        {
            std::string json;
            if (ep.getMetadata (ep::padFid (project, job.pad), {}, json).wasOk())
                lastJson[(size_t) job.pad] = json;
            lastSlot[(size_t) job.pad] = 0;
            lastFile[(size_t) job.pad].clear();
        }

        setStatus ("pad " + padName (job.pad) + ": cleared on device", false, job.pad);
        return true;
    }
}