#include "DeviceLink.h"
#include "EpFileClient.h"
#include "EpAudio.h"
#include <set>
#include <limits>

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
        constexpr double soundListIntervalMs = 60000.0;   // lista sampli w urządzeniu (zajęte sloty / pamięć)
        constexpr juce::uint32 deviceQuietMs = 3000;   // po stopie (DAW / urządzenia) albo ostatniej nucie z urządzenia sync wraca po tym czasie
        // Cały plik projektu (tempo, patterny) czytany tylko na żądanie: częsty odczyt dużego projektu zamraża urządzenie.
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
            if (! enabled)
                soundStats = {};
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

        // model i wersja systemu (GREET) - raz na otwarcie
        juce::String info;
        if (ep.greet (info).wasOk())
        {
            juce::String product, os;
            for (auto& kv : juce::StringArray::fromTokens (info, ";", {}))
            {
                if (kv.startsWith ("product:"))     product = kv.fromFirstOccurrenceOf (":", false, false);
                if (kv.startsWith ("os_version:"))  os = kv.fromFirstOccurrenceOf (":", false, false);
            }
            const juce::ScopedLock sl (lock);
            deviceInfo = (product + " os " + os).trim();
        }
        return true;
    }

    juce::String DeviceLink::getDeviceInfo() const
    {
        const juce::ScopedLock sl (lock);
        return deviceInfo;
    }

    int DeviceLink::getProjectTar (std::vector<uint8_t>& out, int& projectNumber) const
    {
        const juce::ScopedLock sl (lock);
        out = projectTar;
        projectNumber = projectTarNumber;
        return projectTarVersion;
    }

    void DeviceLink::storeProjectTar (int project, const std::vector<uint8_t>& tar)
    {
        const juce::ScopedLock sl (lock);
        const int number = (project - 3000) / 1000 + 1;
        if (tar != projectTar || number != projectTarNumber)
        {
            projectTar = tar;
            projectTarNumber = number;
            ++projectTarVersion;
        }
    }

    void DeviceLink::runTask (const juce::String& label, Task task)
    {
        {
            const juce::ScopedLock sl (lock);
            tasks.push_back ({ label, std::move (task) });
            status.syncText = label + "...";
            status.syncError = false;
        }
        wake.signal();
    }

    bool DeviceLink::hasTasks() const
    {
        const juce::ScopedLock sl (lock);
        return ! tasks.empty() || taskRunning;
    }

    bool DeviceLink::runNextTask()
    {
        std::pair<juce::String, Task> t;
        juce::String deviceName;
        {
            const juce::ScopedLock sl (lock);
            if (tasks.empty())
                return false;
            t = std::move (tasks.front());
            tasks.pop_front();
            deviceName = syncDeviceName;
            taskRunning = true;
        }

        auto& ep = client->client;
        int project = 0;
        juce::String text;
        bool error = false;
        if (! ensureOpen (deviceName))
        {
            text = t.first + ": no device";
            error = true;
        }
        else if (auto r = ep.activeProjectFid (project); r.failed())
        {
            text = t.first + ": " + r.getErrorMessage();
            error = true;
        }
        else
        {
            TaskContext ctx { ep, project, [this] (const juce::String& s) { setSyncStatus (s, false); } };
            r = t.second (ctx);
            text = r.wasOk() ? (ctx.doneText.isNotEmpty() ? ctx.doneText : t.first + ": done") : t.first + ": " + r.getErrorMessage();
            error = r.failed();
            if (ctx.projectChanged)
            {
                lastProject = 0;
                for (auto& j : lastJson) j.clear();
                nextPollMs = 0.0;
            }
        }
        if (error)
            closeClient();
        setSyncStatus (text, error);
        {
            const juce::ScopedLock sl (lock);
            taskRunning = false;
        }
        return true;
    }

    void DeviceLink::closeClient()
    {
        projectBpm.store (0.0f, std::memory_order_relaxed);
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
            // Urządzenie gra / nagrywa (play..stop, nuty z urządzenia, DAW gra): żadnych operacji na plikach -
            // urządzenie zapisujące pattern w trakcie nagrywania potrafi się na nich zresetować.
            const auto activity = lastDeviceActivityMs.load (std::memory_order_relaxed);
            const bool devicePlaying = deviceTransportPlaying.load()
                                       || (activity != 0 && juce::Time::getMillisecondCounter() - activity < deviceQuietMs);
            {
                const juce::ScopedLock sl (lock);
                sync = syncEnabled;
                if (! jobs.empty() && ! devicePlaying)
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

            if (devicePlaying)    // uploady, zadania i tempo czekają w kolejce
            {
                if (sync && ! pausedForPlay)
                    setSyncStatus (juce::String::fromUTF8 ("sync: paused while the device plays"), false);
                pausedForPlay = true;
                wake.wait (100);
                continue;
            }

            if (sync && runNextTask())
                continue;

            float tempo = 0.0f;
            if (sync)
            {
                const juce::ScopedLock sl (lock);
                std::swap (tempo, pendingTempo);
            }

            if (sync && tempo > 0.0f)
            {
                if (! sendTempo (tempo))
                    closeClient();
                continue;
            }

            if (sync)
            {
                if (juce::Time::getMillisecondCounterHiRes() >= nextPollMs || pausedForPlay)
                {
                    pausedForPlay = false;
                    poll();
                }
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
    void DeviceLink::requestTempo (float bpm)
    {
        if (! (bpm >= 20.0f && bpm <= 400.0f))
            return;
        {
            const juce::ScopedLock sl (lock);
            pendingTempo = bpm;
        }
        wake.signal();
    }

    bool DeviceLink::sendTempo (float bpm)
    {
        // Tempo DAW-a -> aktywny projekt w urządzeniu (EKSPERYMENT): plik projektu czytany w całości, tempo zmienione
        // w pliku "settings", plik zapisany z powrotem jak "load project" w Sample Tool, potem odczyt kontrolny.
        juce::String deviceName;
        {
            const juce::ScopedLock sl (lock);
            deviceName = syncDeviceName;
        }
        if (! ensureOpen (deviceName))
        {
            setSyncStatus (juce::String::fromUTF8 ("tempo: no device"), true);
            return false;
        }

        auto& ep = client->client;
        int project = 0;
        std::vector<uint8_t> tar;
        auto r = ep.activeProjectFid (project);
        if (r.wasOk())
            r = ep.readFile (project, tar);
        if (r.failed())
        {
            setSyncStatus ("tempo: " + r.getErrorMessage(), true);
            return false;
        }

        float current = 0.0f;
        const bool hasTempo = ep::projectBpmFromTar (tar, current) == 1;
        projectBpm.store (hasTempo ? current : 0.0f, std::memory_order_relaxed);   // odczyt i tak już jest
        storeProjectTar (project, tar);
        if (hasTempo && std::abs (current - bpm) < 0.005f)
        {
            setSyncStatus ("tempo " + juce::String (bpm, 1) + " already on device", false);
            return true;    // urządzenie ma już to tempo
        }
        if (! ep::setProjectBpmInTar (tar, bpm))
        {
            setSyncStatus (juce::String::fromUTF8 ("tempo: project has no tempo settings - not sent"), true);
            return true;
        }

        setSyncStatus ("tempo " + juce::String (bpm, 1) + juce::String::fromUTF8 (" -> device..."), false);
        r = ep.writeProject (project, tar);
        std::vector<uint8_t> back;
        if (r.wasOk())
            r = ep.readFile (project, back);
        if (r.failed())
        {
            setSyncStatus ("tempo: " + r.getErrorMessage(), true);
            return false;
        }

        float now = 0.0f;
        const bool ok = ep::projectBpmFromTar (back, now) == 1 && std::abs (now - bpm) < 0.005f;
        storeProjectTar (project, back);
        projectBpm.store (ok ? now : 0.0f, std::memory_order_relaxed);
        setSyncStatus (ok ? "tempo " + juce::String (bpm, 1) + " sent to device"
                          : juce::String::fromUTF8 ("tempo: device did not take it"), ! ok);
        return true;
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

        // Najpierw sampel o tej samej nazwie, który już jest w urządzeniu (dowolny slot 1..999) - bez duplikatów.
        // Inaczej slot 700-899: poprzedni slot tego pada, jeśli jest wolny, albo pierwszy wolny.
        const std::string sampleName = ep::sanitizeName (job.file.getFileNameWithoutExtension().toStdString());
        auto r = refreshSounds();
        if (r.failed())
            return fail (r.getErrorMessage());

        setStatus (juce::String::fromUTF8 ("checking samples on device..."), false, job.pad);
        int slot = findSoundByName (sampleName, job.preferredSlot);
        const bool reused = slot > 0;
        size_t frames = pcm.size() / 2;

        if (reused)
        {
            std::string meta;
            if (ep.getMetadata (slot, "channels", meta).wasOk())
                frames = (size_t) soundIndex[slot].size / ((size_t) juce::jlimit (1, 2, (int) ep::jsonNumber (meta, "channels", 1)) * 2);
        }
        else
        {
            if (job.preferredSlot >= firstUploadSlot && job.preferredSlot <= lastUploadSlot && soundIndex.count (job.preferredSlot) == 0)
                slot = job.preferredSlot;

            for (int s = firstUploadSlot; slot == 0 && s <= lastUploadSlot; ++s)
                if (soundIndex.count (s) == 0)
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
            {
                soundListWanted.store (true);
                return fail (r.getErrorMessage());
            }

            soundIndex[slot] = { (uint32_t) pcm.size(), true, sampleName };
            {
                const juce::ScopedLock sl (lock);
                soundStats.count = (int) soundIndex.size();
                soundStats.bytes += (juce::int64) pcm.size();
                ++soundStats.uploadSlotsUsed;
            }
        }

        int projectFileId = 0;
        r = ep.activeProjectFid (projectFileId);
        if (r.wasOk())
            r = ep.assignPad (projectFileId, job.pad, slot);
        if (r.wasOk())
            r = writePadMeta (projectFileId, job.pad, slot, job, frames);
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
                       + (reused ? juce::String (" (already on device)") : juce::String())
                       + " (project " + juce::String ((projectFileId - 3000) / 1000 + 1) + ")",
                   false, job.pad);
        return true;
    }

    //==============================================================================================
    juce::Result DeviceLink::refreshSounds()
    {
        std::vector<ep::Node> sounds;
        auto r = client->client.listSounds (sounds);
        if (r.failed())
            return r;

        std::map<int, SoundEntry> fresh;
        SoundStats stats;
        stats.known = true;
        stats.readTime = juce::Time::getCurrentTime();
        for (auto& n : sounds)
        {
            if (n.fid < minDeviceSlot || n.fid > maxDeviceSlot)
                continue;
            auto e = soundIndex.find (n.fid);
            fresh[n.fid] = (e != soundIndex.end() && e->second.size == n.size) ? e->second : SoundEntry { n.size, false, {} };
            ++stats.count;
            stats.bytes += (juce::int64) n.size;
            if (n.fid >= firstUploadSlot && n.fid <= lastUploadSlot)
                ++stats.uploadSlotsUsed;
        }
        // pojemność i wolne miejsce podaje samo urządzenie (EP-133: wersje 64 MB i 128 MB)
        std::string info;
        if (client->client.getMetadata (ep::soundsNode, {}, info).wasOk())
        {
            stats.capacity = (juce::int64) ep::jsonDouble (info, "max_capacity", 0.0);
            stats.freeBytes = (juce::int64) ep::jsonDouble (info, "free_space_in_bytes", 0.0);
        }

        soundIndex = std::move (fresh);
        nextSoundListMs = juce::Time::getMillisecondCounterHiRes() + soundListIntervalMs;

        const juce::ScopedLock sl (lock);
        soundStats = stats;
        return juce::Result::ok();
    }

    bool DeviceLink::fillSoundNames (int maxRequests)
    {
        // nazwy z metadanych - tylko slotów, których jeszcze nie znamy (raz na sesję, potem z pamięci)
        auto& ep = client->client;
        for (auto& [slot, e] : soundIndex)
        {
            if (e.named)
                continue;
            if (maxRequests-- <= 0 || threadShouldExit())
                return true;
            std::string json;
            if (ep.getMetadata (slot, "name", json).failed())
                return false;
            e.name = ep::jsonString (json, "name");
            e.named = true;
        }
        return true;
    }

    int DeviceLink::findSoundByName (const std::string& name, int preferredSlot)
    {
        if (name.empty())
            return 0;
        const auto wanted = juce::String (name).trim();

        auto matches = [&] (const SoundEntry& e) { return e.named && juce::String (e.name).trim().equalsIgnoreCase (wanted); };

        fillSoundNames (std::numeric_limits<int>::max());   // przy błędzie nie zgadujemy - sampel zostanie wgrany jako nowy

        if (auto e = soundIndex.find (preferredSlot); e != soundIndex.end() && matches (e->second))
            return preferredSlot;
        for (auto& [slot, e] : soundIndex)
            if (matches (e))
                return slot;
        return 0;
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
            soundIndex.clear();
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
            return failed (juce::String::fromUTF8 ("sync: no device (or busy) - retrying"));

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
                if (! jobs.empty() || syncRestart || ! syncEnabled
                    || deviceTransportPlaying.load()
                    || juce::Time::getMillisecondCounter() - lastDeviceActivityMs.load (std::memory_order_relaxed) < deviceQuietMs)
                    return;    // urządzenie gra (zob. noteDeviceActivity), upload / zmiana ustawień ma pierwszeństwo - dokończymy w następnym przebiegu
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
            pl.attack = (int) juce::jlimit (0L, 255L, ep::jsonNumber (json, "envelope.attack", 0));
            pl.release = (int) juce::jlimit (0L, 255L, ep::jsonNumber (json, "envelope.release", 255));
            pl.choke = json.find ("\"sound.mutegroup\":true") != std::string::npos
                       || ep::jsonNumber (json, "sound.mutegroup", 0) != 0;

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

        // lista sampli (wszystkie sloty): przy pierwszym przebiegu, na żądanie i co minutę
        if (firstPass || soundListWanted.exchange (false) || juce::Time::getMillisecondCounterHiRes() >= nextSoundListMs)
        {
            r = refreshSounds();
            if (r.failed())
                return failed ("sync: " + r.getErrorMessage());
        }
        if (! fillSoundNames (24))   // nazwy sampli w tle, po kawałku (pierwsze wgranie nie czeka na wszystkie)
            return failed (juce::String::fromUTF8 ("sync: cannot read sample names"));

        // tempo projektu: plik "settings" w pliku projektu. Plik zawsze czytany do końca - przerwany odczyt
        // zawiesza urządzenie przy następnym otwarciu (err 8200 do restartu, OS 2.6.1).
        if (projectReadWanted.exchange (false))   // tylko na żądanie (przycisk sync tempo, okno narzędzi)
        {
            std::vector<uint8_t> tar;
            float bpm = 0.0f;
            r = ep.readFile (project, tar);
            if (r.failed())
                return failed ("sync: " + r.getErrorMessage());
            projectBpm.store (ep::projectBpmFromTar (tar, bpm) == 1 ? bpm : 0.0f, std::memory_order_relaxed);
            storeProjectTar (project, tar);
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