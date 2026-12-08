#include "ClockSender.h"
#include "PreciseTime.h"

namespace pm
{
    ClockSender::ClockSender (MidiBridge& b, const TransportSnapshot& t)
        : juce::Thread ("PadMirror MIDI clock"), bridge (b), transport (t)
    {
    }

    ClockSender::~ClockSender()
    {
        stop();
    }

    void ClockSender::start()
    {
        if (isThreadRunning())
            return;

        const auto options = juce::Thread::RealtimeOptions{}.withPriority (9).withPeriodMs (1.0);

        if (! startRealtimeThread (options))
            startThread (juce::Thread::Priority::highest);
    }

    void ClockSender::stop()
    {
        signalThreadShouldExit();
        stopThread (2000);
    }

    void ClockSender::send (uint8_t b0)
    {
        bridge.sendNow (&b0, 1);
    }

    void ClockSender::run()
    {
        ScopedHighResolutionTimer hiRes;
        auto& queue = bridge.getQueue();
        uint32_t lastSequence = 0;
        bool wasActive = true;

        scheduler.reset();

        while (! threadShouldExit())
        {
            const double now = hiResNowMs();
            const bool isActive = active.load (std::memory_order_relaxed) && bridge.isOpen();

            // --- transport hosta -> harmonogram zegara -------------------------------------------------
            TransportState st;
            if (transport.read (st))
            {
                const auto seq = transport.getSequence();
                const bool stale = now - st.blockWallMs > staleTransportMs;
                const bool enabled = isActive && clockEnabled.load (std::memory_order_relaxed);

                if (seq != lastSequence || stale || ! enabled)
                {
                    lastSequence = seq;
                    scheduler.setTransport (enabled, st.playing && st.ppqValid && ! stale, st.ppq, st.bpm, st.blockWallMs);
                }
            }

            if (! isActive && wasActive)
                scheduler.setTransport (false, false, 0.0, 120.0, now);   // wymusza stop, jeśli zegar szedł

            const bool wasActiveBeforeThisLoop = wasActive;
            wasActive = isActive;

            // --- komunikaty z wątku audio, w kolejności czasu ----------------------------------------
            if (! isActive)
            {
                // Przy wyłączeniu trybu port wysyłamy od razu to, co zostało (np. note-off po przełączeniu
                // trybu), a resztę odrzucamy.
                if (wasActiveBeforeThisLoop && bridge.isOpen())
                    while (auto* m = queue.peek())
                    {
                        bridge.sendNow (m->bytes, m->size);
                        queue.pop();
                    }

                queue.clear();
            }
            else
            {
                while (auto* m = queue.peek())
                {
                    if (m->sendAtMs > hiResNowMs())
                        break;

                    bridge.sendNow (m->bytes, m->size);
                    queue.pop();
                }
            }

            // --- zegar --------------------------------------------------------------------------------
            for (;;)
            {
                const auto ev = scheduler.popDue (hiResNowMs());

                if (ev == ClockScheduler::Event::none)
                    break;

                switch (ev)
                {
                    case ClockScheduler::Event::start: send (midibytes::start); break;
                    case ClockScheduler::Event::stop:  send (midibytes::stop);  break;
                    case ClockScheduler::Event::tick:  send (midibytes::clock); ticksSent.fetch_add (1, std::memory_order_relaxed); break;
                    case ClockScheduler::Event::none:  break;
                }
            }

            clockRunning.store (scheduler.isRunning(), std::memory_order_relaxed);

            // --- sen do najbliższego zdarzenia (max 1 ms, żeby szybko odebrać nowe komunikaty) ---------
            const double nowAfter = hiResNowMs();
            double wake = nowAfter + (isActive ? 1.0 : 10.0);

            wake = std::min (wake, scheduler.nextEventWallMs (nowAfter));

            if (auto* m = queue.peek())
                wake = std::min (wake, m->sendAtMs);

            if (wake > nowAfter)
                sleepUntilMs (wake);
        }

        // Wyjście z wątku: jeśli zegar szedł, urządzenie dostaje stop.
        if (scheduler.isRunning() && bridge.isOpen())
            send (midibytes::stop);
    }
}
