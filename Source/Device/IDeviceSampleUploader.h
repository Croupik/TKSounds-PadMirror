#pragma once

#include <juce_core/juce_core.h>
#include <functional>

// ETAP 2 (jeszcze niezaimplementowany): wgrywanie sampli do slotów 1-999 urządzenia przez USB MIDI SysEx.
// Protokół nie jest udokumentowany - będzie rozpracowany z logów. Tu jest tylko interfejs i pusta implementacja,
// żeby reszta pluginu (UI: numer slotu przy padzie, stan pada) mogła już z niego korzystać.

namespace pm
{
    class IDeviceSampleUploader
    {
    public:
        virtual ~IDeviceSampleUploader() = default;

        struct Progress
        {
            int slot = 0;
            float fraction = 0.0f;      // 0..1
            juce::String stage;          // np. "wysyłanie", "weryfikacja"
        };

        using ProgressCallback = std::function<void (const Progress&)>;
        using DoneCallback = std::function<void (juce::Result)>;

        /** Czy urządzenie jest podłączone i obsługuje upload. */
        virtual bool isAvailable() const = 0;

        /** Krótki opis implementacji / powodu niedostępności (dla UI). */
        virtual juce::String getDescription() const = 0;

        /** Asynchronicznie wgrywa plik do slotu 1..999. Callbacki wołane na wątku wiadomości. */
        virtual void uploadSample (int slot, const juce::File& file, ProgressCallback onProgress, DoneCallback onDone) = 0;

        /** Przerywa trwający upload. */
        virtual void cancel() = 0;
    };

    /** Implementacja na etap 1: upload niedostępny. */
    class NullSampleUploader final : public IDeviceSampleUploader
    {
    public:
        bool isAvailable() const override               { return false; }
        juce::String getDescription() const override    { return "upload do urzadzenia: etap 2"; }
        void cancel() override {}

        void uploadSample (int, const juce::File&, ProgressCallback, DoneCallback onDone) override
        {
            if (onDone != nullptr)
                onDone (juce::Result::fail ("upload do urzadzenia nie jest jeszcze zaimplementowany"));
        }
    };
}
