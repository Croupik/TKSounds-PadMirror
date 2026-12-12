#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include "SampleData.h"

namespace pm
{
    /** Odsłuch pliku (biblioteka kitów) na głównym wyjściu, poza padami i urządzeniem.

        Wątek wiadomości wczytuje plik i podmienia atomowy wskaźnik; wątek audio gra go od początku
        (interpolacja liniowa, bez alokacji). Sample żyją w puli wątku wiadomości (kilka ostatnich), więc
        wątek audio nigdy niczego nie zwalnia. */
    class PreviewPlayer
    {
    public:
        PreviewPlayer();

        // --- wątek wiadomości ---
        bool play (const juce::File& file);
        void stop();
        bool isPlaying() const noexcept { return playing.load (std::memory_order_relaxed); }

        // --- wątek audio ---
        void prepare (double sampleRate) noexcept { outputRate = sampleRate; }
        void render (float* left, float* right, int numSamples) noexcept;

        static constexpr float gain = 0.7f;

    private:
        juce::AudioFormatManager formats;
        juce::ReferenceCountedArray<SampleData> keep;    // wątek wiadomości
        std::atomic<SampleData*> current { nullptr };
        std::atomic<uint32_t> generation { 0 };
        std::atomic<bool> playing { false };

        // wątek audio
        uint32_t seenGeneration = 0;
        double position = 0.0;
        double outputRate = 48000.0;
    };
}
