#include "Parameters.h"
#include "Core/PadMap.h"

namespace pm::param
{
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
    {
        using namespace juce;
        AudioProcessorValueTreeState::ParameterLayout layout;

        auto pid = [] (const String& id) { return ParameterID { id, 1 }; };

        layout.add (std::make_unique<AudioParameterInt> (pid (midiChannel), "midi channel", 1, 16, 1));

        layout.add (std::make_unique<AudioParameterChoice> (pid (bridgeMode), "midi out",
                                                            StringArray { "off", "port", "host" }, bridgeDirect));

        layout.add (std::make_unique<AudioParameterBool> (pid (clockOn), "clock", true));

        layout.add (std::make_unique<AudioParameterFloat> (pid (mirrorDelayMs), "mirror delay",
                                                           NormalisableRange<float> (0.0f, 500.0f, 0.1f, 0.5f), 0.0f,
                                                           AudioParameterFloatAttributes().withLabel ("ms")));

        layout.add (std::make_unique<AudioParameterBool> (pid (monitorDevice), "monitor device", false));

        layout.add (std::make_unique<AudioParameterFloat> (pid (mirrorLevel), "mirror level",
                                                           NormalisableRange<float> (-60.0f, 6.0f, 0.1f, 2.0f), 0.0f,
                                                           AudioParameterFloatAttributes().withLabel ("dB")));

        for (int g = 0; g < pm::numGroups; ++g)
        {
            const auto letter = String::charToString ((juce_wchar) ('a' + g));
            layout.add (std::make_unique<AudioParameterBool> (pid (mute (g)), "mute " + letter, false));
            layout.add (std::make_unique<AudioParameterBool> (pid (solo (g)), "solo " + letter, false));
        }

        layout.add (std::make_unique<AudioParameterBool> (pid (multiOut), "multi-out", true));
        layout.add (std::make_unique<AudioParameterBool> (pid (deviceSync), "sync with device", true));
        layout.add (std::make_unique<AudioParameterBool> (pid (autoSend), "auto send to device", true));
        layout.add (std::make_unique<AudioParameterChoice> (pid (deviceModel), "device model",
                                                            StringArray { "EP-133 K.O. II", "EP-40 riddim", "EP-1320 medieval" }, 0));

        return layout;
    }
}
