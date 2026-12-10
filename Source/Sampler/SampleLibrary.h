#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <juce_data_structures/juce_data_structures.h>
#include <array>
#include "Core/PadMap.h"
#include "Core/OutputRouting.h"
#include "SampleData.h"

namespace pm
{
    /** Ustawienia pada czytane przez wątek audio (atomiki, bez blokad). */
    struct PadSettings
    {
        std::atomic<float> gainDb { 0.0f };       // -48..+12
        std::atomic<float> pan { 0.0f };          // -1..+1
        std::atomic<float> pitch { 0.0f };        // półtony -24..+24
        std::atomic<int> gate { 0 };              // 0 = one-shot, 1 = gate
        std::atomic<int> output { 0 };            // 0 = main, 1..16 = out 1..16
        std::atomic<int> character { 0 };         // DeviceCharacter
        std::atomic<int> deviceSlot { 0 };        // slot dźwięku w urządzeniu 1..999 (0 = brak)
        std::atomic<float> trimStart { 0.0f };    // przycięcie sampla: początek / koniec jako ułamek długości 0..1
        std::atomic<float> trimEnd { 1.0f };
        std::atomic<int> attack { 0 };            // obwiednia jak w urządzeniu 0..255 (envelope.attack)
        std::atomic<int> release { 255 };         // 0..255, 255 = bez zmiany (envelope.release)
        std::atomic<int> choke { 0 };             // 1 = w grupie dławienia (sound.mutegroup): dławi inne takie pady grupy
    };

    /** Sample 48 padów: ładowanie w tle, bezpieczna wymiana między wątkami, zapis / odczyt stanu.

        Wymiana sampla: wątek ładujący dekoduje plik, wkłada nowy SampleData do puli i atomowo podmienia
        wskaźnik pada. Wątek audio czyta wskaźnik i trzyma referencję w głosie (licznik atomowy, bez alokacji).
        Stary sampel trafia na listę "do zwolnienia" i jest usuwany na wątku wiadomości dopiero wtedy, gdy
        trzyma go już tylko pula i minęło kilka sekund - wątek audio nigdy niczego nie zwalnia. */
    class SampleLibrary : public juce::ChangeBroadcaster,
                          private juce::Thread,
                          private juce::Timer
    {
    public:
        enum class PadState { empty, loading, loaded, missing, error };

        struct PadInfo
        {
            PadState state = PadState::empty;
            juce::String name;          // nazwa sampla (albo pliku, gdy brakuje)
            juce::String path;          // pełna ścieżka zapisywana w stanie
            juce::String error;
            double lengthSeconds = 0.0;
        };

        SampleLibrary();
        ~SampleLibrary() override;

        // --- dowolny wątek poza audio -------------------------------------------------------------
        void loadFile (int pad, const juce::File& file, bool keepTrim = false);
        void clearPad (int pad);
        PadInfo getPadInfo (int pad) const;
        static bool isSupportedFile (const juce::String& path);

        juce::ValueTree toValueTree() const;
        void fromValueTree (const juce::ValueTree& tree);
        void resetToDefaults();

        /** Natychmiastowe (synchroniczne) wstawienie gotowego sampla - testy. */
        void setSampleNow (int pad, SampleData::Ptr data);

        // --- wątek audio ----------------------------------------------------------------------------
        SampleData* getSample (int pad) const noexcept     { return slots[(size_t) pad].current.load (std::memory_order_acquire); }
        PadSettings& settings (int pad) noexcept           { return slots[(size_t) pad].settings; }
        const PadSettings& settings (int pad) const noexcept { return slots[(size_t) pad].settings; }

        static const juce::Identifier treeType;

    private:
        struct Slot
        {
            std::atomic<SampleData*> current { nullptr };
            PadSettings settings;
            PadInfo info;               // chronione infoLock
            uint32_t generation = 0;    // chronione infoLock: odrzuca nieaktualne zadania ładowania
        };

        struct Job { int pad; juce::File file; uint32_t generation; };

        void run() override;
        void timerCallback() override;
        void install (int pad, SampleData::Ptr data);
        void notifyChange();

        std::array<Slot, numPads> slots;

        mutable juce::CriticalSection infoLock;
        juce::Array<Job> jobs;                       // chronione infoLock

        juce::CriticalSection poolLock;
        juce::ReferenceCountedArray<SampleData> pool;
        struct Retired { SampleData* data; double since; };
        juce::Array<Retired> retired;

        juce::AudioFormatManager formats;
    };
}
