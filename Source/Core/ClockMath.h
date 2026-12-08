#pragma once

#include <cmath>
#include <cstdint>
#include <limits>

// Generowanie MIDI clock (24 PPQN) i start/stop - czysta logika bez wątków i bez JUCE, żeby dało się ją testować.

namespace pm
{
    constexpr int clockPpqn = 24;

    namespace midibytes
    {
        constexpr uint8_t clock    = 0xF8;
        constexpr uint8_t start    = 0xFA;
        constexpr uint8_t cont     = 0xFB;
        constexpr uint8_t stop     = 0xFC;
        constexpr uint8_t songPos  = 0xF2;
    }

    inline double msPerQuarter (double bpm) noexcept  { return 60000.0 / bpm; }
    inline double msPerTick (double bpm) noexcept     { return msPerQuarter (bpm) / clockPpqn; }

    /** Indeks pierwszego taktu zegara (1/24 ćwierćnuty) w pozycji >= ppq. */
    inline int64_t firstTickAtOrAfter (double ppq) noexcept
    {
        return (int64_t) std::ceil (ppq * clockPpqn - 1.0e-7);
    }

    inline double ppqOfTick (int64_t tick) noexcept   { return (double) tick / clockPpqn; }

    /** Song Position Pointer: liczba szesnastek od początku utworu (14 bitów). */
    inline int songPositionFromPpq (double ppq) noexcept
    {
        const auto sixteenths = (int) std::floor (ppq * 4.0 + 1.0e-7);
        return sixteenths < 0 ? 0 : (sixteenths > 16383 ? 16383 : sixteenths);
    }

    /** Woła fn (sampleOffset) dla każdego taktu zegara wypadającego w bloku audio (tryb "przez hosta").
        Zwraca liczbę taktów. */
    template <typename Fn>
    int forEachTickInBlock (double ppqAtBlockStart, double bpm, double sampleRate, int numSamples, Fn&& fn)
    {
        if (bpm <= 0.0 || sampleRate <= 0.0 || numSamples <= 0)
            return 0;

        const double samplesPerQuarter = sampleRate * 60.0 / bpm;
        const double ppqAtBlockEnd = ppqAtBlockStart + numSamples / samplesPerQuarter;
        int count = 0;

        for (auto tick = firstTickAtOrAfter (ppqAtBlockStart); ppqOfTick (tick) < ppqAtBlockEnd - 1.0e-9; ++tick)
        {
            auto offset = (int) std::floor ((ppqOfTick (tick) - ppqAtBlockStart) * samplesPerQuarter + 1.0e-6);
            offset = offset < 0 ? 0 : (offset >= numSamples ? numSamples - 1 : offset);
            fn (offset);
            ++count;
        }

        return count;
    }

    /** Harmonogram zegara w czasie rzeczywistym (ms zegara systemowego).
        Wątek zegara podaje mu co chwilę stan transportu hosta i pyta o zdarzenia, których czas minął.

        Czas taktu n = origin + n * msPerTick, gdzie origin = czas zegara ściennego pozycji ppq 0 przy bieżącym tempie.
        Kolejne pomiary transportu (co blok audio, z rozrzutem czasu wywołań processBlock) wygładzają origin,
        skoki (przewinięcie, pętla, zmiana tempa) ustawiają go od nowa. */
    class ClockScheduler
    {
    public:
        enum class Event { none, start, stop, tick };

        /** Ile ms odchyłki uznajemy za skok pozycji (a nie rozrzut czasu bloków). */
        double jumpToleranceMs = 25.0;
        /** Współczynnik wygładzania origin (0..1). */
        double smoothing = 0.08;
        /** Spóźnienie, po którym zamiast serii zaległych taktów wysyłamy tylko bieżący. */
        double maxLateMs = 15.0;

        void reset() noexcept
        {
            running = pendingStart = pendingStop = false;
            nextTick = 0;
            origin = 0.0;
            bpm = 120.0;
        }

        /** Stan transportu z bloku audio: czy gra, pozycja ppq na początku bloku, tempo, czas zegara ściennego
            początku bloku. enabled = przełącznik clock on/off. */
        void setTransport (bool enabled, bool playing, double ppq, double newBpm, double blockWallMs) noexcept
        {
            if (! enabled || ! playing || newBpm <= 0.0)
            {
                if (running)
                {
                    pendingStop = true;
                    pendingStart = false;
                }

                running = false;
                return;
            }

            const double candidate = blockWallMs - ppq * msPerQuarter (newBpm);

            if (! running)
            {
                running = true;
                pendingStart = true;
                pendingStop = false;
                bpm = newBpm;
                origin = candidate;
                nextTick = firstTickAtOrAfter (ppq);
                return;
            }

            const bool tempoChanged = std::abs (newBpm - bpm) > 1.0e-6;
            const bool jumped = std::abs (candidate - origin) > jumpToleranceMs;

            if (tempoChanged || jumped)
            {
                // Następny takt to pierwszy po bieżącej pozycji - ale nie cofamy się przed już wysłane takty
                // (przy zmianie tempa) chyba, że pozycja naprawdę skoczyła (pętla / przewinięcie).
                bpm = newBpm;
                origin = candidate;
                const auto tickNow = firstTickAtOrAfter (ppq);

                if (jumped && ! tempoChanged)
                    nextTick = tickNow;
                else if (tickNow > nextTick)
                    nextTick = tickNow;
                else if (nextTick - tickNow > clockPpqn) // daleko w przyszłości = skok w tył przy zmianie tempa
                    nextTick = tickNow;

                return;
            }

            origin += (candidate - origin) * smoothing;
        }

        bool isRunning() const noexcept { return running; }

        double tickWallMs (int64_t tick) const noexcept   { return origin + (double) tick * msPerTick (bpm); }

        /** Czas następnego zdarzenia (do usypiania wątku). +inf = nic zaplanowanego. */
        double nextEventWallMs (double nowMs) const noexcept
        {
            if (pendingStop)
                return nowMs;

            if (running)
                return tickWallMs (nextTick);

            return std::numeric_limits<double>::infinity();
        }

        /** Zwraca zdarzenie, którego czas już minął (wołać w pętli aż do Event::none). */
        Event popDue (double nowMs) noexcept
        {
            if (pendingStop)
            {
                pendingStop = false;
                return Event::stop;
            }

            if (! running)
                return Event::none;

            const double due = tickWallMs (nextTick);

            if (nowMs < due)
                return Event::none;

            if (pendingStart)
            {
                pendingStart = false;   // Start tuż przed pierwszym taktem: kolejny takt = pierwszy krok
                return Event::start;
            }

            if (nowMs - due > maxLateMs)
            {
                // Wątek się spóźnił (np. system zawiesił go na chwilę): pomiń zaległe takty zamiast wysyłać serię.
                const auto behind = (int64_t) std::floor ((nowMs - due) / msPerTick (bpm));
                nextTick += behind;
            }

            ++nextTick;
            return Event::tick;
        }

        int64_t getNextTick() const noexcept { return nextTick; }

    private:
        bool running = false, pendingStart = false, pendingStop = false;
        int64_t nextTick = 0;
        double origin = 0.0;
        double bpm = 120.0;
    };
}
