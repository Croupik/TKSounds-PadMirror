#include <juce_core/juce_core.h>
#include "Sampler/SampleChopper.h"

// Cięcie sampla na kawałki: równe części, transjenty, kolejność padów.
class ChopTests : public juce::UnitTest
{
public:
    ChopTests() : UnitTest ("Sample chop", "PadMirror") {}

    void runTest() override
    {
        beginTest ("equal slices cover the region without gaps");
        {
            const auto b = pm::chop::equalSlices (100, 1100, 4);
            expectEquals ((int) b.size(), 5);
            expectEquals (b.front(), 100);
            expectEquals (b.back(), 1100);
            expectEquals (b[2], 600);
        }

        beginTest ("transients: one slice per hit, cut just before the hit");
        {
            const double sr = 48000.0;
            juce::AudioBuffer<float> buf (2, 48000);
            buf.clear();
            juce::Random rnd (1);
            const int hits[] = { 0, 12000, 24000, 36000 };
            for (int h : hits)
                for (int i = 0; i < 4000; ++i)
                    for (int ch = 0; ch < 2; ++ch)
                        buf.setSample (ch, h + i, (rnd.nextFloat() * 2.0f - 1.0f) * std::exp (-i / 800.0f));

            const auto b = pm::chop::transientSlices (buf, sr, 0, buf.getNumSamples(), 16);
            expectEquals ((int) b.size(), 5, "slices: " + juce::String ((int) b.size() - 1));
            for (int i = 1; i < (int) b.size() - 1 && i < 4; ++i)
                expect (b[(size_t) i] <= hits[i] && hits[i] - b[(size_t) i] < 400,
                        "cut " + juce::String (b[(size_t) i]) + " for hit " + juce::String (hits[i]));

            const auto two = pm::chop::transientSlices (buf, sr, 0, buf.getNumSamples(), 2);
            expectEquals ((int) two.size(), 3);
        }

        beginTest ("chop targets: first slice on the source pad, the rest on free pads, max 12");
        {
            auto isFree = [] (int p) { return p != pm::padFromGroupIndex (0, 9) && p != pm::padFromGroupIndex (0, 4); };   // a7, a2 taken
            const auto src = pm::padFromGroupIndex (0, 0);                                                                // a "."
            const auto p = pm::chop::chopTargets (src, 8, isFree);
            expectEquals ((int) p.size(), 8);
            expectEquals (p[0], src);
            expectEquals (p[1], pm::padFromGroupIndex (0, 10));   // a8 (a7 taken)
            expectEquals (p[2], pm::padFromGroupIndex (0, 11));   // a9
            for (int q : p)
                expect (q == src || isFree (q));

            // whole group: 1 + 9 free pads in a, then b
            const auto all = pm::chop::chopTargets (src, 40, isFree);
            expectEquals ((int) all.size(), pm::chop::maxSlices);
            expectEquals (all[10], pm::padFromGroupIndex (1, 9));   // b7

            // nothing free: only the source pad
            expectEquals ((int) pm::chop::chopTargets (src, 8, [] (int) { return false; }).size(), 1);
        }
    }
};

static ChopTests chopTests;
