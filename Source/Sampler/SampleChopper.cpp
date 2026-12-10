#include "SampleChopper.h"
#include <algorithm>
#include <cmath>

namespace pm::chop
{
    std::vector<int> equalSlices (int start, int end, int count)
    {
        std::vector<int> b;
        count = juce::jmax (1, count);
        if (end - start < count * 2)
            count = juce::jmax (1, (end - start) / 2);
        for (int i = 0; i <= count; ++i)
            b.push_back (start + (int) ((int64_t) (end - start) * i / count));
        return b;
    }

    std::vector<int> transientSlices (const juce::AudioBuffer<float>& buffer, double sampleRate,
                                      int start, int end, int maxCount)
    {
        const int total = buffer.getNumSamples();
        start = juce::jlimit (0, total, start);
        end = juce::jlimit (start, total, end);
        maxCount = juce::jmax (1, maxCount);

        const int hop = juce::jmax (32, (int) (sampleRate * 0.005));          // 5 ms
        const int frames = (end - start) / hop;
        if (frames < 4 || maxCount == 1)
            return { start, end };

        // poziom (dB) w oknach 5 ms, suma kanałów
        std::vector<float> db ((size_t) frames);
        float loudest = -120.0f;
        for (int f = 0; f < frames; ++f)
        {
            double sum = 0.0;
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            {
                const float* x = buffer.getReadPointer (ch, start + f * hop);
                for (int i = 0; i < hop; ++i)
                    sum += (double) x[i] * x[i];
            }
            db[(size_t) f] = (float) (10.0 * std::log10 (1.0e-12 + sum / (hop * buffer.getNumChannels())));
            loudest = juce::jmax (loudest, db[(size_t) f]);
        }

        // siła uderzenia: wzrost poziomu względem poprzednich 20 ms
        struct Onset { int frame; float strength; };
        std::vector<Onset> onsets;
        const float floor = loudest - 45.0f;
        for (int f = 1; f < frames; ++f)
        {
            float before = db[(size_t) f - 1];
            for (int k = 2; k <= 4 && f - k >= 0; ++k)
                before = juce::jmax (before, db[(size_t) (f - k)]);
            const float rise = db[(size_t) f] - before;
            if (rise > 6.0f && db[(size_t) f] > floor)
                onsets.push_back ({ f, rise + 0.1f * (db[(size_t) f] - floor) });
        }

        // najsilniejsze, co najmniej 60 ms od siebie i od początku
        std::sort (onsets.begin(), onsets.end(), [] (const Onset& a, const Onset& b) { return a.strength > b.strength; });
        const int minGap = juce::jmax (1, (int) (0.06 * sampleRate / hop));
        std::vector<int> chosen;
        for (auto& o : onsets)
        {
            if ((int) chosen.size() >= maxCount - 1)
                break;
            if (o.frame < minGap || frames - o.frame < minGap)
                continue;
            bool clash = false;
            for (int c : chosen)
                clash |= std::abs (c - o.frame) < minGap;
            if (! clash)
                chosen.push_back (o.frame);
        }
        std::sort (chosen.begin(), chosen.end());

        // cięcie przed oknem uderzenia, w przejściu przez zero (szukamy do 3 ms wstecz)
        std::vector<int> b { start };
        const float* x = buffer.getReadPointer (0);
        const int search = (int) (sampleRate * 0.003);
        for (int c : chosen)
        {
            int pos = start + c * hop - hop / 2;
            for (int i = 0; i < search && pos - 1 > b.back() + 1; ++i, --pos)
                if ((x[pos - 1] <= 0.0f) != (x[pos] <= 0.0f))
                    break;
            if (pos > b.back() + 2)
                b.push_back (pos);
        }
        b.push_back (end);
        return b;
    }

    std::vector<int> chopTargets (int sourcePad, int count, const std::function<bool (int pad)>& isFree)
    {
        static constexpr int order[padsPerGroup] = { 9, 10, 11, 6, 7, 8, 3, 4, 5, 0, 1, 2 };   // 7 8 9 / 4 5 6 / 1 2 3 / . 0 enter

        std::vector<int> pads { sourcePad };
        count = juce::jlimit (1, maxSlices, count);
        for (int k = 0; k < numGroups && (int) pads.size() < count; ++k)
        {
            const int group = (groupOfPad (sourcePad) + k) % numGroups;
            for (int i = 0; i < padsPerGroup && (int) pads.size() < count; ++i)
            {
                const int p = padFromGroupIndex (group, order[i]);
                if (p != sourcePad && isFree (p))
                    pads.push_back (p);
            }
        }
        return pads;
    }
}