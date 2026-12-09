#include "EpAudio.h"
#include "Core/EpSysex.h"

namespace pm::ep
{
    std::vector<uint8_t> makeDevicePcm (const juce::AudioBuffer<float>& source, double sampleRate)
    {
        const int numIn = source.getNumSamples();
        if (numIn <= 0 || source.getNumChannels() <= 0 || sampleRate <= 0.0)
            return {};

        // mono
        std::vector<float> mono ((size_t) numIn, 0.0f);
        const float scale = 1.0f / (float) source.getNumChannels();
        for (int c = 0; c < source.getNumChannels(); ++c)
        {
            const float* d = source.getReadPointer (c);
            for (int i = 0; i < numIn; ++i)
                mono[(size_t) i] += d[i] * scale;
        }

        // 46 875 Hz (interpolacja z oknem sinc - przy zmniejszaniu częstotliwości bez aliasingu)
        const double ratio = sampleRate / (double) deviceSampleRate;
        std::vector<float> out;

        if (std::abs (ratio - 1.0) < 1.0e-9)
        {
            out = std::move (mono);
        }
        else
        {
            const int numOut = (int) std::ceil (numIn / ratio);
            out.resize ((size_t) numOut);
            mono.resize (mono.size() + 64, 0.0f);    // ogon dla interpolatora

            juce::WindowedSincInterpolator interp;
            interp.process (ratio, mono.data(), out.data(), numOut);
        }

        std::vector<uint8_t> pcm (out.size() * 2);
        for (size_t i = 0; i < out.size(); ++i)
        {
            const int v = juce::jlimit (-32768, 32767, juce::roundToInt (out[i] * 32767.0f));
            pcm[i * 2]     = (uint8_t) (v & 0xFF);
            pcm[i * 2 + 1] = (uint8_t) ((v >> 8) & 0xFF);
        }
        return pcm;
    }

    std::vector<uint8_t> makeDevicePcm (const juce::File& file, juce::String& error, double maxSeconds)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();

        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr)
        {
            error = juce::String::fromUTF8 ("nie można odczytać pliku: ") + file.getFileName();
            return {};
        }

        const double seconds = (double) reader->lengthInSamples / juce::jmax (1.0, reader->sampleRate);
        if (seconds > maxSeconds)
        {
            error = juce::String::fromUTF8 ("plik za długi (") + juce::String (seconds, 1) + " s, max "
                    + juce::String (maxSeconds, 0) + " s)";
            return {};
        }

        juce::AudioBuffer<float> buffer ((int) juce::jmax (1u, reader->numChannels), (int) reader->lengthInSamples);
        reader->read (&buffer, 0, (int) reader->lengthInSamples, 0, true, true);

        auto pcm = makeDevicePcm (buffer, reader->sampleRate);
        if (pcm.empty())
            error = juce::String::fromUTF8 ("pusty plik: ") + file.getFileName();
        return pcm;
    }

    bool writeDeviceWav (const juce::File& file, const std::vector<uint8_t>& pcm, int channels, double sampleRate)
    {
        channels = juce::jlimit (1, 2, channels);
        const int frames = (int) (pcm.size() / (size_t) (2 * channels));
        if (frames <= 0)
            return false;

        juce::AudioBuffer<float> b (channels, frames);
        for (int i = 0; i < frames; ++i)
            for (int c = 0; c < channels; ++c)
            {
                const size_t o = ((size_t) i * (size_t) channels + (size_t) c) * 2;
                const auto v = (int16_t) (uint16_t) (pcm[o] | (pcm[o + 1] << 8));
                b.setSample (c, i, (float) v / 32768.0f);
            }

        file.getParentDirectory().createDirectory();
        const auto tmp = file.getSiblingFile (file.getFileName() + ".part");
        tmp.deleteFile();
        {
            std::unique_ptr<juce::OutputStream> os (new juce::FileOutputStream (tmp));
            juce::WavAudioFormat wav;
            const auto opts = juce::AudioFormatWriterOptions().withSampleRate (sampleRate).withNumChannels (channels).withBitsPerSample (16);
            auto writer = wav.createWriterFor (os, opts);
            if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (b, 0, frames))
                return false;
        }
        return tmp.moveFileTo (file);
    }
}