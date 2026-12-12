#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace pm::ui
{
    /** Wybór sampli, gdy upuszczony folder ma ich więcej, niż zmieści się w grupach (12 na grupę, od grupy
        upuszczenia do D): lista z checkboxami, licznik wybranych / miejsca, "load" aktywne dopiero, gdy się mieści.
        Nakładka na okno pluginu. */
    class SamplePicker : public juce::Component
    {
    public:
        SamplePicker();
        ~SamplePicker() override;

        void show (const juce::Array<juce::File>& files, int capacity, const juce::String& where,
                   std::function<void (const juce::Array<juce::File>&)> onLoad);

        void paint (juce::Graphics&) override;
        void resized() override;

        static constexpr int rowHeight = 22;

    private:
        void updateCount();
        juce::Array<juce::File> chosen() const;

        juce::Array<juce::File> files;
        int capacity = 0;
        std::function<void (const juce::Array<juce::File>&)> onLoad;

        juce::Label title, count, hint;
        juce::Component rows;
        juce::OwnedArray<juce::ToggleButton> boxes;
        juce::Viewport viewport;
        juce::TextButton firstButton, noneButton { "none" }, cancelButton { "cancel" }, loadButton { "load" };
    };
}
