#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace pm::ui
{
    /** Mały monochromatyczny wyświetlacz z matrycą punktów 5 x 7 (własny krój, rysowany wektorowo).
        Wiersze tekstu; znak '~' przed tekstem = wiersz w negatywie (zaznaczenie). */
    class PixelDisplay : public juce::Component
    {
    public:
        static constexpr int columns = 20;
        static constexpr int rows = 4;

        void setLines (const juce::StringArray& newLines);
        void paint (juce::Graphics&) override;

        /** Zamienia polskie i inne znaki na te, które ma krój (A-Z, 0-9, kilka symboli). */
        static juce::String toDisplayText (const juce::String& s);

    private:
        juce::StringArray lines;
    };
}
