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
                    return;                     // ten pad już czeka
            jobs.push_back (job);
            status.queued = (int) jobs.size();
            if (! status.busy)
            {
                status.text = juce::String::fromUTF8 ("w kolejce");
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
                if (! upload (job))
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

        setStatus (juce::String::fromUTF8 ("przygotowanie sampla..."), false, job.pad);
        juce::String error;
        const auto pcm = ep::makeDevicePcm (job.file, error);
        if (pcm.empty())
        {
            setStatus (error, true, job.pad);
            return true;    // problem z plikiem, nie z urządzeniem - kolejka idzie dalej
        }

        setStatus (juce::String::fromUTF8 ("łączenie z urządzeniem..."), false, job.pad);
        if (! ensureOpen (job.deviceName))
            return fail (juce::String::fromUTF8 ("nie można połączyć z urządzeniem (usb midi)"));

        // slot: poprzedni slot tego pada, jeśli wciąż ma ten sam sampel (ta sama nazwa), inaczej pierwszy wolny
        const std::string sampleName = ep::sanitizeName (job.file.getFileNameWithoutExtension().toStdString());
        std::vector<ep::Node> sounds;
        auto r = ep.listSounds (sounds);
        if (r.failed())
            return fail (r.getErrorMessage());

        std::set<int> used;
        for (auto& n : sounds)
            used.insert (n.fid);

        int slot = 0;
        if (job.preferredSlot >= minDeviceSlot && job.preferredSlot <= maxDeviceSlot)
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

        for (int s = minDeviceSlot; slot == 0 && s <= maxDeviceSlot; ++s)
            if (used.count (s) == 0)
                slot = s;

        if (slot == 0)
            return fail (juce::String::fromUTF8 ("brak wolnego slotu w urządzeniu (1-999)"));

        setStatus (juce::String::fromUTF8 ("wysyłanie do slotu ") + juce::String (slot) + "...", false, job.pad);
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
        if (r.failed())
            return fail (juce::String::fromUTF8 ("sampel w slocie ") + juce::String (slot)
                         + juce::String::fromUTF8 (", ale bez przypisania do pada: ") + r.getErrorMessage());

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
                       + " (projekt " + juce::String ((projectFileId - 3000) / 1000 + 1) + ")",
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
            return failed (juce::String::fromUTF8 ("sync: brak urządzenia"));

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

                const auto file = getCacheFolder().getChildFile (juce::String (slot).paddedLeft ('0', 3) + " " + name + " "
                                                                 + juce::String::toHexString ((juce::int64) crc) + " "
                                                                 + juce::String (start) + "-" + juce::String (end) + ".wav");
                if (! file.existsAsFile())
                {
                    setSyncStatus ("sync: pobieranie " + padName (pad) + " (slot " + juce::String (slot) + ")...", false);
                    std::vector<uint8_t> pcm;
                    r = ep.readFile (slot, pcm);
                    if (r.failed())
                        return failed ("sync: " + r.getErrorMessage());

                    // przycięcie z pada (w ramkach)
                    const size_t frameBytes = (size_t) juce::jlimit (1, 2, channels) * 2;
                    const size_t frames = pcm.size() / frameBytes;
                    const size_t s0 = (size_t) juce::jlimit (0L, (long) frames, start);
                    const size_t s1 = end > 0 ? (size_t) juce::jlimit ((long) s0, (long) frames, end) : frames;
                    std::vector<uint8_t> trimmed (pcm.begin() + (std::ptrdiff_t) (s0 * frameBytes),
                                                  pcm.begin() + (std::ptrdiff_t) (s1 * frameBytes));
                    if (trimmed.empty() || ! ep::writeDeviceWav (file, trimmed, channels, rate))
                        return failed (juce::String::fromUTF8 ("sync: nie można zapisać sampla ") + file.getFileName());
                }

                pl.newSample = file.getFullPathName() != lastFile[(size_t) pad];
                pl.file = file;
                lastFile[(size_t) pad] = file.getFullPathName();
            }

            const juce::ScopedLock sl (lock);
            pulled.push_back (pl);
        }

        setSyncStatus ("sync: projekt " + juce::String ((project - 3000) / 1000 + 1) + ", "
                       + juce::String (assigned) + juce::String::fromUTF8 (" padów z dźwiękiem"), false);
    }
}
