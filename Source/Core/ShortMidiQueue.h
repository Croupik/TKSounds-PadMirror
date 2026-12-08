#pragma once

#include <array>
#include <atomic>
#include <cstdint>

// Kolejka jeden-pisarz / jeden-czytelnik krótkich komunikatów MIDI (do 3 bajtów) z czasem wysłania.
// Stała pojemność, bez alokacji i blokad - pisze wątek audio, czyta wątek wysyłający do urządzenia.

namespace pm
{
    struct ShortMidi
    {
        uint8_t bytes[3] {};
        uint8_t size = 0;
        double sendAtMs = 0.0;   // czas zegara ściennego (Time::getMillisecondCounterHiRes)
    };

    template <size_t Capacity>
    class ShortMidiQueue
    {
        static_assert ((Capacity & (Capacity - 1)) == 0, "Capacity must be a power of two");

    public:
        /** Wątek pisarza. false = kolejka pełna (komunikat odrzucony). */
        bool push (const ShortMidi& m) noexcept
        {
            const auto w = writeIndex.load (std::memory_order_relaxed);
            const auto r = readIndex.load (std::memory_order_acquire);

            if (w - r >= Capacity)
            {
                dropped.fetch_add (1, std::memory_order_relaxed);
                return false;
            }

            items[w & (Capacity - 1)] = m;
            writeIndex.store (w + 1, std::memory_order_release);
            return true;
        }

        /** Wątek czytelnika: podgląd najstarszego elementu. */
        const ShortMidi* peek() const noexcept
        {
            const auto r = readIndex.load (std::memory_order_relaxed);
            const auto w = writeIndex.load (std::memory_order_acquire);
            return r == w ? nullptr : &items[r & (Capacity - 1)];
        }

        void pop() noexcept
        {
            readIndex.store (readIndex.load (std::memory_order_relaxed) + 1, std::memory_order_release);
        }

        /** Tylko wątek czytelnika. */
        void clear() noexcept
        {
            readIndex.store (writeIndex.load (std::memory_order_acquire), std::memory_order_release);
        }

        uint32_t getDroppedCount() const noexcept { return dropped.load (std::memory_order_relaxed); }

    private:
        std::array<ShortMidi, Capacity> items {};
        std::atomic<uint64_t> writeIndex { 0 }, readIndex { 0 };
        std::atomic<uint32_t> dropped { 0 };
    };
}
