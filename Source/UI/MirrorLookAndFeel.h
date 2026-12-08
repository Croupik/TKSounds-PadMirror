#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Wygląd: jasnoszara matowa "obudowa", płaska grafika (bez gradientów, cieni i poświaty), ciemnoszare pady,
// intensywny pomarańcz jako kolor akcji / stanu aktywnego, oszczędnie czerń i biel. Wszystko wektorowo.

namespace pm::ui
{
    namespace colours
    {
        const juce::Colour body      { 0xffd8d8d4 };   // obudowa
        const juce::Colour bodyDark  { 0xffc6c6c1 };   // nadruk linii / rowki
        const juce::Colour bodyLight { 0xffe8e8e5 };   // gałki, przyciski
        const juce::Colour pad       { 0xff3a3a3a };
        const juce::Colour padText   { 0xffa8a8a4 };
        const juce::Colour ink       { 0xff141414 };   // czarny nadruk
        const juce::Colour inkSoft   { 0xff5c5c5a };   // drobne etykiety
        const juce::Colour white     { 0xfffafaf8 };
        const juce::Colour orange    { 0xffff5a14 };
        const juce::Colour screen    { 0xff161616 };   // wyświetlacz
        const juce::Colour screenOff { 0xff262626 };   // wygaszone piksele
        const juce::Colour screenOn  { 0xfff2f2ee };
    }

    /** Techniczny krój: monospace. */
    juce::Font mono (float height, bool bold = false);

    class MirrorLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        MirrorLookAndFeel();

        juce::Font getLabelFont (juce::Label&) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override;
        juce::Font getPopupMenuFont() override;
        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;

        void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                               float startAngle, float endAngle, juce::Slider&) override;

        void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                               float minSliderPos, float maxSliderPos, juce::Slider::SliderStyle, juce::Slider&) override;

        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                                   bool isMouseOverButton, bool isButtonDown) override;
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool isMouseOverButton, bool isButtonDown) override;

        void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool isMouseOverButton, bool isButtonDown) override;

        void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                           int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;
        void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

        void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
        void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                                bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                                const juce::String& shortcutKeyText, const juce::Drawable* icon,
                                const juce::Colour* textColour) override;

        void fillTextEditorBackground (juce::Graphics&, int width, int height, juce::TextEditor&) override;
        void drawTextEditorOutline (juce::Graphics&, int width, int height, juce::TextEditor&) override;

        void drawTooltip (juce::Graphics&, const juce::String& text, int width, int height) override;
        juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                               juce::Rectangle<int> parentArea) override;
    };
}
