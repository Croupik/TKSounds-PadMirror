#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Wygląd: jasnoszara matowa "obudowa", płaska grafika (bez gradientów, cieni i poświaty), ciemnoszare pady,
// intensywny pomarańcz jako kolor akcji / stanu aktywnego, oszczędnie czerń i biel. Wszystko wektorowo.

namespace pm::ui
{
    /** Kolory okna - zależne od wybranego modelu urządzenia (EP-133 / EP-40 / EP-1320). */
    struct Theme
    {
        juce::Colour body;        // obudowa
        juce::Colour bodyDark;    // nadruk linii / rowki
        juce::Colour bodyLight;   // gałki, przyciski
        juce::Colour pad;         // korpus pada
        juce::Colour padText;     // nadruk na padzie (etykieta, nuta)
        juce::Colour padInk;      // nazwa sampla na padzie
        juce::Colour padEdge;     // obwódka wybranego pada
        juce::Colour ink;         // czarny nadruk
        juce::Colour inkSoft;     // drobne etykiety
        juce::Colour white;
        juce::Colour orange;      // kolor akcji / stanu aktywnego (akcent modelu)
        juce::Colour screen;      // wyświetlacz
        juce::Colour screenOff;   // wygaszone piksele
        juce::Colour screenOn;

        static Theme forModel (int model);
    };

    /** Motyw okna, które jest właśnie budowane (konstruktory komponentów). Ustawia go edytor tuż przed
        zbudowaniem panelu; przy rysowaniu komponenty biorą motyw ze swojego LookAndFeel (themeOf) -
        kilka okien z różnymi modelami rysuje się poprawnie. */
    inline Theme buildTheme = Theme::forModel (0);

    /** Motyw komponentu (z jego MirrorLookAndFeel; poza oknem pluginu - colours). */
    const Theme& themeOf (const juce::Component& c);

    /** Techniczny krój: monospace. */
    juce::Font mono (float height, bool bold = false);

    class MirrorLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        explicit MirrorLookAndFeel (const Theme& theme);

        const Theme theme;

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
