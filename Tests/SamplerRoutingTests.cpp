#include <juce_audio_formats/juce_audio_formats.h>
#include "Sampler/MirrorSampler.h"

// Routing lustra w silniku: pad -> bus, fallback na main, mute / solo / monitor, opóźnienie, gate, pitch.
class SamplerRoutingTests : public juce::UnitTest
{
public:
    SamplerRoutingTests() : UnitTest ("Mirror sampler routing", "PadMirror") {}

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
            for (int pad = 0; pad < pm::numPads; ++pad)
            {
                juce::AudioBuffer<float> b (1, 4800);   // 100 ms stałej wartości 0.5
                for (int i = 0; i < b.getNumSamples(); ++i)
                    b.setSample (0, i, 0.5f);
                library.setSampleNow (pad, pm::SampleData::fromBuffer (std::move (b), sr, "dc"));
            }
        }

        void setEnabled (const pm::BusMask& m)
        {
            enabled = m;
        }

        /** Jeden blok; zwraca sumę |próbek| na każdym busie. */
        std::array<double, pm::numOutputBuses> run (const juce::MidiBuffer& midi, const pm::MirrorSampler::BlockParams& p = {})
        {
            out.clear();
            for (int bus = 0; bus < pm::numOutputBuses; ++bus)
            {
                ptrs[(size_t) bus * 2] = enabled[(size_t) bus] ? out.getWritePointer (bus * 2) : nullptr;
                ptrs[(size_t) bus * 2 + 1] = enabled[(size_t) bus] ? out.getWritePointer (bus * 2 + 1) : nullptr;
            }

            sampler.process (midi, block, p, ptrs, enabled);

            std::array<double, pm::numOutputBuses> sums {};
            for (int bus = 0; bus < pm::numOutputBuses; ++bus)
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < block; ++i)
                        sums[(size_t) bus] += std::abs (out.getSample (bus * 2 + ch, i));
            return sums;
        }
    };

    static juce::MidiBuffer noteOn (int note, int pos = 0)
    {
        juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 127), pos);
        return m;
    }

    static int busWithSignal (const std::array<double, pm::numOutputBuses>& sums)
    {
        int found = -1;
        for (int b = 0; b < pm::numOutputBuses; ++b)
            if (sums[(size_t) b] > 1.0)
                found = (found == -1) ? b : -2;   // -2 = sygnał na kilku busach
        return found;
    }

    void runTest() override
    {
        beginTest ("default routing: group A -> out 1 ... group D -> out 4");
        {
            Rig rig;
            expectEquals (busWithSignal (rig.run (noteOn (36))), 1);   // A "."
            rig.sampler.reset();
            expectEquals (busWithSignal (rig.run (noteOn (51))), 2);   // B "1"
            rig.sampler.reset();
            expectEquals (busWithSignal (rig.run (noteOn (66))), 3);   // C
            rig.sampler.reset();
            expectEquals (busWithSignal (rig.run (noteOn (83))), 4);   // D "9"
            rig.sampler.reset();
            expectEquals (busWithSignal (rig.run (noteOn (35))), -1);  // poza padami: cisza
        }

        beginTest ("custom output and fallback to main when the host disabled the bus");
        {
            Rig rig;
            rig.library.settings (0).output = 9;
            expectEquals (busWithSignal (rig.run (noteOn (36))), 9);

            rig.sampler.reset();
            pm::BusMask onlyMain {};
            onlyMain[0] = true;
            rig.setEnabled (onlyMain);
            expectEquals (busWithSignal (rig.run (noteOn (36))), 0);
        }

        beginTest ("mute, solo and device monitor silence the mirror");
        {
            Rig rig;
            pm::MirrorSampler::BlockParams p;
            p.mutes.mute[0] = true;
            expectEquals (busWithSignal (rig.run (noteOn (36), p)), -1);

            rig.sampler.reset();
            p = {};
            p.mutes.solo[1] = true;
            expectEquals (busWithSignal (rig.run (noteOn (36), p)), -1);   // A cicho, bo solo B
            rig.sampler.reset();
            expectEquals (busWithSignal (rig.run (noteOn (48), p)), 2);    // B gra

            rig.sampler.reset();
            p = {};
            p.mutes.monitorDevice = true;
            expectEquals (busWithSignal (rig.run (noteOn (36), p)), -1);
        }

        beginTest ("mirror delay shifts the note by exactly N samples");
        {
            Rig rig;
            pm::MirrorSampler::BlockParams p;
            p.delaySamples = 700;   // dłużej niż blok
            rig.run (noteOn (36, 10), p);
            int first = -1;
            for (int i = 0; i < block && first < 0; ++i)
                if (std::abs (rig.out.getSample (2, i)) > 0.0f) first = i;
            expectEquals (first, -1);

            rig.run ({}, p);
            for (int i = 0; i < block && first < 0; ++i)
                if (std::abs (rig.out.getSample (2, i)) > 0.0f) first = block + i;
            expectEquals (first, 710);
        }

        beginTest ("gate mode stops on note off, one-shot plays on");
        {
            Rig rig;
            rig.library.settings (0).gate = 1;
            rig.run (noteOn (36));
            juce::MidiBuffer off;
            off.addEvent (juce::MidiMessage::noteOff (1, 36), 0);
            rig.run (off);
            for (int b = 0; b < 4; ++b) rig.run ({});
            expectEquals (rig.sampler.getNumActiveVoices(), 0);

            rig.library.settings (1).gate = 0;
            rig.run (noteOn (37));
            juce::MidiBuffer off2;
            off2.addEvent (juce::MidiMessage::noteOff (1, 37), 0);
            rig.run (off2);
            for (int b = 0; b < 2; ++b) rig.run ({});
            expectEquals (rig.sampler.getNumActiveVoices(), 1);
        }

        beginTest ("pitch +12 plays twice as fast, device character uses its native rate");
        {
            auto playLength = [] (Rig& rig, int note)
            {
                rig.run (noteOn (note));
                int blocks = 1;
                while (rig.sampler.getNumActiveVoices() > 0 && blocks < 100) { rig.run ({}); ++blocks; }
                return blocks;
            };

            Rig rig;
            const int normal = playLength (rig, 36);                 // 4800 próbek ~ 10 bloków
            rig.library.settings (1).pitch = 12.0f;
            const int octave = playLength (rig, 37);
            expect (normal >= 9 && normal <= 11, "normal length " + juce::String (normal));
            expect (octave >= 4 && octave <= 6, "octave length " + juce::String (octave));

            rig.library.settings (2).character = (int) pm::DeviceCharacter::lo;   // 26 250 Hz, czas trwania ten sam
            const int lo = playLength (rig, 38);
            expect (lo >= 9 && lo <= 11, "character length " + juce::String (lo));
        }

        beginTest ("trim: only the part between start and end plays");
        {
            Rig rig;
            auto& s = rig.library.settings (0);
            s.trimStart = 0.25f;   // 4800 samples -> 1200 .. 1680 = 480 samples
            s.trimEnd = 0.35f;
            int audible = 0;
            for (int b = 0; b < 12; ++b)
            {
                rig.run (b == 0 ? noteOn (36) : juce::MidiBuffer());
                for (int i = 0; i < block; ++i)
                    if (std::abs (rig.out.getSample (2, i)) > 0.01f)
                        ++audible;
            }
            expect (std::abs (audible - 480) <= 2, "audible samples: " + juce::String (audible));

            // the trim is saved with the session
            auto tree = rig.library.toValueTree();
            pm::SampleLibrary other;
            other.fromValueTree (tree);
            expectWithinAbsoluteError (other.settings (0).trimStart.load(), 0.25f, 1.0e-6f);
            expectWithinAbsoluteError (other.settings (0).trimEnd.load(), 0.35f, 1.0e-6f);
        }
        beginTest ("same pad retrigger chokes the previous voice");
        {
            Rig rig;
            rig.run (noteOn (36));
            rig.run (noteOn (36));
            rig.run ({});
            expectEquals (rig.sampler.getNumActiveVoices(), 1);
        }
    }
};

static SamplerRoutingTests samplerRoutingTests;
