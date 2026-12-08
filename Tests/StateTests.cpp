#include <juce_audio_formats/juce_audio_formats.h>
#include "Sampler/SampleLibrary.h"

// Zapis / odczyt stanu sampli: prawdziwy plik WAV ładowany w tle, brakujący plik nie psuje stanu.
class StateTests : public juce::UnitTest
{
public:
    StateTests() : UnitTest ("Sample state save / load", "PadMirror") {}

    static bool waitFor (std::function<bool()> cond, int ms = 3000)
    {
        const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
        while (juce::Time::getMillisecondCounter() < end)
        {
            if (cond())
                return true;
            juce::Thread::sleep (10);
        }
        return cond();
    }

    void runTest() override
    {
        using namespace pm;
        using State = SampleLibrary::PadState;

        auto wav = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("padmirror_test_kick.wav");
        {
            juce::WavAudioFormat format;
            wav.deleteFile();
            std::unique_ptr<juce::OutputStream> stream (wav.createOutputStream());
            auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                             .withSampleRate (44100.0).withNumChannels (2).withBitsPerSample (16));
            juce::AudioBuffer<float> b (2, 4410);
            for (int i = 0; i < b.getNumSamples(); ++i)
                b.setSample (0, i, std::sin (i * 0.05f)), b.setSample (1, i, std::sin (i * 0.05f));
            writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }

        beginTest ("load a WAV in the background and keep settings");
        SampleLibrary lib;
        lib.loadFile (0, wav);
        expect (waitFor ([&] { return lib.getPadInfo (0).state == State::loaded; }), "WAV did not load");
        expect (lib.getSample (0) != nullptr);
        expectWithinAbsoluteError (lib.getPadInfo (0).lengthSeconds, 0.1, 0.001);
        expectEquals (lib.getSample (0)->original.getNumChannels(), 2);
        expect (lib.getSample (0)->character[0].getNumSamples() > 0);

        lib.settings (0).gainDb = -6.0f;
        lib.settings (0).pitch = 3.0f;
        lib.settings (0).output = 7;
        lib.settings (0).character = 2;
        lib.settings (0).gate = 1;
        lib.settings (0).deviceSlot = 123;

        auto missing = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("padmirror_does_not_exist.wav");
        missing.deleteFile();
        lib.loadFile (5, missing);
        expect (waitFor ([&] { return lib.getPadInfo (5).state == State::missing; }));

        const auto saved = lib.toValueTree();

        beginTest ("restore: sample, settings, missing file keeps its path");
        SampleLibrary lib2;
        lib2.fromValueTree (saved);
        expect (waitFor ([&] { return lib2.getPadInfo (0).state == State::loaded; }));
        expectWithinAbsoluteError (lib2.settings (0).gainDb.load(), -6.0f, 1.0e-6f);
        expectWithinAbsoluteError (lib2.settings (0).pitch.load(), 3.0f, 1.0e-6f);
        expectEquals (lib2.settings (0).output.load(), 7);
        expectEquals (lib2.settings (0).character.load(), 2);
        expectEquals (lib2.settings (0).gate.load(), 1);
        expectEquals (lib2.settings (0).deviceSlot.load(), 123);
        expectEquals (lib2.settings (12).output.load(), 2);   // domyślne: grupa B -> out 2

        expect (lib2.getPadInfo (5).state == State::missing);
        expect (lib2.getSample (5) == nullptr);
        expectEquals (lib2.getPadInfo (5).path, missing.getFullPathName());

        const auto resaved = lib2.toValueTree();
        expect (resaved.isEquivalentTo (saved), "state changed after a round trip with a missing file");

        beginTest ("garbage state does not crash");
        juce::ValueTree junk (SampleLibrary::treeType);
        junk.appendChild (juce::ValueTree ("Pad").setProperty ("index", 999, nullptr), nullptr);
        junk.appendChild (juce::ValueTree ("Pad").setProperty ("index", 3, nullptr).setProperty ("path", "relative/x.wav", nullptr)
                                                 .setProperty ("output", 99, nullptr), nullptr);
        lib2.fromValueTree (junk);
        expect (waitFor ([&] { return lib2.getSample (0) == nullptr; }));
        expectEquals (lib2.settings (3).output.load(), numAuxOutputs);

        wav.deleteFile();
    }
};

static StateTests stateTests;
