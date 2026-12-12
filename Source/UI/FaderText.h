#pragma once

#include <juce_core/juce_core.h>
#include <cmath>

namespace pm::ui
{
    // Fadery grupy (kolejność jak w zapisie patternu, CC 102 + numer): nazwy, położenie „wyłączony” i opis wartości.
    inline juce::String faderName (int param)
    {
        static const char* names[12] = { "lvl", "ptc", "tim", "lpf", "hpf", "fx", "atk", "rel", "pan", "tune", "vel", "mod" };
        return param >= 0 && param < 12 ? names[param] : "?";
    }

    /** Położenie pokrętła, gdy fader jest wyłączony (brzmi jak bez fadera tam, gdzie się da). */
    inline double faderNeutral (int param)
    {
        switch (param)
        {
            case 0: case 3: case 10: return 127.0;     // lvl, lpf, vel
            case 1: case 8: case 9:  return 64.0;      // ptc, pan, tune
            case 7:                  return 127.0;     // rel
            default:                 return 0.0;       // hpf, atk
        }
    }

    inline bool faderBipolar (int param) { return param == 1 || param == 8 || param == 9; }

    inline juce::String faderText (int param, int v)
    {
        if (v < 0)
            return "off";
        auto hz = [] (int cc)
        {
            const double f = 20.0 * std::pow (1000.0, cc / 127.0);
            return f >= 1000.0 ? juce::String (f / 1000.0, 1) + " khz" : juce::String (juce::roundToInt (f)) + " hz";
        };
        switch (param)
        {
            case 0:
            {
                const double g = juce::square (v / 127.0);
                return g <= 0.0 ? juce::String ("-inf db") : juce::String (juce::Decibels::gainToDecibels (g), 1) + " db";
            }
            case 1:  { const double st = (v - 64) / 64.0 * 12.0; return (st > 0 ? "+" : "") + juce::String (st, 1) + " st"; }
            case 9:  { const int ct = juce::roundToInt ((v - 64) / 64.0 * 100.0); return (ct > 0 ? "+" : "") + juce::String (ct) + " ct"; }
            case 3:  return v >= 127 ? juce::String ("open") : hz (v);
            case 4:  return v <= 0 ? juce::String ("open") : hz (v);
            case 8:  { const int p = juce::roundToInt ((v - 64) / 63.0 * 100.0); return p == 0 ? juce::String ("c") : (p < 0 ? "l" : "r") + juce::String (std::abs (p)); }
            default: return juce::String (v);
        }
    }
}
