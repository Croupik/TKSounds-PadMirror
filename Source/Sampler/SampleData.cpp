#include "SampleData.h"

namespace pm
{
    namespace
    {
        juce::AudioBuffer<float> resample (const juce::AudioBuffer<float>& source, double sourceRate, double targetRate)
        {
            const int channels = source.getNumChannels();
            const double ratio = sourceRate / targetRate;   // próbek wejścia na próbkę wyjścia
            const int outLength = juce::jmax (1, (int) std::ceil (source.getNumSamples() / ratio));

            // ResamplingAudioSource filtruje antyaliasingowo przy zmniejszaniu częstotliwości.
            juce::AudioBuffer<float> copy (source);
            juce::MemoryAudioSource memory (copy, false, false);
            juce::ResamplingAudioSource resampler (&memory, false, channels);
            resampler.setResamplingRatio (ratio);
            resampler.prepareToPlay (4096, targetRate);

            juce::AudioBuffer<float> out (channels, outLength);
            out.clear();

            for (int pos = 0; pos < outLength; pos += 4096)
            {
                const int n = juce::jmin (4096, outLength - pos);
                juce::AudioSourceChannelInfo info (&out, pos, n);
                resampler.getNextAudioBlock (info);
            }

            resampler.releaseResources();
            return out;
        }

        void quantise16 (juce::AudioBuffer<float>& b)
        {
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
            {
                auto* d = b.getWritePointer (ch);
                for (int i = 0; i < b.getNumSamples(); ++i)
                    d[i] = (float) juce::jlimit (-32768, 32767, juce::roundToInt (d[i] * 32767.0f)) / 32767.0f;
            }
        }
    }

    SampleData::Ptr SampleData::loadFromFile (const juce::File& file, juce::AudioFormatManager& formats, juce::String& error)
    {
        if (! file.existsAsFile())
        {
            error = "brak pliku";
            return nullptr;
        }

        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

        if (reader == nullptr)
        {
            error = juce::String::fromUTF8 ("nieobsługiwany format");
            return nullptr;
        }

        if (reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
        {
            error = "pusty plik";
            return nullptr;
        }

        const auto maxSamples = (juce::int64) (maxLengthSeconds * reader->sampleRate);
        const int length = (int) juce::jmin (reader->lengthInSamples, maxSamples);
        const int channels = (int) juce::jlimit (1u, 2u, reader->numChannels);

        juce::AudioBuffer<float> buffer (channels, length);
        if (! reader->read (&buffer, 0, length, 0, true, channels > 1))
        {
            error = juce::String::fromUTF8 ("błąd odczytu");
            return nullptr;
        }

        Ptr data = new SampleData();
        data->name = file.getFileNameWithoutExtension();
        data->file = file;
        data->original = std::move (buffer);
        data->originalRate = reader->sampleRate;
        data->buildCharacterVersions();
        return data;
    }

    SampleData::Ptr SampleData::fromBuffer (juce::AudioBuffer<float>&& buffer, double sampleRate, const juce::String& n)
    {
        Ptr data = new SampleData();
        data->name = n;
        data->original = std::move (buffer);
        data->originalRate = sampleRate;
        data->buildCharacterVersions();
        return data;
    }

    void SampleData::buildCharacterVersions()
    {
        for (int i = 0; i < numCharacterRates; ++i)
        {
            auto& target = character[(size_t) i];
            target = resample (original, originalRate, characterRates[i]);
            quantise16 (target);
        }
    }
}
