#include "PreviewPlayer.h"

namespace pm
{
    PreviewPlayer::PreviewPlayer()
    {
        formats.registerBasicFormats();
    }

    bool PreviewPlayer::play (const juce::File& file)
    {
        juce::String error;
        auto data = SampleData::loadFromFile (file, formats, error);
        if (data == nullptr)
            return false;

        keep.add (data);
        while (keep.size() > 4)     // ostatnie 4: grany sampel nigdy nie jest zwalniany w trakcie bloku audio
            keep.remove (0);

        current.store (data.get(), std::memory_order_release);
        generation.fetch_add (1, std::memory_order_acq_rel);
        playing.store (true, std::memory_order_relaxed);
        return true;
    }

    void PreviewPlayer::stop()
    {
        current.store (nullptr, std::memory_order_release);
        generation.fetch_add (1, std::memory_order_acq_rel);
        playing.store (false, std::memory_order_relaxed);
    }

    void PreviewPlayer::render (float* left, float* right, int numSamples) noexcept
    {
        const auto gen = generation.load (std::memory_order_acquire);
        if (gen != seenGeneration)
        {
            seenGeneration = gen;
            position = 0.0;
        }

        auto* data = current.load (std::memory_order_acquire);
        if (data == nullptr || left == nullptr || right == nullptr)
            return;

        const auto& buf = data->original;
        const int length = buf.getNumSamples();
        const float* l = buf.getReadPointer (0);
        const float* r = buf.getReadPointer (juce::jmin (1, buf.getNumChannels() - 1));
        const double step = data->originalRate / outputRate;

        for (int i = 0; i < numSamples; ++i)
        {
            const int idx = (int) position;
            if (idx + 1 >= length)
            {
                // koniec sampla: tylko wątek wiadomości zeruje wskaźnik (stop / nowy plik)
                playing.store (false, std::memory_order_relaxed);
                return;
            }
            const float frac = (float) (position - idx);
            left[i] += gain * (l[idx] + frac * (l[idx + 1] - l[idx]));
            right[i] += gain * (r[idx] + frac * (r[idx + 1] - r[idx]));
            position += step;
        }
    }
}
