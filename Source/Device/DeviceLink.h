#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <array>
#include <deque>
#include "Core/PadMap.h"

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

        /** Model urządzenia -> bajt produktu SysEx (wątek wiadomości; działa od następnej ramki). */
        void setSysexProduct (uint8_t product);

    private:
        void run() override;
        bool upload (const Job& job);
        bool sendTrim (const Job& job);
        bool sendClear (const Job& job);
        juce::Result writePadMeta (int projectFileId, int pad, int slot, const Job& job, size_t frames);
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

        // tylko wątek tła
        std::unique_ptr<class EpFileClientHolder> client;
        int lastProject = 0;
        std::array<std::string, numPads> lastJson;
        std::array<int, numPads> lastSlot {};
        std::array<juce::String, numPads> lastFile;
        double nextPollMs = 0.0;
    };
}
