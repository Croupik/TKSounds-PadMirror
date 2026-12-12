#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Midi/MidiBridge.h"

namespace pm::ui
{
    /** Połączenie z urządzeniem: tryb MIDI out (off / port / host), lista portów z "auto", kanał, status. */
    class DevicePanel : public juce::Component
    {
    public:
        DevicePanel (MidiBridge& bridge, juce::AudioProcessorValueTreeState& state);

        /** Wołać z timera edytora (odświeża listę portów i komunikat). */
        void update();

        void paint (juce::Graphics&) override;
        void resized() override;

        /** Podgląd MIDI z urządzenia (ostatnie komunikaty albo komunikat o wejściu). */
        std::function<juce::String()> midiInText;

    private:
        void rebuildDevices();
        void setParam (const juce::String& id, float plainValue);

        MidiBridge& bridge;
        juce::AudioProcessorValueTreeState& apvts;

        juce::Label status, midiIn;   // poza oknem (tekst stanu czyta okno)
        juce::ComboBox mode, port, channel;
        juce::StringArray shownIds;
        juce::String shownSelection;
    };
}
