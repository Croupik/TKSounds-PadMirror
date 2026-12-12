#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Sampler/SampleLibrary.h"

namespace pm::ui
{
    /** Waveform of the selected pad with draggable start / end markers (sample trim).
        Writes PadSettings::trimStart / trimEnd; onTrimEdited fires when the user finishes a drag
        (used to send the new trim to the device). */
    class TrimView : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit TrimView (SampleLibrary& library);

        void setPad (int pad);
        /** Call regularly (timer): rebuilds the overview when the pad's sample changes, repaints on trim changes. */
        void refresh();

        std::function<void (int pad)> onTrimEdited;

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void resized() override;

    private:
        void rebuildPeaks();
        float xToFraction (float x) const;
        float fractionToX (float f) const;
        juce::Rectangle<float> waveArea() const;

        SampleLibrary& library;
        int pad = 0;
        const void* shownSample = nullptr;
        double lengthSeconds = 0.0;
        std::vector<std::pair<float, float>> peaks;   // min / max per column
        float shownStart = 0.0f, shownEnd = 1.0f;
        int dragging = 0;                             // 0 none, 1 start, 2 end
        bool edited = false;
    };
}
