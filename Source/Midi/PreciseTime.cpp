#include "PreciseTime.h"

#if defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #pragma comment (lib, "winmm.lib")
 extern "C" __declspec(dllimport) unsigned int __stdcall timeBeginPeriod (unsigned int);
 extern "C" __declspec(dllimport) unsigned int __stdcall timeEndPeriod (unsigned int);
 #ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
  #define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
 #endif
#else
 #include <chrono>
 #include <thread>
#endif

namespace pm
{
#if defined (_WIN32)
    double hiResNowMs() noexcept
    {
        static const double msPerCount = []
        {
            LARGE_INTEGER f;
            QueryPerformanceFrequency (&f);
            return 1000.0 / (double) f.QuadPart;
        }();

        LARGE_INTEGER c;
        QueryPerformanceCounter (&c);
        return (double) c.QuadPart * msPerCount;
    }

    void sleepUntilMs (double targetMs) noexcept
    {
        // Timer wysokiej rozdzielczości (Windows 10 1803+), osobny dla każdego wątku.
        thread_local HANDLE timer = [] {
            HANDLE h = CreateWaitableTimerExW (nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
            return h != nullptr ? h : CreateWaitableTimerExW (nullptr, nullptr, 0, TIMER_ALL_ACCESS);
        }();

        constexpr double spinMs = 0.35;
        double remaining = targetMs - hiResNowMs();

        if (remaining > spinMs && timer != nullptr)
        {
            LARGE_INTEGER due;
            due.QuadPart = -(LONGLONG) ((remaining - spinMs) * 10000.0); // jednostki 100 ns, wartość ujemna = względna
            if (SetWaitableTimer (timer, &due, 0, nullptr, nullptr, FALSE))
                WaitForSingleObject (timer, INFINITE);
        }

        while (hiResNowMs() < targetMs)
            YieldProcessor();
    }

    ScopedHighResolutionTimer::ScopedHighResolutionTimer() noexcept   { timeBeginPeriod (1); }
    ScopedHighResolutionTimer::~ScopedHighResolutionTimer() noexcept  { timeEndPeriod (1); }

#else
    double hiResNowMs() noexcept
    {
        using namespace std::chrono;
        return duration<double, std::milli> (steady_clock::now().time_since_epoch()).count();
    }

    void sleepUntilMs (double targetMs) noexcept
    {
        constexpr double spinMs = 0.25;
        const double remaining = targetMs - hiResNowMs();

        if (remaining > spinMs)
            std::this_thread::sleep_for (std::chrono::duration<double, std::milli> (remaining - spinMs));

        while (hiResNowMs() < targetMs)
            std::this_thread::yield();
    }

    ScopedHighResolutionTimer::ScopedHighResolutionTimer() noexcept {}
    ScopedHighResolutionTimer::~ScopedHighResolutionTimer() noexcept {}
#endif
}
