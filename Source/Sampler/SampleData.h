#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

namespace pm
{
    /** "Charakter urządzenia": sampel przeliczony do natywnej częstotliwości urządzenia (16 bit),
        odtwarzany z prostą interpolacją liniową - lustro brzmi bliżej sprzętu. */
    enum class DeviceCharacter { off = 0, hi = 1, mid = 2, lo = 3 };

    constexpr int numCharacterRates = 3;
    constexpr double characterRates[numCharacterRates] = { 46875.0, 32000.0, 26250.0 };

    /** Niezmienne po utworzeniu dane sampla (współdzielone przez głosy; wymiana między wątkami w SampleLibrary). */
    struct SampleData : public juce::ReferenceCountedObject
    {
        using Ptr = juce::ReferenceCountedObjectPtr<SampleData>;

        juce::String name;
        juce::File file;

        juce::AudioBuffer<float> original;
        double originalRate = 48000.0;

        std::array<juce::AudioBuffer<float>, numCharacterRates> character;

        /** Bufor i jego częstotliwość dla trybu charakteru (0 = oryginał). */
        const juce::AudioBuffer<float>& bufferFor (int characterMode, double& rateOut) const noexcept
        {
            if (characterMode >= 1 && characterMode <= numCharacterRates && character[(size_t) characterMode - 1].getNumSamples() > 0)
            {
                rateOut = characterRates[characterMode - 1];
                return character[(size_t) characterMode - 1];
            }

            rateOut = originalRate;
            return original;
        }

        double getLengthSeconds() const noexcept { return original.getNumSamples() / originalRate; }

        /** Najdłuższy wczytywany sampel (dłuższe są przycinane). */
        static constexpr double maxLengthSeconds = 60.0;

        /** Dekoduje plik (WAV / AIFF / FLAC ...) i przygotowuje wersje "charakteru". Wątek ładujący. */
        static Ptr loadFromFile (const juce::File& file, juce::AudioFormatManager& formats, juce::String& error);

        /** Z gotowego bufora (testy, przyszły import z urządzenia). */
        static Ptr fromBuffer (juce::AudioBuffer<float>&& buffer, double sampleRate, const juce::String& name);

    private:
        void buildCharacterVersions();
    };
}
