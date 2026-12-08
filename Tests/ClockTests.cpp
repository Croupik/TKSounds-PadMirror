#include <juce_core/juce_core.h>
#include <vector>
#include "Core/ClockMath.h"
#include "Core/ShortMidiQueue.h"
#include "Core/TransportSnapshot.h"

class ClockTests : public juce::UnitTest
{
public:
    ClockTests() : UnitTest ("MIDI clock generation", "PadMirror") {}

    void runTest() override
    {
        using namespace pm;
        using Ev = ClockScheduler::Event;

        beginTest ("tick math");
        expectWithinAbsoluteError (msPerTick (120.0), 500.0 / 24.0, 1.0e-9);
        expectEquals ((int) firstTickAtOrAfter (0.0), 0);
        expectEquals ((int) firstTickAtOrAfter (1.0), 24);
        expectEquals ((int) firstTickAtOrAfter (1.01), 25);
        expectEquals (songPositionFromPpq (0.0), 0);
        expectEquals (songPositionFromPpq (4.0), 16);
        expectEquals (songPositionFromPpq (4.2), 16);

        beginTest ("host mode: 24 ticks per quarter in a block");
        {
            // 120 BPM, 48 kHz: ćwierćnuta = 24000 próbek, takt zegara co 1000 próbek
            std::vector<int> offsets;
            const int n = forEachTickInBlock (0.0, 120.0, 48000.0, 48000, [&] (int o) { offsets.push_back (o); });
            expectEquals (n, 48);
            expectEquals (offsets.front(), 0);
            expectEquals (offsets[1], 1000);
            expectEquals (offsets.back(), 47000);

            // Blok zaczynający się w połowie taktu zegara
            offsets.clear();
            forEachTickInBlock (0.5 / 24.0, 120.0, 48000.0, 1000, [&] (int o) { offsets.push_back (o); });
            expectEquals ((int) offsets.size(), 1);
            expectEquals (offsets.front(), 500);

            // Ciągłość: kolejne bloki nie gubią ani nie dublują taktów
            int total = 0;
            double ppq = 0.123;
            for (int b = 0; b < 1000; ++b)
            {
                total += forEachTickInBlock (ppq, 133.0, 44100.0, 441, [] (int) {});
                ppq += 441.0 / (44100.0 * 60.0 / 133.0);
            }
            const auto expected = firstTickAtOrAfter (ppq) - firstTickAtOrAfter (0.123);
            expectEquals (total, (int) expected);
        }

        beginTest ("scheduler: start precedes the first tick, ticks on time, stop");
        {
            ClockScheduler s;
            s.setTransport (true, true, 0.0, 120.0, 1000.0);
            expect (s.popDue (999.0) == Ev::none);
            expect (s.popDue (1000.0) == Ev::start);
            expect (s.popDue (1000.0) == Ev::tick);
            expect (s.popDue (1000.0) == Ev::none);
            expectWithinAbsoluteError (s.nextEventWallMs (1000.0), 1000.0 + 500.0 / 24.0, 1.0e-6);

            // 1 s gry przy 120 BPM = 48 taktów zegara
            int ticks = 1;
            for (double t = 1000.0; t < 2000.0; t += 0.25)
                while (s.popDue (t) == Ev::tick)
                    ++ticks;
            expectEquals (ticks, 48);

            s.setTransport (true, false, 2.0, 120.0, 2000.0);
            expect (s.popDue (2000.0) == Ev::stop);
            expect (s.popDue (2100.0) == Ev::none);
        }

        beginTest ("scheduler: clock switch off sends stop");
        {
            ClockScheduler s;
            s.setTransport (true, true, 0.0, 120.0, 0.0);
            s.popDue (0.0);
            s.setTransport (false, true, 0.1, 120.0, 50.0);
            expect (s.popDue (50.0) == Ev::stop);
        }

        beginTest ("scheduler: block timing jitter is smoothed, not followed");
        {
            ClockScheduler s;
            s.setTransport (true, true, 0.0, 120.0, 0.0);
            juce::Random rng (42);
            double ppq = 0.0;
            for (int b = 0; b < 200; ++b)
            {
                ppq += 512.0 / 24000.0;   // bloki 512 próbek przy 48 kHz, 120 BPM
                const double trueWall = ppq * 500.0;
                s.setTransport (true, true, ppq, 120.0, trueWall + (rng.nextDouble() * 6.0 - 3.0));
            }
            const auto tick = s.getNextTick();
            expectWithinAbsoluteError (s.tickWallMs (tick), (double) tick * 500.0 / 24.0, 1.5);
        }

        beginTest ("scheduler: loop jump re-anchors");
        {
            ClockScheduler s;
            s.setTransport (true, true, 0.0, 120.0, 0.0);
            s.setTransport (true, true, 8.0, 120.0, 4000.0);
            s.setTransport (true, true, 0.0, 120.0, 4010.0);   // pętla wróciła na początek
            expectEquals ((int) s.getNextTick(), 0);
            expectWithinAbsoluteError (s.tickWallMs (0), 4010.0, 1.0e-6);
        }

        beginTest ("scheduler: tempo change keeps ticks going forward");
        {
            ClockScheduler s;
            s.setTransport (true, true, 0.0, 120.0, 0.0);
            s.popDue (0.0); s.popDue (0.0);            // start + takt 0
            for (double t = 0.0; t <= 1000.0; t += 0.5)
                while (s.popDue (t) == Ev::tick) {}
            const auto before = s.getNextTick();
            s.setTransport (true, true, 2.0, 140.0, 1000.0);
            expect (s.getNextTick() >= before);
            expectWithinAbsoluteError (s.tickWallMs (s.getNextTick()) - s.tickWallMs (s.getNextTick() - 1), msPerTick (140.0), 1.0e-6);
        }

        beginTest ("scheduler: a stalled thread does not burst late ticks");
        {
            ClockScheduler s;
            s.setTransport (true, true, 0.0, 120.0, 0.0);
            s.popDue (0.0); s.popDue (0.0);
            int burst = 0;
            while (s.popDue (300.0) == Ev::tick)
                ++burst;
            expect (burst <= 2);
        }

        beginTest ("lock-free MIDI queue");
        {
            ShortMidiQueue<8> q;
            for (int i = 0; i < 8; ++i)
                expect (q.push ({ { 0x90, (uint8_t) i, 100 }, 3, (double) i }));
            expect (! q.push ({ { 0x90, 0, 0 }, 3, 0.0 }));
            expectEquals ((int) q.getDroppedCount(), 1);
            for (int i = 0; i < 8; ++i)
            {
                auto* m = q.peek();
                expect (m != nullptr);
                expectEquals ((int) m->bytes[1], i);
                q.pop();
            }
            expect (q.peek() == nullptr);
        }

        beginTest ("transport snapshot round trip");
        {
            TransportSnapshot snap;
            snap.write ({ true, true, 12.5, 98.0, 1234.0 });
            TransportState st;
            expect (snap.read (st));
            expect (st.playing && st.ppqValid);
            expectWithinAbsoluteError (st.ppq, 12.5, 1.0e-12);
            expectWithinAbsoluteError (st.bpm, 98.0, 1.0e-12);
        }
    }
};

static ClockTests clockTests;
