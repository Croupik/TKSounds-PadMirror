#pragma once

#include <atomic>
#include <cstdint>

// Stan transportu hosta przekazywany z wątku audio do wątku zegara MIDI bez blokad (seqlock:
// pisarz nigdy nie czeka, czytelnik ponawia odczyt, gdy trafi na zapis w toku).

namespace pm
{
    struct TransportState
    {
        bool playing = false;
        bool ppqValid = false;
        double ppq = 0.0;
        double bpm = 120.0;
        double blockWallMs = 0.0;   // Time::getMillisecondCounterHiRes() na początku bloku
    };

    class TransportSnapshot
    {
    public:
        /** Wątek audio. Wait-free. */
        void write (const TransportState& s) noexcept
        {
            const auto seq = sequence.load (std::memory_order_relaxed);
            sequence.store (seq + 1, std::memory_order_relaxed);
            std::atomic_thread_fence (std::memory_order_release);

            playing.store (s.playing, std::memory_order_relaxed);
            ppqValid.store (s.ppqValid, std::memory_order_relaxed);
            ppq.store (s.ppq, std::memory_order_relaxed);
            bpm.store (s.bpm, std::memory_order_relaxed);
            wallMs.store (s.blockWallMs, std::memory_order_relaxed);

            std::atomic_thread_fence (std::memory_order_release);
            sequence.store (seq + 2, std::memory_order_relaxed);
        }

        /** Dowolny inny wątek. Zwraca false, gdy nie udało się uzyskać spójnego odczytu (rzadkie). */
        bool read (TransportState& out) const noexcept
        {
            for (int attempt = 0; attempt < 16; ++attempt)
            {
                const auto before = sequence.load (std::memory_order_acquire);

                if ((before & 1u) != 0)
                    continue;

                out.playing     = playing.load (std::memory_order_relaxed);
                out.ppqValid    = ppqValid.load (std::memory_order_relaxed);
                out.ppq         = ppq.load (std::memory_order_relaxed);
                out.bpm         = bpm.load (std::memory_order_relaxed);
                out.blockWallMs = wallMs.load (std::memory_order_relaxed);

                std::atomic_thread_fence (std::memory_order_acquire);

                if (sequence.load (std::memory_order_relaxed) == before)
                    return true;
            }

            return false;
        }

        uint32_t getSequence() const noexcept { return sequence.load (std::memory_order_acquire); }

    private:
        std::atomic<uint32_t> sequence { 0 };
        std::atomic<bool> playing { false }, ppqValid { false };
        std::atomic<double> ppq { 0.0 }, bpm { 120.0 }, wallMs { 0.0 };
    };
}
