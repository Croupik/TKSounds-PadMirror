#include <juce_audio_formats/juce_audio_formats.h>
#include "Sampler/MirrorSampler.h"

// Fadery grupy z patternu (CC 102..113, kanał = grupa) w dźwięku lustra.
class FaderPlaybackTests : public juce::UnitTest
{
public:
    FaderPlaybackTests() : UnitTest ("Mirror fader playback", "PadMirror") {}

    static constexpr double sr = 48000.0;
    static constexpr int block = 512;

    struct Rig
    {
        pm::SampleLibrary library;
        pm::MirrorSampler sampler { library };
        juce::AudioBuffer<float> out { pm::numOutputBuses * 2, block };
        pm::MirrorSampler::OutputPointers ptrs {};
        pm::BusMask enabled {};

        Rig()
        {
            sampler.prepare (sr);
            enabled.fill (true);
            juce::AudioBuffer<float> b (1, 48000);   // 1 s stałej wartości 0.5
            for (int i = 0; i < b.getNumSamples(); ++i)
                b.setSample (0, i, 0.5f);
            library.setSampleNow (0, pm::SampleData::fromBuffer (std::move (b), sr, "dc"));
        }

        /** Suma |próbek| L i R (wszystkie busy) w jednym bloku. */
        std::pair<double, double> run (const juce::MidiBuffer& midi)
        {
            out.clear();
            for (int ch = 0; ch < out.getNumChannels(); ++ch)
                ptrs[(size_t) ch] = out.getWritePointer (ch);
            sampler.process (midi, block, {}, ptrs, enabled);
            double l = 0, r = 0;
            for (int bus = 0; bus < pm::numOutputBuses; ++bus)
                for (int i = 0; i < block; ++i)
                {
                    l += std::abs (out.getSample (bus * 2, i));
                    r += std::abs (out.getSample (bus * 2 + 1, i));
                }
            return { l, r };
        }
    };

    static juce::MidiBuffer cc (int channel, int number, int value)
    {
        juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::controllerEvent (channel, number, value), 0);
        return m;
    }

    static double tailSum (Rig& rig, const juce::MidiBuffer& first)
    {
        rig.run (first);
        juce::MidiBuffer hit;
        hit.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 127), 0);
        rig.run (hit);
        for (int i = 0; i < 20; ++i)
            rig.run ({});
        const auto s = rig.run ({});
        return s.first + s.second;
    }

    void runTest() override
    {
        beginTest ("untouched faders = old sound; LVL 0 = silence, LVL 127 = full");
        {
            Rig a, b, c;
            const double plain = tailSum (a, {});
            expect (plain > 10.0);
            expectWithinAbsoluteError (tailSum (b, cc (1, 102, 127)), plain, plain * 1.0e-4);
            expectLessThan (tailSum (c, cc (1, 102, 0)), plain * 1.0e-4);
        }

        beginTest ("LVL on another group's channel does nothing to group A");
        {
            Rig a, b;
            expectWithinAbsoluteError (tailSum (b, cc (2, 102, 0)), tailSum (a, {}), 1.0e-3);
        }

        beginTest ("HPF up removes DC, LPF down keeps it");
        {
            Rig a, b, c;
            const double plain = tailSum (a, {});
            expectLessThan (tailSum (b, cc (1, 106, 127)), plain * 0.05);
            expectWithinAbsoluteError (tailSum (c, cc (1, 105, 20)), plain, plain * 0.02);
        }

        beginTest ("PAN hard left");
        {
            Rig a;
            a.run (cc (1, 110, 1));
            juce::MidiBuffer hit;
            hit.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 127), 0);
            a.run (hit);
            const auto s = a.run ({});
            expect (s.first > 10.0);
            expectLessThan (s.second, s.first * 0.01);
        }

        beginTest ("CC 121 resets the group's faders");
        {
            Rig a, b;
            b.run (cc (1, 102, 0));
            expectWithinAbsoluteError (tailSum (b, cc (1, 121, 0)), tailSum (a, {}), 1.0e-3);
        }
    }
};

static FaderPlaybackTests faderPlaybackTests;
