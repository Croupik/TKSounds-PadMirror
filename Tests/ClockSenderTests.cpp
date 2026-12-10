#include <juce_audio_devices/juce_audio_devices.h>
#include <vector>
#include "Midi/ClockSender.h"
#include "Midi/PreciseTime.h"

// Test w czasie rzeczywistym: prawdziwy wątek zegara, "host" symulowany blokami 512 próbek z rozrzutem czasu wywołań.
class ClockSenderTests : public juce::UnitTest
{
public:
    ClockSenderTests() : UnitTest ("Clock thread timing (real time, ~2 s)", "PadMirror") {}

    void runTest() override
    {
        using namespace pm;

        struct Sent { uint8_t b0, b1; double t; };
        std::vector<Sent> sent;
        sent.reserve (4096);
        juce::CriticalSection sentLock;

        MidiBridge bridge;
        TransportSnapshot transport;
        bridge.setTestSink ([&] (const uint8_t* bytes, int size)
        {
            const juce::ScopedLock sl (sentLock);
            sent.push_back ({ bytes[0], size > 1 ? bytes[1] : (uint8_t) 0, hiResNowMs() });
        });

        ClockSender clock (bridge, transport);
        clock.setActive (true);
        clock.setClockEnabled (true);
        clock.start();

        beginTest ("ticks at 120 BPM: start first, 20.83 ms apart, low jitter; queued notes on time");

        const double bpm = 120.0, sr = 48000.0;
        const int block = 512;
        const double blockMs = block * 1000.0 / sr;
        const double t0 = hiResNowMs() + 20.0;
        juce::Random rng (7);
        double noteSendAt = 0.0;
        double firstBlockWrittenAt = 0.0;

        for (int b = 0; b < (int) (2000.0 / blockMs); ++b)
        {
            // host przetwarza blok "z wyprzedzeniem" i z rozrzutem 0-3 ms
            const double ideal = t0 + b * blockMs;
            sleepUntilMs (ideal + rng.nextDouble() * 3.0);

            TransportState ts;
            ts.playing = true;
            ts.ppqValid = true;
            ts.bpm = bpm;
            ts.ppq = b * block / (sr * 60.0 / bpm);
            ts.blockWallMs = ideal;
            transport.write (ts);

            if (b == 0)
                firstBlockWrittenAt = hiResNowMs();

            if (b == 100)
            {
                noteSendAt = ideal + 5.0;
                bridge.enqueue ({ { 0x90, 60, 100 }, 3, noteSendAt });
            }
        }

        transport.write ({ false, true, 0.0, bpm, hiResNowMs() });
        juce::Thread::sleep (50);
        clock.stop();

        const juce::ScopedLock sl (sentLock);

        std::vector<double> ticks;
        int starts = 0, stops = 0;
        double noteAt = -1.0;
        bool startBeforeTicks = false;

        for (auto& s : sent)
        {
            if (s.b0 == 0xF8) ticks.push_back (s.t);
            if (s.b0 == 0xFA) { ++starts; startBeforeTicks = ticks.empty(); }
            if (s.b0 == 0xFC) ++stops;
            if (s.b0 == 0x90) noteAt = s.t;
        }

        expectEquals (starts, 1);
        expect (startBeforeTicks, "start must precede the first clock");
        expectEquals (stops, 1);
        expect (ticks.size() > 80, "expected ~96 ticks in 2 s, got " + juce::String ((int) ticks.size()));

        // Tick 0 is due at the first block's start (ppq 0), but the clock thread only learns about playback when
        // that block's transport arrives, i.e. after the host's call delay (here 0-3 ms plus the test thread's own
        // wake-up lateness, which is several ms on macOS). So tick 0 is checked against that arrival, and the
        // jitter below starts from tick 1.
        if (! ticks.empty())
        {
            logMessage ("first tick sent " + juce::String (ticks[0] - firstBlockWrittenAt, 3) + " ms after the first block arrived");
            expect (ticks[0] - firstBlockWrittenAt < 1.5, "first tick too late after the first block");
        }

        double sum = 0.0, maxDev = 0.0;
        const double expected = msPerTick (bpm);
        for (size_t i = 2; i < ticks.size(); ++i)
        {
            const double d = ticks[i] - ticks[i - 1];
            sum += d;
            maxDev = juce::jmax (maxDev, std::abs (d - expected));
        }

        const double mean = sum / (double) (ticks.size() - 2);
        logMessage ("ticks " + juce::String ((int) ticks.size()) + ", mean interval " + juce::String (mean, 3)
                    + " ms (expected " + juce::String (expected, 3) + "), max deviation " + juce::String (maxDev, 3) + " ms");

        expectWithinAbsoluteError (mean, expected, 0.1);
        expect (maxDev < 2.0, "tick jitter too high: " + juce::String (maxDev, 3) + " ms");

        expect (noteAt > 0.0, "queued note not sent");
        logMessage ("note sent " + juce::String (noteAt - noteSendAt, 3) + " ms after its timestamp");
        expect (noteAt >= noteSendAt - 0.01 && noteAt - noteSendAt < 1.5, "queued note timing off");
    }
};

static ClockSenderTests clockSenderTests;
