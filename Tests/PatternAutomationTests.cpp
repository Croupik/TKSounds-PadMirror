#include <juce_audio_basics/juce_audio_basics.h>
#include "Core/EpProject.h"
#include "Core/PadMap.h"

// Automatyka faderów w patternie: zapis zdarzenia (bez numeru pada), odczyt, eksport do MIDI jako CC.
class PatternAutomationTests : public juce::UnitTest
{
public:
    PatternAutomationTests() : UnitTest ("Pattern fader automation", "PadMirror") {}

    void runTest() override
    {
        using namespace pm::ep;

        beginTest ("value <-> cc");
        expectEquals (faderValueToCc (0), 0);
        expectEquals (faderValueToCc (32767), 127);
        expectEquals (faderValueToCc (16384), 64);
        expectEquals (faderCcToValue (127), 32767);
        expectEquals (faderCcToValue (0), 0);
        for (int cc = 0; cc < 128; ++cc)
            expectEquals (faderValueToCc (faderCcToValue (cc)), cc);

        beginTest ("automation record: byte 2 = 0x01, byte 3 = parameter, value u16");
        Pattern p;
        p.group = 1;     // B
        p.number = 3;
        p.bars = 1;
        PatternEvent note;
        note.tick = 0; note.pad = pm::padFromGroupIndex (1, 0); note.type = 0; note.velocity = 100; note.duration = 24;
        PatternEvent fader;
        fader.tick = 96; fader.pad = pm::padFromGroupIndex (1, 0); fader.type = 1; fader.note = 3; fader.duration = 20000;
        p.events = { fader, note };

        const auto bytes = buildPattern (p);
        expectEquals ((int) bytes.size(), 4 + (int) eventBytes + (int) automationEventBytes);
        expectEquals ((int) bytes[2], 2);
        const uint8_t* rec = bytes.data() + 4 + eventBytes;   // po sortowaniu: nuta (tick 0), potem automatyka
        expectEquals ((int) (rec[0] | (rec[1] << 8)), 96);
        expectEquals ((int) rec[2], 1);
        expectEquals ((int) rec[3], 3);
        expectEquals ((int) (rec[4] | (rec[5] << 8)), 20000);

        TarMember m;
        m.name = "patterns/b03";
        m.data = bytes;
        Pattern back;
        expect (parsePattern (m, back));
        expectEquals ((int) back.events.size(), 2);
        if (back.events.size() == 2)
        {
            expectEquals (back.events[1].type, 1);
            expectEquals (back.events[1].note, 3);
            expectEquals (back.events[1].duration, 20000);
        }
        expect (buildPattern (back) == bytes, "round trip");

        beginTest ("device dump (OS 2.6.1): 6-byte fader records, mixed with a note");
        {
            // początek patternu a01 nagranego na urządzeniu (same ruchy faderów) + dopisana nuta
            const std::vector<uint8_t> dev { 0x01, 0x04, 0x04, 0x00,
                                             0x00, 0x00, 0x01, 0x0b, 0xe0, 0x62,
                                             0x00, 0x00, 0x01, 0x05, 0x18, 0x14,
                                             0x06, 0x00, 0x48, 0x3c, 0x64, 0x18, 0x00,
                                             0x06, 0x00, 0x01, 0x0b, 0x54, 0x7e };
            TarMember dm;
            dm.name = "patterns/a01";
            dm.data = dev;
            Pattern dp;
            expect (parsePattern (dm, dp));
            expectEquals ((int) dp.events.size(), 4);
            if (dp.events.size() == 4)
            {
                expectEquals (dp.events[0].type, 1);
                expectEquals (dp.events[0].note, 11);
                expectEquals (dp.events[0].duration, 0x62e0);
                expectEquals (dp.events[2].type, 0);
                expectEquals (dp.events[2].velocity, 100);
                expectEquals (dp.events[2].duration, 24);
                expectEquals (dp.events[3].tick, 6);
                expectEquals (dp.events[3].duration, 0x7e54);
            }
            expect (buildPattern (dp) == dev, "round trip of device bytes");
        }

        beginTest ("midi export: cc 102 + parameter on the group's channel");
        const auto midi = patternsToMidi ({ &back }, back.bars * ticksPerBar, 120.0f, "test");
        juce::MemoryInputStream in (midi.data(), midi.size(), false);
        juce::MidiFile mf;
        expect (mf.readFrom (in));
        int ccs = 0, notes = 0;
        for (int t = 0; t < mf.getNumTracks(); ++t)
            for (auto* e : *mf.getTrack (t))
            {
                if (e->message.isController())
                {
                    ++ccs;
                    expectEquals (e->message.getControllerNumber(), faderFirstCc + 3);
                    expectEquals (e->message.getChannel(), 2);
                    expectEquals (e->message.getControllerValue(), faderValueToCc (20000));
                    expectEquals ((int) e->message.getTimeStamp(), 96);
                }
                if (e->message.isNoteOn())
                    ++notes;
            }
        expectEquals (ccs, 1);
        expectEquals (notes, 1);
    }
};

static PatternAutomationTests patternAutomationTests;
