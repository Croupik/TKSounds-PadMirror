#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <array>
#include <deque>
#include <map>
#include "Core/PadMap.h"

namespace pm::ep { class EpFileClient; }

// Połączenie z systemem plików urządzenia przez SysEx (EKSPERYMENTALNE - protokół nieoficjalny, opis: Core/EpSysex.h,
// sprawdzony na systemie 2.6). Jeden wątek tła, jedna sesja naraz:
//
//   - upload: plik pada -> PCM 46 875 Hz mono -> wolny slot 1..999 -> przypisanie do tego samego pada w aktywnym projekcie,
//   - sync z urządzenia: co ~2 s odczyt metadanych 48 padów aktywnego projektu; zmieniony pad -> sampel pobrany do
//     pamięci podręcznej (WAV, z przycięciem start / end z urządzenia) + gain / pitch / pan / gate -> lustro.

namespace pm
{
    class DeviceLink : private juce::Thread
    {
    public:
        DeviceLink();
        ~DeviceLink() override;

        // --- wgrywanie -------------------------------------------------------------------------------
        struct Job
        {
            int pad = 0;
            juce::File file;
            int preferredSlot = 0;      // slot z poprzedniego uploadu tego pada (nadpisany tylko, gdy ma tę samą nazwę)
            juce::String deviceName;    // nazwa portu urządzenia z mostu (może być pusta)
            float trimStart = 0.0f, trimEnd = 1.0f;   // przycięcie pada (ułamek długości) -> sample.start / sample.end
            bool trimOnly = false;      // bez uploadu: tylko metadane pada (sampel już jest w slocie preferredSlot)
            bool writeTrim = true;      // metadane: sample.start / sample.end
            bool writeSettings = false; // metadane: gain / pitch / pan pada
            float gainDb = 0.0f, pitch = 0.0f, pan = 0.0f;
            bool clearOnly = false;     // pad wyczyszczony w lustrze -> pad w urządzeniu bez dźwięku
        };

        struct Uploaded { int pad = 0; int slot = 0; };

        // --- sync z urządzenia -------------------------------------------------------------------------
        struct Pulled
        {
            int pad = 0;
            int slot = 0;               // 0 = pad w urządzeniu pusty -> wyczyść lustro
            bool newSample = false;     // file = nowy sampel do załadowania
            juce::File file;
            float gainDb = 0.0f, pitch = 0.0f, pan = 0.0f;
            float trimStart = 0.0f, trimEnd = 1.0f;
            bool gate = false;
            int attack = 0, release = 255;
            bool choke = false;
        };

        struct Status
        {
            bool busy = false;
            int pad = -1;               // pad obecnie wysyłany
            float progress = 0.0f;      // 0..1
            int queued = 0;
            juce::String text;          // ostatni komunikat uploadu (po polsku)
            bool error = false;
            int lastPad = -1;           // pad, którego dotyczy komunikat
            juce::String syncText;      // stan synchronizacji z urządzenia
            bool syncError = false;
        };

        // --- wątek wiadomości ---------------------------------------------------------------------------
        void enqueue (const Job& job);
        void cancelQueued();
        Status getStatus() const;

        /** Włącza / wyłącza odczyt padów z urządzenia. mirrorSlots = slot, z którego pochodzi każdy pad lustra
            (0 = plik lokalny) - przy włączeniu pady zgodne z urządzeniem nie są pobierane ponownie. */
        void setSyncEnabled (bool enabled, const std::array<int, numPads>& mirrorSlots, const juce::String& deviceName);

        std::vector<Uploaded> takeUploaded();
        std::vector<Pulled> takePulled();

        /** Folder pamięci podręcznej sampli pobranych z urządzenia. */
        static juce::File getCacheFolder();

        /** Tempo aktywnego projektu w urządzeniu, czytane w każdym przebiegu sync (0 = nieznane / sync wyłączony). */
        float getProjectBpm() const noexcept { return projectBpm.load (std::memory_order_relaxed); }

        /** Tempo DAW-a -> aktywny projekt w urządzeniu (przy włączonym sync; nowsze żądanie zastępuje czekające). */
        void requestTempo (float bpm);

        /** Model i wersja systemu urządzenia z GREET ("EP-133 os 2.6.1"), pusty = nieznane. */
        juce::String getDeviceInfo() const;

        /** Ostatnio odczytany plik projektu (TAR) i jego numer 1..9; zwraca licznik zmian (0 = jeszcze nic). */
        int getProjectTar (std::vector<uint8_t>& out, int& projectNumber) const;
        /** Numer projektu z ostatniego odczytu (1..9, 0 = nie odczytano). */
        int getProjectNumber() const { const juce::ScopedLock sl (lock); return projectTarNumber; }
        /** Odczyt pliku projektu przy najbliższym przebiegu sync (okno narzędzi). */
        void requestProjectRead() noexcept { projectReadWanted.store (true); }
        /** Urządzenie właśnie zagrało nutę (wątek audio). Podczas grania / nagrywania pattern na urządzeniu nie
            odpowiada na pliki SysEx na czas - sync czeka, aż urządzenie ucichnie na kilka sekund. */
        void noteDeviceActivity() noexcept { lastDeviceActivityMs.store (juce::Time::getMillisecondCounter(), std::memory_order_relaxed); }
        /** Play / stop z urządzenia (MIDI start / continue / stop). Od play do stopu sync nie odpytuje urządzenia. */
        void setDeviceTransport (bool playing) noexcept { deviceTransportPlaying.store (playing); noteDeviceActivity(); }

        /** Zadanie na urządzeniu w wątku tła (przy włączonym sync, po kolei, przed odczytem padów). */
        struct TaskContext
        {
            ep::EpFileClient& client;
            int project;                                    // fid aktywnego projektu
            std::function<void (const juce::String&)> progress;
            juce::String doneText;                          // komunikat po sukcesie
            bool projectChanged = false;                    // true = odczytaj pady od nowa
        };
        using Task = std::function<juce::Result (TaskContext&)>;
        void runTask (const juce::String& label, Task task);
        bool hasTasks() const;

        /** Sample w urządzeniu (wszystkie sloty 1..999, nie tylko wgrane z pluginu) - z listy plików przy włączonym sync. */
        struct SoundStats
        {
            bool known = false;         // false = jeszcze nie odczytano (sync wyłączony / brak urządzenia)
            int count = 0;              // zajęte sloty
            int uploadSlotsUsed = 0;    // z tego w zakresie wgrywania pluginu 700-899
            juce::int64 bytes = 0;      // suma rozmiarów plików sampli
            juce::int64 capacity = 0;   // pojemność z metadanych /sounds ("max_capacity"; 64 MB albo 128 MB), 0 = nieznana
            juce::int64 freeBytes = 0;  // wolne miejsce wg urządzenia ("free_space_in_bytes")
            juce::Time readTime;
        };
        SoundStats getSoundStats() const { const juce::ScopedLock sl (lock); return soundStats; }
        /** Odczyt listy sampli przy najbliższym przebiegu sync (np. po otwarciu zakładki DEVICE). */
        void requestSoundList() noexcept { soundListWanted.store (true); }

        /** Biblioteka sampli urządzenia: wszystkie sloty z nazwą, rozmiarem i padami, które ich używają (P1..P9). */
        struct LibraryEntry
        {
            int slot = 0;
            juce::String name;
            juce::int64 bytes = 0;
            juce::Array<int> uses;      // projekt (1..9) * 100 + pad (0..47)
        };
        struct Library
        {
            int version = 0;            // rośnie przy każdej zmianie
            bool namesKnown = false;    // wszystkie nazwy odczytane
            int projectsScanned = 0;    // 9 = użycie znane we wszystkich projektach
            std::array<int, 9> padsUsed { -1, -1, -1, -1, -1, -1, -1, -1, -1 };   // pady z samplem w P1..P9 (-1 = nieznane)
            std::array<int, 9> patterns { -1, -1, -1, -1, -1, -1, -1, -1, -1 };   // patterny w P1..P9 (-1 = nieznane)
            std::array<bool, 9> hasSong {};
            std::vector<LibraryEntry> entries;   // wg slotu
        };
        Library getLibrary() const { const juce::ScopedLock sl (lock); return library; }
        int getLibraryVersion() const { const juce::ScopedLock sl (lock); return library.version; }
        /** Nazwy wszystkich sampli + przypisania padów we wszystkich projektach (ok. 4 s + 0,5 s na projekt). */
        void requestLibraryScan() noexcept { libraryWanted.store (true); soundListWanted.store (true); wake.signal(); }
        /** Przypisuje istniejący slot do pada w aktywnym projekcie (bez wgrywania; lustro pobierze go przy sync). */
        void assignSlotToPad (int slot, int pad);
        /** Odsłuch slotu na urządzeniu (wyjście urządzenia / USB audio). */
        void playSlot (int slot);

        /** Sprzątanie sampli (NIEODWRACALNE). Przed zmianami pady P1..P9 są czytane od nowa:
            keepSlot > 0 = kopia: pady, które używają slotu, dostają keepSlot, potem slot jest usuwany;
            keepSlot == 0 = usunięcie; slot, który jest używany na padzie, jest pomijany, chyba że evenIfUsed. */
        struct CleanupItem { int slot = 0; int keepSlot = 0; bool evenIfUsed = false; };
        void cleanupSamples (std::vector<CleanupItem> items);

        /** Model urządzenia -> bajt produktu SysEx (wątek wiadomości; działa od następnej ramki). */
        void setSysexProduct (uint8_t product);

    private:
        void run() override;
        bool upload (const Job& job);
        bool sendTrim (const Job& job);
        bool sendClear (const Job& job);
        bool sendTempo (float bpm);
        bool runNextTask();
        void storeProjectTar (int project, const std::vector<uint8_t>& tar);
        juce::Result writePadMeta (int projectFileId, int pad, int slot, const Job& job, size_t frames);
        juce::Result refreshSounds();                                    // lista slotów -> soundIndex + soundStats
        int findSoundByName (const std::string& name, int preferredSlot); // 0 = brak (dociąga brakujące nazwy)
        bool fillSoundNames (int maxRequests);                           // false = błąd odczytu
        juce::Result scanProjects();                                     // ok też, gdy przerwane (urządzenie zajęte)
        void publishLibrary();
        bool deviceBusy() const;
        void poll();
        bool ensureOpen (const juce::String& deviceName);
        void closeClient();
        void setStatus (const juce::String& text, bool error, int pad);
        void setSyncStatus (const juce::String& text, bool error);

        mutable juce::CriticalSection lock;
        std::deque<Job> jobs;
        std::vector<Uploaded> uploaded;
        std::vector<Pulled> pulled;
        Status status;
        juce::WaitableEvent wake;

        // sync (ustawiane pod lock, czytane przez wątek)
        bool syncEnabled = false;
        bool syncRestart = false;
        std::array<int, numPads> startSlots {};
        juce::String syncDeviceName;
        float pendingTempo = 0.0f;
        std::deque<std::pair<juce::String, Task>> tasks;
        bool taskRunning = false;
        juce::String deviceInfo;
        std::vector<uint8_t> projectTar;
        int projectTarNumber = 0, projectTarVersion = 0;
        SoundStats soundStats;
        Library library;

        // tylko wątek tła
        std::unique_ptr<class EpFileClientHolder> client;
        int lastProject = 0;
        std::array<std::string, numPads> lastJson;
        std::array<int, numPads> lastSlot {};
        std::array<juce::String, numPads> lastFile;
        double nextPollMs = 0.0;
        bool pausedForPlay = false;   // wątek urządzenia
        std::atomic<float> projectBpm { 0.0f };
        std::atomic<bool> projectReadWanted { false };
        std::atomic<bool> soundListWanted { true };
        struct SoundEntry { uint32_t size = 0; bool named = false; std::string name; };
        std::map<int, SoundEntry> soundIndex;    // slot -> rozmiar i nazwa z metadanych (nazwy dociągane przy wgrywaniu)
        double nextSoundListMs = 0.0;
        std::atomic<bool> libraryWanted { false };
        std::array<std::array<int, numPads>, 9> projectSlots {};   // slot pada w każdym projekcie (-1 = nieznany)
        std::array<bool, 9> projectKnown {};
        std::array<int, 9> projectPatterns { -1, -1, -1, -1, -1, -1, -1, -1, -1 };   // z pliku projektu
        std::array<bool, 9> projectSong {};
        void notePatterns (int project, const std::vector<uint8_t>& tar);           // fid projektu
        int scanNextProject = 9;                                     // 9 = nic do skanowania
        bool libraryDirty = true;
        std::atomic<juce::uint32> lastDeviceActivityMs { 0 };
        std::atomic<bool> deviceTransportPlaying { false };
    };
}
