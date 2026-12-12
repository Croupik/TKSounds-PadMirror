#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Wygląd okna jak w zatwierdzonej makiecie (2026-12-12, "PadMirror app redesign"): jasne, płaskie karty na szarym
// tle, ciemne pady, pomarańcz jako kolor akcji / stanu aktywnego, krój monospace (IBM Plex Mono, gdy jest
// wbudowany - inaczej Cascadia Mono / systemowy monospace). Wszystko wektorowo, bez gradientów i cieni.

namespace pm::ui
{
    /** Kolory okna - zależne od wybranego modelu urządzenia (EP-133 = kolory makiety, EP-40 / EP-1320 = ich obudowy). */
    struct Theme
    {
        juce::Colour body;        // tło okna
        juce::Colour bodyDark;    // linie podziału (nagłówek, pasek boczny, stopka)
        juce::Colour bodyLight;   // pola i przyciski
        juce::Colour pad;         // korpus pada
        juce::Colour padText;     // drobny nadruk na padzie (nazwa sampla, nuta, wyjście)
        juce::Colour padInk;      // etykieta pada
        juce::Colour padEdge;     // obwódka wybranego pada
        juce::Colour ink;         // tekst
        juce::Colour inkSoft;     // etykiety
        juce::Colour white;
        juce::Colour orange;      // kolor akcji / stanu aktywnego (akcent modelu)
        juce::Colour screen;      // wyświetlacz
        juce::Colour screenOff;   // puste pola wyświetlacza
        juce::Colour screenOn;    // znaki wyświetlacza

        juce::Colour panel;       // karty, nagłówek, stopka
        juce::Colour side;        // pasek boczny
        juce::Colour border;      // obwódka pól / przycisków
        juce::Colour faint;       // przygaszony tekst (parametry bez wpływu)
        juce::Colour orangeInk;   // pomarańczowy tekst na jasnym tle
        juce::Colour orangeLight; // pomarańczowy tekst na ciemnym tle
        juce::Colour good;        // stan w porządku (tekst)
        juce::Colour goodDot;     // kropka "połączono"
        juce::Colour padEmpty;    // pusty pad
        juce::Colour groove;      // rowek suwaka / tor gałki
        juce::Colour knob;        // korpus dużej gałki
        juce::Colour wave;        // przebieg na padzie
        juce::Colour dark;        // ciemne paski (status w nagłówku, wybrana zakładka, utwór)

        static Theme forModel (int model);
    };

    /** Motyw okna, które jest właśnie budowane (konstruktory komponentów). Ustawia go edytor tuż przed
        zbudowaniem panelu; przy rysowaniu komponenty biorą motyw ze swojego LookAndFeel (themeOf) -
        kilka okien z różnymi modelami rysuje się poprawnie. */
    inline Theme buildTheme = Theme::forModel (0);

    /** Motyw komponentu (z jego MirrorLookAndFeel; poza oknem pluginu - buildTheme). */
    const Theme& themeOf (const juce::Component& c);

    /** Krój okna w rozmiarze jak w CSS (px = wysokość em), grubość 400 / 500 / 600 / 700. */
    juce::Font font (float px, int weight = 400);

    /** Szerokość tekstu w danym kroju. */
    float textWidth (const juce::Font& f, const juce::String& text);

    /** Dawny krój (wysokość JUCE) - pomoc i okno wyboru sampli. */
    juce::Font mono (float height, bool bold = false);

    /** Rysowanie jak w makiecie. */
    namespace draw
    {
        void text (juce::Graphics&, const juce::String&, juce::Rectangle<float>, float px, int weight, juce::Colour,
                   juce::Justification = juce::Justification::centredLeft);
        /** Tekst z zawijaniem słów (jak w przeglądarce), wiersze co lineHeight; zwraca wysokość. */
        float wrapped (juce::Graphics&, const juce::String&, juce::Rectangle<float>, float px, int weight, juce::Colour,
                       float lineHeight, juce::Justification = juce::Justification::topLeft);
        void card (juce::Graphics&, juce::Rectangle<float>, juce::Colour fill, float radius = 8.0f);
        void dashedBox (juce::Graphics&, juce::Rectangle<float>, juce::Colour, float thickness, float radius, float dash = 4.0f);
    }

    /** Właściwości przycisków (getProperties): "kind" = "primary" (zawsze pomarańczowy), "dashed", "tab", "plain"
        (sam tekst), "link"; "hint" = drugi wiersz zakładki; "radius"; "fontPx"; "weight". Przełącznik ("ToggleButton"):
        "kind" = "square" (kwadrat 10 px jak w stopce), inaczej pole 16 px z ptaszkiem. Suwak: "kind" = "knob"
        (duża gałka), "line" (cienki tor jak w makiecie), "box" (wartość w polu, przeciąganie w poziomie). */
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
        juce::Label* createSliderTextBox (juce::Slider&) override;
        int getSliderThumbRadius (juce::Slider&) override;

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
        void getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardMenuItemHeight,
                                        int& idealWidth, int& idealHeight) override;

        void fillTextEditorBackground (juce::Graphics&, int width, int height, juce::TextEditor&) override;
        void drawTextEditorOutline (juce::Graphics&, int width, int height, juce::TextEditor&) override;

        void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int width, int height, bool isScrollbarVertical,
                            int thumbStartPosition, int thumbSize, bool isMouseOver, bool isMouseDown) override;
        int getDefaultScrollbarWidth() override { return 8; }

        void drawTooltip (juce::Graphics&, const juce::String& text, int width, int height) override;
        juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                               juce::Rectangle<int> parentArea) override;
    };
}
