#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Parametry automatyzowalne (APVTS). ID są w stanie sesji - po wydaniu ich nie zmieniać,
// nowe parametry tylko dopisywać. (Usunięte 2026-12-09 przed wydaniem: fxX, fxY, programChange, keysMode,
// keysPad, knobPickup - urządzenie z systemem 2.6 ich nie potrzebuje.)

namespace pm::param
{
    inline constexpr auto midiChannel    = "midiChannel";
    inline constexpr auto bridgeMode     = "bridgeMode";     // 0 = off, 1 = port bezpośrednio, 2 = przez hosta
    inline constexpr auto clockOn        = "clockOn";
    inline constexpr auto mirrorDelayMs  = "mirrorDelayMs";
    inline constexpr auto monitorDevice  = "monitorDevice";  // wycisza lustro
    inline constexpr auto mirrorLevel    = "mirrorLevel";
    inline constexpr auto multiOut       = "multiOut";       // false = wszystkie pady na main
    inline constexpr auto deviceSync     = "deviceSync";     // pady urządzenia (SysEx) -> lustro, eksperymentalne
    inline constexpr auto deviceModel    = "deviceModel";    // 0 = EP-133, 1 = EP-40, 2 = EP-1320 (Core/DeviceModel.h)
    inline constexpr auto autoSend       = "autoSend";       // nieużywany (od 2026-12-10 sync działa w obie strony); zostaje dla starych sesji / automatyki

    inline juce::String mute (int group)  { return "mute" + juce::String::charToString ((juce::juce_wchar) ('A' + group)); }
    inline juce::String solo (int group)  { return "solo" + juce::String::charToString ((juce::juce_wchar) ('A' + group)); }

    enum BridgeMode { bridgeOff = 0, bridgeDirect = 1, bridgeHost = 2 };

    namespace cc
    {
        constexpr int vibrato = 1;
        constexpr int sustain = 64;
    }

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
}
