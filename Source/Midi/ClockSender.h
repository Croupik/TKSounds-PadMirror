#pragma once

#include <juce_core/juce_core.h>
#include "Core/ClockMath.h"
#include "Core/TransportSnapshot.h"
#include "MidiBridge.h"

namespace pm
{
    /** Wątek o wysokim priorytecie, który wysyła do portu urządzenia:
          - komunikaty z kolejki wątku audio (nuty, CC) dokładnie w ich czasie,
          - MIDI clock 24 PPQN i start / stop wg transportu hosta (TransportSnapshot).
        Wątek audio nic tu nie blokuje: zapisuje tylko snapshot i kolejkę bez blokad. */
    class ClockSender : private juce::Thread
    {
    public:
        ClockSender (MidiBridge& bridge, const TransportSnapshot& transport);
        ~ClockSender() override;

        void start();
        void stop();

        /** Przełącznik clock on/off (dowolny wątek). */
        void setClockEnabled (bool enabled) noexcept   { clockEnabled.store (enabled, std::memory_order_relaxed); }

        /** false = tryb inny niż bezpośredni port: kolejka jest odrzucana, zegar zatrzymany. */
        void setActive (bool shouldBeActive) noexcept  { active.store (shouldBeActive, std::memory_order_relaxed); }

        uint32_t getTicksSent() const noexcept          { return ticksSent.load (std::memory_order_relaxed); }
        bool isClockRunning() const noexcept            { return clockRunning.load (std::memory_order_relaxed); }

        /** Po tylu ms bez nowego bloku audio uznajemy, że host przestał grać (np. zatrzymał silnik audio). */
        static constexpr double staleTransportMs = 300.0;

    private:
        void run() override;
        void send (uint8_t b0);

        MidiBridge& bridge;
        const TransportSnapshot& transport;
        ClockScheduler scheduler;

        std::atomic<bool> clockEnabled { true }, active { true }, clockRunning { false };
        std::atomic<uint32_t> ticksSent { 0 };
    };
}
