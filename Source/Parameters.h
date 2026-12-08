#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Parametry automatyzowalne (APVTS). ID są w stanie sesji - po wydaniu ich nie zmieniać,
// nowe parametry tylko dopisywać.

namespace pm::param
{
    inline constexpr auto midiChannel    = "midiChannel";
    inline constexpr auto bridgeMode     = "bridgeMode";     // 0 = off, 1 = port bezpośrednio, 2 = przez hosta
    inline constexpr auto clockOn        = "clockOn";
    inline constexpr auto fxX            = "fxX";            // CC 12
    inline constexpr auto fxY            = "fxY";            // CC 13
    inline constexpr auto programChange  = "programChange";  // eksperymentalne: przekazuj program change
    inline constexpr auto mirrorDelayMs  = "mirrorDelayMs";
    inline constexpr auto monitorDevice  = "monitorDevice";  // wycisza lustro
    inline constexpr auto mirrorLevel    = "mirrorLevel";
    inline constexpr auto keysMode       = "keysMode";
    inline constexpr auto keysPad        = "keysPad";
    inline constexpr auto multiOut       = "multiOut";       // false = wszystkie pady na main
    inline constexpr auto knobPickup     = "knobPickup";     // miękkie przejęcie gałek X / Y urządzenia

    inline juce::String mute (int group)  { return "mute" + juce::String::charToString ((juce::juce_wchar) ('A' + group)); }
    inline juce::String solo (int group)  { return "solo" + juce::String::charToString ((juce::juce_wchar) ('A' + group)); }

    enum BridgeMode { bridgeOff = 0, bridgeDirect = 1, bridgeHost = 2 };

    namespace cc
    {
        constexpr int vibrato = 1;
        constexpr int fxX = 12;
        constexpr int fxY = 13;
        constexpr int sustain = 64;
    }

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
}
