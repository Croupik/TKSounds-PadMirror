#include <juce_core/juce_core.h>
#include "Sampler/Kits.h"

// Kity: rozpoznawanie perkusji z nazw, rozkład na pady grupy, zapis i odczyt kitu.
class KitTests : public juce::UnitTest
{
public:
    KitTests() : UnitTest ("Kits", "PadMirror") {}

    void runTest() override
    {
        using namespace pm::kit;

        beginTest ("drum names -> fixed pads");
        {
            expectEquals (drumSlotForName ("Kick 808"), 0);
            expectEquals (drumSlotForName ("BD_01"), 0);
            expectEquals (drumSlotForName ("snare_tight"), 1);
            expectEquals (drumSlotForName ("SD2"), 1);
            expectEquals (drumSlotForName ("Clap Wide"), 2);
            expectEquals (drumSlotForName ("hihat closed"), 3);
            expectEquals (drumSlotForName ("CH 01"), 3);
            expectEquals (drumSlotForName ("Open Hat"), 4);
            expectEquals (drumSlotForName ("OH_long"), 4);
            expectEquals (drumSlotForName ("pad chord"), -1);
            expectEquals (drumSlotForName ("Thatcher vox"), -1);   // "hat" w środku słowa to nie hi-hat
            expectEquals (drumSlotForName ("01 loop"), -1);
        }

        beginTest ("assignment: drums fixed, the rest in grid reading order, max 12");
        {
            juce::Array<juce::File> files;
            for (auto* n : { "a.wav", "kick.wav", "b.wav", "snare.wav", "c.wav" })
                files.add (juce::File::getCurrentWorkingDirectory().getChildFile (n));
            const auto a = assignToGroup (files);
            expectEquals ((int) a.size(), 5);
            auto at = [&] (int index) { for (auto& p : a) if (p.first == index) return p.second.getFileName(); return juce::String(); };
            expectEquals (at (0), juce::String ("kick.wav"));
            expectEquals (at (1), juce::String ("snare.wav"));
            expectEquals (at (9), juce::String ("a.wav"));    // "7"
            expectEquals (at (10), juce::String ("b.wav"));   // "8"
            expectEquals (at (11), juce::String ("c.wav"));   // "9"

            juce::Array<juce::File> many;
            for (int i = 0; i < 20; ++i)
                many.add (juce::File::getCurrentWorkingDirectory().getChildFile ("slice " + juce::String (i) + ".wav"));
            const auto m = assignToGroup (many);
            expectEquals ((int) m.size(), 12);
            expectEquals (m.front().first, 0);
            for (auto& p : m)
                if (p.first == 9)
                    expectEquals (p.second.getFileName(), juce::String ("slice 0.wav"));
        }

        beginTest ("collect: folders expanded, natural order, non-audio skipped");
        {
            const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("PadMirrorKitTest");
            root.deleteRecursively();
            root.getChildFile ("sub").createDirectory();
            for (auto* n : { "10 x.wav", "2 x.wav", "1 x.wav", "notes.txt", "sub/3 x.aif" })
                root.getChildFile (n).replaceWithText ("x");
            const auto files = collectAudioFiles ({ root.getFullPathName() });
            expectEquals (files.size(), 4);
            if (files.size() == 4)
            {
                expectEquals (files[0].getFileName(), juce::String ("1 x.wav"));
                expectEquals (files[1].getFileName(), juce::String ("2 x.wav"));
                expectEquals (files[2].getFileName(), juce::String ("10 x.wav"));   // najpierw pliki folderu, potem podfolder
                expectEquals (files[3].getFileName(), juce::String ("3 x.aif"));

                const auto split = splitIntoGroups (files, 4);
                expectEquals ((int) split.size(), 2);   // folder + podfolder = 2 grupy
                if (split.size() == 2)
                {
                    expectEquals (split[0].size(), 3);
                    expectEquals (split[1].size(), 1);
                }
                expectEquals ((int) splitIntoGroups (files, 1).size(), 1);   // nie mieści się wg folderów: razem po 12
            }

            beginTest ("kit: write, read back, resave without growing file names");
            std::vector<PadEntry> entries;
            PadEntry e;
            e.index = 0; e.file = root.getChildFile ("1 x.wav"); e.gainDb = -3.0f; e.pitch = 2.0f; e.pan = -0.5f;
            e.trimStart = 0.1f; e.trimEnd = 0.8f; e.choke = 1; e.attack = 20; e.release = 100; e.output = 3;
            entries.push_back (e);
            e = {};
            e.index = 9; e.file = root.getChildFile ("2 x.wav");
            entries.push_back (e);

            const auto kitsRoot = root.getChildFile ("Kits");
            kitsRoot.createDirectory();
            juce::String error;
            const auto folder = writeKit (kitsRoot, "Test Kit", entries, false, error);
            expect (folder.isDirectory(), error);

            const auto kit = loadKit (folder);
            expect (kit.isValid());
            expectEquals (kit.name, juce::String ("Test Kit"));
            expectEquals ((int) kit.pads.size(), 2);
            if (const auto* p = kit.find (0))
            {
                expectWithinAbsoluteError (p->gainDb, -3.0f, 1.0e-4f);
                expectWithinAbsoluteError (p->pitch, 2.0f, 1.0e-4f);
                expectWithinAbsoluteError (p->pan, -0.5f, 1.0e-4f);
                expectWithinAbsoluteError (p->trimEnd, 0.8f, 1.0e-4f);
                expectEquals (p->choke, 1);
                expectEquals (p->attack, 20);
                expectEquals (p->release, 100);
                expectEquals (p->output, 3);
                expect (p->file.isAChildOf (folder));
                expectEquals (p->file.getFileName(), juce::String ("01 1 x.wav"));
            }
            else
                expect (false, "pad 0 missing");

            // zapis kitu wczytanego z kitu (pliki z folderu kitu) pod tą samą nazwą
            std::vector<PadEntry> again (kit.pads.begin(), kit.pads.end());
            const auto folder2 = writeKit (kitsRoot, "Test Kit", again, false, error);
            expect (folder2 == folder, error);
            const auto kit2 = loadKit (folder2);
            expectEquals ((int) kit2.pads.size(), 2);
            if (const auto* p = kit2.find (0))
            {
                expectEquals (p->file.getFileName(), juce::String ("01 1 x.wav"));
                expect (p->file.existsAsFile());
            }

            expect (writeKit (kitsRoot, "  ", entries, false, error) == juce::File());
            expect (writeKit (kitsRoot, "empty", {}, false, error) == juce::File());
            beginTest ("whole-set kit: 4 groups, pad 0..47, names a01 / c07");
            {
                std::vector<PadEntry> all;
                PadEntry a;
                a.index = 0; a.file = root.getChildFile ("1 x.wav");
                all.push_back (a);
                a.index = 30; a.file = root.getChildFile ("2 x.wav"); a.pitch = -5.0f;
                all.push_back (a);
                const auto whole = writeKit (kitsRoot, "Whole", all, true, error);
                expect (whole.isDirectory(), error);
                const auto k = loadKit (whole);
                expect (k.allGroups);
                expectEquals ((int) k.pads.size(), 2);
                if (const auto* p = k.find (30))
                {
                    expectEquals (p->file.getFileName(), juce::String ("c07 2 x.wav"));
                    expectWithinAbsoluteError (p->pitch, -5.0f, 1.0e-4f);
                }
                else
                    expect (false, "pad 30 missing");
                expect (! loadKit (folder).allGroups);
                expectEquals (withoutKitPrefix ("c07 snare"), juce::String ("snare"));
                expectEquals (withoutKitPrefix ("07 snare"), juce::String ("snare"));
                expectEquals (withoutKitPrefix ("snare 07"), juce::String ("snare 07"));

                std::vector<PadEntry> again2 (k.pads.begin(), k.pads.end());
                const auto k2 = loadKit (writeKit (kitsRoot, "Whole", again2, true, error));
                if (const auto* p = k2.find (0))
                    expectEquals (p->file.getFileName(), juce::String ("a01 1 x.wav"));
            }

            root.deleteRecursively();
        }
    }
};

static KitTests kitTests;

// Podział na grupy: ponad 12 = następna grupa, ponad 48 (albo miejsce od grupy) = nie mieści się.
class KitSplitTests : public juce::UnitTest
{
public:
    KitSplitTests() : UnitTest ("Kits: split into groups", "PadMirror") {}

    void runTest() override
    {
        beginTest ("more than 12 spills to the next groups, more than room = empty");
        auto make = [] (int n, const juce::String& folder)
        {
            juce::Array<juce::File> a;
            for (int i = 0; i < n; ++i)
                a.add (juce::File::getCurrentWorkingDirectory().getChildFile (folder).getChildFile (juce::String (i) + ".wav"));
            return a;
        };
        const auto s30 = pm::kit::splitIntoGroups (make (30, "x"), 4);
        expectEquals ((int) s30.size(), 3);
        if (s30.size() == 3)
        {
            expectEquals (s30[0].size(), 12);
            expectEquals (s30[2].size(), 6);
        }
        expect (pm::kit::splitIntoGroups (make (48, "x"), 4).size() == 4);
        expect (pm::kit::splitIntoGroups (make (49, "x"), 4).empty());
        expect (pm::kit::splitIntoGroups (make (13, "x"), 1).empty());

        // 5 folderów po 3 pliki = 15 plików: 5 grup wg folderów się nie mieści -> razem po 12 (2 grupy)
        juce::Array<juce::File> five;
        for (int f = 0; f < 5; ++f)
            five.addArray (make (3, "kit" + juce::String (f)));
        expectEquals ((int) pm::kit::splitIntoGroups (five, 4).size(), 2);
    }
};

static KitSplitTests kitSplitTests;
