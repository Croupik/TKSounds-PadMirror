#pragma once

// Precyzyjny zegar i usypianie dla wątku zegara MIDI. Osobny plik .cpp, żeby nagłówki systemowe
// (windows.h) nie mieszały się z JUCE.

namespace pm
{
    /** Monotoniczny czas w ms (wysoka rozdzielczość). Ten sam zegar w wątku audio i w wątku zegara. */
    double hiResNowMs() noexcept;

    /** Usypia wątek do chwili targetMs (wg hiResNowMs) z dokładnością rzędu 0.1 ms:
        większość czasu śpi (na Windows - timer wysokiej rozdzielczości), końcówkę dociąga aktywnym czekaniem. */
    void sleepUntilMs (double targetMs) noexcept;

    /** Na Windows podnosi rozdzielczość zegara systemu (timeBeginPeriod) na czas życia obiektu. */
    struct ScopedHighResolutionTimer
    {
        ScopedHighResolutionTimer() noexcept;
        ~ScopedHighResolutionTimer() noexcept;
    };
}
