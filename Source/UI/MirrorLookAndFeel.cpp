#include "MirrorLookAndFeel.h"

#if __has_include (<BinaryData.h>)
 #include <BinaryData.h>
#endif

namespace pm::ui
{
    Theme Theme::forModel (int model)
    {
        auto c = [] (juce::uint32 argb) { return juce::Colour (argb); };
        Theme t;
        switch (model)
        {
            case 1:   // EP-40 riddim: kremowa obudowa, jasne klawisze, zielony wyświetlacz, pomarańcz
                t = { c (0xffded8c6), c (0xffc5bea8), c (0xfffbf8f0), c (0xff3b3a33), c (0xffcdc7b4), c (0xfff6f3ea),
                      c (0xffe2532a), c (0xff1e1c17), c (0xff5d5848), c (0xffffffff), c (0xffe2532a),
                      c (0xff1d5a42), c (0xff23664c), c (0xffe9f3dc) };
                t.panel = c (0xfff3efe4); t.side = c (0xffeae5d6); t.border = c (0xffa49d88); t.faint = c (0xff837d6b);
                t.orangeInk = c (0xffb03c18); t.orangeLight = c (0xffff8a5a); t.good = c (0xff2f7a45); t.goodDot = c (0xff5ad17a);
                t.padEmpty = c (0xff5d5848); t.groove = c (0xffd6d0bd); t.knob = c (0xff2e2d27); t.wave = c (0xff8f8a78);
                t.dark = c (0xff1e1c17);
                break;
            case 2:   // EP-1320 medieval: oliwkowo-piaskowa obudowa, ciemne bordowe pady, czerwień
                t = { c (0xffb4a87e), c (0xff9a8e66), c (0xfff3ead4), c (0xff4a2b26), c (0xffc9a99b), c (0xfff3e9d2),
                      c (0xffc4321f), c (0xff221c13), c (0xff4c4331), c (0xffffffff), c (0xffc4321f),
                      c (0xff17140f), c (0xff29231a), c (0xffff6a4a) };
                t.panel = c (0xffe6dcc0); t.side = c (0xffd8cdac); t.border = c (0xff857853); t.faint = c (0xff6e6448);
                t.orangeInk = c (0xff9c2414); t.orangeLight = c (0xffff7a5a); t.good = c (0xff2f6a35); t.goodDot = c (0xff5ad17a);
                t.padEmpty = c (0xff6a4a43); t.groove = c (0xffc9bd98); t.knob = c (0xff2b221b); t.wave = c (0xffa3837a);
                t.dark = c (0xff221c13);
                break;
            default:  // EP-133 K.O. II: kolory makiety
                t = { c (0xffd6d5cf), c (0xffbdbcb5), c (0xfff6f5f1), c (0xff3a3936), c (0xffc9c8c2), c (0xfff2f2ee),
                      c (0xffff5a1f), c (0xff1f1f1d), c (0xff55544f), c (0xffffffff), c (0xffff5a1f),
                      c (0xff111111), c (0xff1d1d1c), c (0xfff4f4f0) };
                t.panel = c (0xffecebe6); t.side = c (0xffe3e2dc); t.border = c (0xff9a9993); t.faint = c (0xff77766f);
                t.orangeInk = c (0xffb8400f); t.orangeLight = c (0xffff7a45); t.good = c (0xff2f7a45); t.goodDot = c (0xff5ad17a);
                t.padEmpty = c (0xff55544f); t.groove = c (0xffcfcec8); t.knob = c (0xff2a2a28); t.wave = c (0xff8d8c86);
                t.dark = c (0xff1f1f1d);
                break;
        }
        return t;
    }

    const Theme& themeOf (const juce::Component& comp)
    {
        if (auto* lf = dynamic_cast<const MirrorLookAndFeel*> (&comp.getLookAndFeel()))
            return lf->theme;
        return buildTheme;
    }

    //==============================================================================================
    namespace
    {
        juce::Typeface::Ptr embeddedTypeface (int weight)
        {
           #if defined (PADMIRROR_HAS_PLEX)
            static juce::Typeface::Ptr regular = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoRegular_ttf, BinaryData::IBMPlexMonoRegular_ttfSize);
            static juce::Typeface::Ptr medium = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoMedium_ttf, BinaryData::IBMPlexMonoMedium_ttfSize);
            static juce::Typeface::Ptr semi = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoSemiBold_ttf, BinaryData::IBMPlexMonoSemiBold_ttfSize);
            return weight >= 600 ? semi : weight >= 500 ? medium : regular;
           #else
            juce::ignoreUnused (weight);
            return nullptr;
           #endif
        }

        const juce::String& familyName()
        {
            static const juce::String name = []
            {
                const auto names = juce::Font::findAllTypefaceNames();
                for (const char* n : { "IBM Plex Mono", "Cascadia Mono", "Menlo", "Consolas" })
                    if (names.contains (n))
                        return juce::String (n);
                return juce::Font::getDefaultMonospacedFontName();
            }();
            return name;
        }

        juce::String styleFor (int weight)
        {
            return weight >= 700 ? "Bold" : weight >= 600 ? "SemiBold" : weight >= 500 ? "Medium" : "Regular";
        }
    }

    juce::Font font (float px, int weight)
    {
        if (auto tf = embeddedTypeface (weight))
            return juce::Font (juce::FontOptions (tf).withPointHeight (px));
        return juce::Font (juce::FontOptions (familyName(), styleFor (weight), 10.0f).withPointHeight (px));
    }

    float textWidth (const juce::Font& f, const juce::String& text)
    {
        return juce::GlyphArrangement::getStringWidth (f, text);
    }

    juce::Font mono (float height, bool bold)
    {
        return font (height * 0.78f, bold ? 600 : 400);
    }

    namespace draw
    {
        void text (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, float px, int weight, juce::Colour c,
                   juce::Justification j)
        {
            g.setFont (font (px, weight));
            g.setColour (c);
            g.drawText (s, r, j, true);
        }

        float wrapped (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, float px, int weight, juce::Colour c,
                       float lineHeight, juce::Justification j)
        {
            const auto f = font (px, weight);
            juce::StringArray lines;
            for (auto& para : juce::StringArray::fromLines (s))
            {
                juce::String line;
                for (auto& word : juce::StringArray::fromTokens (para, " ", {}))
                {
                    const auto candidate = line.isEmpty() ? word : line + " " + word;
                    if (line.isNotEmpty() && textWidth (f, candidate) > r.getWidth())
                    {
                        lines.add (line);
                        line = word;
                    }
                    else
                        line = candidate;
                }
                lines.add (line);
            }
            g.setFont (f);
            g.setColour (c);
            const auto hj = j.getOnlyHorizontalFlags();
            float y = r.getY();
            if (j.testFlags (juce::Justification::verticallyCentred))
                y = r.getCentreY() - (float) lines.size() * lineHeight * 0.5f;
            for (auto& line : lines)
            {
                g.drawText (line, juce::Rectangle<float> (r.getX(), y, r.getWidth(), lineHeight),
                            juce::Justification (hj | juce::Justification::verticallyCentred), false);
                y += lineHeight;
            }
            return (float) lines.size() * lineHeight;
        }

        void card (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fill, float radius)
        {
            g.setColour (fill);
            g.fillRoundedRectangle (r, radius);
        }

        void dashedBox (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, float thickness, float radius, float dash)
        {
            juce::Path p;
            p.addRoundedRectangle (r.reduced (thickness * 0.5f), radius);
            juce::Path dashed;
            const float lengths[] = { dash, dash * 0.75f };
            juce::PathStrokeType (thickness).createDashedStroke (dashed, p, lengths, 2);
            g.setColour (c);
            g.fillPath (dashed);
        }
    }

    //==============================================================================================
    MirrorLookAndFeel::MirrorLookAndFeel (const Theme& t) : theme (t)
    {
        if (auto tf = embeddedTypeface (400))
            setDefaultSansSerifTypeface (tf);     // reszta tekstu (pola, menu systemowe JUCE) też w kroju okna
        setColour (juce::ResizableWindow::backgroundColourId, t.body);
        setColour (juce::Label::textColourId, t.ink);
        setColour (juce::Slider::textBoxTextColourId, t.ink);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxHighlightColourId, t.orange.withAlpha (0.35f));
        setColour (juce::ComboBox::backgroundColourId, t.bodyLight);
        setColour (juce::ComboBox::textColourId, t.ink);
        setColour (juce::ComboBox::outlineColourId, t.border);
        setColour (juce::ComboBox::arrowColourId, t.ink);
        setColour (juce::PopupMenu::backgroundColourId, t.panel);
        setColour (juce::PopupMenu::textColourId, t.ink);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, t.orange);
        setColour (juce::PopupMenu::highlightedTextColourId, t.white);
        setColour (juce::TextButton::buttonColourId, t.bodyLight);
        setColour (juce::TextButton::buttonOnColourId, t.orange);
        setColour (juce::TextButton::textColourOffId, t.ink);
        setColour (juce::TextButton::textColourOnId, t.white);
        setColour (juce::ToggleButton::textColourId, t.ink);
        setColour (juce::TextEditor::backgroundColourId, t.bodyLight);
        setColour (juce::TextEditor::textColourId, t.ink);
        setColour (juce::TextEditor::highlightColourId, t.orange.withAlpha (0.3f));
        setColour (juce::TextEditor::highlightedTextColourId, t.ink);
        setColour (juce::TextEditor::outlineColourId, t.border);
        setColour (juce::TextEditor::focusedOutlineColourId, t.orange);
        setColour (juce::CaretComponent::caretColourId, t.ink);
        setColour (juce::TooltipWindow::backgroundColourId, t.dark);
        setColour (juce::TooltipWindow::textColourId, t.panel);
        setColour (juce::ScrollBar::thumbColourId, t.border);
    }

    juce::Font MirrorLookAndFeel::getLabelFont (juce::Label& l)                  { return l.getFont(); }
    juce::Font MirrorLookAndFeel::getComboBoxFont (juce::ComboBox&)              { return font (12.0f); }
    juce::Font MirrorLookAndFeel::getPopupMenuFont()                             { return font (12.0f); }
    juce::Font MirrorLookAndFeel::getTextButtonFont (juce::TextButton& b, int)
    {
        const auto& p = b.getProperties();
        return font (p.contains ("fontPx") ? (float) p["fontPx"] : 12.0f, p.contains ("weight") ? (int) p["weight"] : 400);
    }

    //==============================================================================================
    void MirrorLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                                              float startAngle, float endAngle, juce::Slider& s)
    {
        // jak gałka SVG w makiecie (96 x 96): tor r40 / 5 px, łuk wartości, korpus r30, wskaźnik do r26 / 4 px
        const float size = (float) juce::jmin (width, height);
        const float k = size / 96.0f;
        const auto centre = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).getCentre();
        const float angle = startAngle + pos * (endAngle - startAngle);

        juce::Path track;
        track.addCentredArc (centre.x, centre.y, 40.0f * k, 40.0f * k, 0.0f, startAngle, endAngle, true);
        g.setColour (theme.groove);
        g.strokePath (track, juce::PathStrokeType (5.0f * k, juce::PathStrokeType::curved, juce::PathStrokeType::butt));

        const bool bipolar = s.getProperties().contains ("bipolar");
        const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
        if (std::abs (angle - from) > 0.001f)
        {
            juce::Path arc;
            arc.addCentredArc (centre.x, centre.y, 40.0f * k, 40.0f * k, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
            g.setColour (theme.orange);
            g.strokePath (arc, juce::PathStrokeType (5.0f * k, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
        }

        const float r = 30.0f * k;
        g.setColour (theme.knob);
        g.fillEllipse (centre.x - r, centre.y - r, r * 2.0f, r * 2.0f);

        const float len = 26.0f * k;
        g.setColour (theme.screenOn);
        g.drawLine (centre.x, centre.y, centre.x + len * std::sin (angle), centre.y - len * std::cos (angle), 4.0f * k);
        g.fillEllipse (centre.x - 2.0f * k, centre.y - 2.0f * k, 4.0f * k, 4.0f * k);
        const juce::Point<float> tip (centre.x + len * std::sin (angle), centre.y - len * std::cos (angle));
        g.fillEllipse (tip.x - 2.0f * k, tip.y - 2.0f * k, 4.0f * k, 4.0f * k);
    }

    void MirrorLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                              float, float, juce::Slider::SliderStyle style, juce::Slider& s)
    {
        if (style == juce::Slider::LinearBar && s.getProperties()["kind"].toString() == "text")
        {
            // stopka: sam tekst "mirror delay 0.0 ms", przeciąganie zmienia wartość
            draw::text (g, s.getProperties()["label"].toString() + s.getTextFromValue (s.getValue()), s.getLocalBounds().toFloat(), 12.0f, 400,
                        s.isMouseOverOrDragging() ? theme.ink : theme.inkSoft);
            return;
        }

        if (style == juce::Slider::LinearBar)
        {
            // wartość w polu (ustawienia): przeciąganie w poziomie, dwuklik = domyślna
            const auto r = s.getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (theme.bodyLight);
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (s.isMouseOverOrDragging() ? theme.inkSoft : theme.border);
            g.drawRoundedRectangle (r, 4.0f, 1.0f);
            return;
        }

        if (style != juce::Slider::LinearHorizontal)
        {
            LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, 0, 0, style, s);
            return;
        }

        // cienki tor 4 px i uchwyt 10 x 16 (makieta: gain / pan / pitch w inspektorze)
        const float cy = (float) y + (float) height * 0.5f;
        const float x0 = 0.0f, x1 = (float) s.getWidth();
        g.setColour (theme.groove);
        g.fillRoundedRectangle (x0, cy - 2.0f, x1 - x0, 4.0f, 2.0f);
        g.setColour (s.isMouseButtonDown() ? theme.orange : theme.ink);
        g.fillRoundedRectangle (sliderPos - 5.0f, cy - 8.0f, 10.0f, 16.0f, 3.0f);
    }

    int MirrorLookAndFeel::getSliderThumbRadius (juce::Slider& s)
    {
        return s.getSliderStyle() == juce::Slider::LinearHorizontal ? 5 : LookAndFeel_V4::getSliderThumbRadius (s);
    }

    juce::Label* MirrorLookAndFeel::createSliderTextBox (juce::Slider& s)
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (font (12.0f));
        l->setColour (juce::Label::textColourId, theme.ink);
        l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
        l->setColour (juce::TextEditor::backgroundColourId, theme.bodyLight);
        l->setColour (juce::TextEditor::textColourId, theme.ink);
        l->setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        l->setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
        if (s.getSliderStyle() == juce::Slider::LinearBar)
        {
            l->setJustificationType (juce::Justification::centredLeft);
            l->setBorderSize ({ 0, 11, 0, 4 });
        }
        else
        {
            l->setJustificationType (juce::Justification::centredRight);
            l->setBorderSize ({ 0, 0, 0, 0 });
        }
        return l;
    }

    //==============================================================================================
    void MirrorLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                                  bool isMouseOver, bool isDown)
    {
        const auto& p = b.getProperties();
        const juce::String kind = p["kind"].toString();
        const float radius = p.contains ("radius") ? (float) p["radius"] : (kind == "tab" ? 6.0f : 4.0f);
        const auto r = b.getLocalBounds().toFloat();
        const bool on = b.getToggleState();
        const float alpha = b.isEnabled() ? 1.0f : 0.5f;

        if (kind == "plain" || kind == "link")
            return;

        if (kind == "tab")
        {
            if (on)
                draw::card (g, r, theme.dark, radius);
            else if (isMouseOver)
                draw::card (g, r, theme.dark.withAlpha (0.06f), radius);
            return;
        }

        if (kind == "primary" || on)
        {
            auto fill = theme.orange;
            if (isDown) fill = fill.darker (0.15f);
            else if (isMouseOver) fill = fill.brighter (0.08f);
            draw::card (g, r, fill.withMultipliedAlpha (alpha), radius);
            return;
        }

        if (kind == "dashed")
        {
            if (isMouseOver)
                draw::card (g, r, theme.bodyLight.withAlpha (0.5f), radius);
            draw::dashedBox (g, r, theme.border.withMultipliedAlpha (alpha), 1.0f, radius, 3.0f);
            return;
        }

        const auto fill = kind == "header" ? theme.panel : theme.bodyLight;
        draw::card (g, r, (isDown ? fill.darker (0.06f) : fill).withMultipliedAlpha (alpha), radius);
        g.setColour ((isMouseOver && b.isEnabled() ? theme.inkSoft : theme.border).withMultipliedAlpha (alpha));
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
    }

    void MirrorLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool isMouseOver, bool)
    {
        const auto& p = b.getProperties();
        const juce::String kind = p["kind"].toString();
        const bool on = b.getToggleState();
        const float alpha = b.isEnabled() ? 1.0f : 0.5f;
        const auto r = b.getLocalBounds().toFloat();
        const auto f = getTextButtonFont (b, b.getHeight());

        juce::Colour c = theme.ink;
        if (kind == "tab")               c = on ? theme.panel : theme.ink;
        else if (kind == "primary" || on) c = theme.white;
        else if (kind == "dashed")        c = theme.faint;
        else if (kind == "link")          c = isMouseOver ? theme.orange : theme.orangeInk;
        else if (kind == "plain")         c = p.contains ("colour") ? juce::Colour::fromString (p["colour"].toString()) : theme.ink;
        if (p.contains ("textColour") && ! on)
            c = juce::Colour::fromString (p["textColour"].toString());
        c = c.withMultipliedAlpha (alpha);

        const juce::String hint = p["hint"].toString();
        if (kind == "tab")
        {
            // makieta: nazwa 13 px, pod nią podpowiedź 11 px (przezroczystość 0.7), wcięcie 12 px
            const float pad = 12.0f;
            const float nameH = 17.0f, hintH = 14.0f, gap = 2.0f;
            const float top = (r.getHeight() - (nameH + gap + hintH)) * 0.5f;
            draw::text (g, b.getButtonText(), { pad, top, r.getWidth() - pad * 2.0f, nameH }, 13.0f, 400, c);
            draw::text (g, hint, { pad, top + nameH + gap, r.getWidth() - pad * 2.0f, hintH }, 11.0f, 400, c.withMultipliedAlpha (0.7f));
            return;
        }

        if (hint.isNotEmpty())
        {
            // dwa wiersze na środku (przyciski projektów)
            const float mainPx = (float) p.getWithDefault ("fontPx", 16.0f);
            const float mainH = mainPx * 1.7f, hintH = 13.0f;
            const float top = (r.getHeight() - (mainH + hintH)) * 0.5f;
            if ((bool) p.getWithDefault ("faint", false) && ! on)
                c = theme.faint.withMultipliedAlpha (alpha);     // pusty projekt
            draw::text (g, b.getButtonText(), { 2.0f, top, r.getWidth() - 4.0f, mainH }, mainPx, 600, c, juce::Justification::centred);
            draw::text (g, hint, { 2.0f, top + mainH, r.getWidth() - 4.0f, hintH }, 10.0f, 400, c, juce::Justification::centred);
            return;
        }

        g.setFont (f);
        g.setColour (c);
        if (kind == "link")
        {
            g.drawText (b.getButtonText(), r, juce::Justification::centredLeft, true);
            return;
        }
        const auto just = p.contains ("left") ? juce::Justification::centredLeft : juce::Justification::centred;
        g.drawText (b.getButtonText(), r.reduced (p.contains ("left") ? 10.0f : 4.0f, 0.0f), just, true);
    }

    void MirrorLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool isMouseOver, bool)
    {
        const bool on = b.getToggleState();
        const float h = (float) b.getHeight();
        const float alpha = b.isEnabled() ? 1.0f : 0.5f;

        if (b.getProperties()["kind"].toString() == "square")
        {
            // stopka: kwadrat 10 px (pomarańczowy = włączone), tekst 12 px
            const juce::Rectangle<float> box (0.0f, (h - 10.0f) * 0.5f, 10.0f, 10.0f);
            if (on)
            {
                g.setColour (theme.orange.withMultipliedAlpha (alpha));
                g.fillRect (box);
            }
            else
            {
                g.setColour ((isMouseOver ? theme.ink : theme.inkSoft).withMultipliedAlpha (alpha));
                g.drawRect (box, 1.0f);
            }
            draw::text (g, b.getButtonText(), { 16.0f, 0.0f, (float) b.getWidth() - 16.0f, h }, 12.0f, 400,
                        theme.ink.withMultipliedAlpha (alpha));
            return;
        }

        // pole 16 px z ptaszkiem (jak checkbox przeglądarki z pomarańczowym akcentem)
        const juce::Rectangle<float> box (4.0f, (h - 16.0f) * 0.5f, 16.0f, 16.0f);
        if (on)
        {
            g.setColour (theme.orange.withMultipliedAlpha (alpha));
            g.fillRoundedRectangle (box, 3.0f);
            juce::Path tick;
            tick.startNewSubPath (box.getX() + 3.5f, box.getCentreY() + 0.5f);
            tick.lineTo (box.getX() + 6.8f, box.getBottom() - 4.0f);
            tick.lineTo (box.getRight() - 3.5f, box.getY() + 4.0f);
            g.setColour (theme.white);
            g.strokePath (tick, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        else
        {
            g.setColour (theme.bodyLight);
            g.fillRoundedRectangle (box, 3.0f);
            g.setColour ((isMouseOver ? theme.inkSoft : theme.border).withMultipliedAlpha (alpha));
            g.drawRoundedRectangle (box.reduced (0.5f), 3.0f, 1.0f);
        }
        draw::text (g, b.getButtonText(), { 28.0f, 0.0f, (float) b.getWidth() - 28.0f, h }, 12.0f, 400,
                    theme.ink.withMultipliedAlpha (alpha));
    }

    //==============================================================================================
    void MirrorLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool,
                                          int, int, int, int, juce::ComboBox& box)
    {
        const juce::Rectangle<float> r (0.0f, 0.0f, (float) width, (float) height);
        const float alpha = box.isEnabled() ? 1.0f : 0.55f;
        g.setColour (theme.bodyLight.withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour ((box.isMouseOver (true) || box.isPopupActive() ? theme.inkSoft : theme.border).withMultipliedAlpha (alpha));
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
    }

    void MirrorLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
    {
        label.setBounds (0, 0, box.getWidth() - 4, box.getHeight());
        label.setBorderSize ({ 0, 11, 0, 4 });
        label.setFont (getComboBoxFont (box));
        label.setJustificationType (juce::Justification::centredLeft);
        label.setColour (juce::Label::textColourId, theme.ink.withMultipliedAlpha (box.isEnabled() ? 1.0f : 0.55f));
    }

    void MirrorLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
    {
        g.fillAll (theme.panel);
        g.setColour (theme.border);
        g.drawRect (0, 0, width, height, 1);
    }

    void MirrorLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator,
                                               bool isActive, bool isHighlighted, bool isTicked, bool hasSubMenu,
                                               const juce::String& text, const juce::String&, const juce::Drawable*,
                                               const juce::Colour*)
    {
        if (isSeparator)
        {
            g.setColour (theme.bodyDark);
            g.fillRect (area.reduced (8, 0).withSizeKeepingCentre (area.getWidth() - 16, 1));
            return;
        }

        if (isHighlighted && isActive)
        {
            g.setColour (theme.orange);
            g.fillRect (area.reduced (2, 1));
        }

        const auto c = ! isActive ? theme.faint : (isHighlighted ? theme.white : theme.ink);
        auto r = area.toFloat().reduced (10.0f, 0.0f);
        if (isTicked)
        {
            g.setColour (c);
            g.fillRoundedRectangle (r.removeFromLeft (8.0f).withSizeKeepingCentre (6.0f, 6.0f), 1.0f);
            r.removeFromLeft (6.0f);
        }
        else
            r.removeFromLeft (14.0f);

        draw::text (g, text + (hasSubMenu ? "  >" : ""), r, 12.0f, 400, c);
    }

    void MirrorLookAndFeel::getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int, int& idealWidth, int& idealHeight)
    {
        idealHeight = isSeparator ? 9 : 26;
        idealWidth = (int) textWidth (font (12.0f), text) + 48;
    }

    void MirrorLookAndFeel::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor&)
    {
        g.setColour (theme.bodyLight);
        g.fillRoundedRectangle (0.0f, 0.0f, (float) w, (float) h, 4.0f);
    }

    void MirrorLookAndFeel::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& e)
    {
        g.setColour (e.hasKeyboardFocus (true) ? theme.inkSoft : theme.border);
        g.drawRoundedRectangle (0.5f, 0.5f, (float) w - 1.0f, (float) h - 1.0f, 4.0f, 1.0f);
    }

    void MirrorLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height, bool vertical,
                                           int thumbStart, int thumbSize, bool isMouseOver, bool)
    {
        if (thumbSize <= 0)
            return;
        const auto thumb = vertical ? juce::Rectangle<float> ((float) x + 2.0f, (float) thumbStart, (float) width - 4.0f, (float) thumbSize)
                                    : juce::Rectangle<float> ((float) thumbStart, (float) y + 2.0f, (float) thumbSize, (float) height - 4.0f);
        g.setColour (isMouseOver ? theme.inkSoft : theme.border);
        g.fillRoundedRectangle (thumb, 2.0f);
    }

    void MirrorLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height)
    {
        g.setColour (theme.dark);
        g.fillRoundedRectangle (0.0f, 0.0f, (float) width, (float) height, 4.0f);
        draw::wrapped (g, text, juce::Rectangle<float> ((float) width, (float) height).reduced (8.0f, 6.0f), 11.0f, 400, theme.panel, 15.0f);
    }

    juce::Rectangle<int> MirrorLookAndFeel::getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                                              juce::Rectangle<int> parentArea)
    {
        const auto f = font (11.0f);
        int lines = 0;
        float widest = 0.0f;
        for (auto& para : juce::StringArray::fromLines (tipText))
        {
            const float w = textWidth (f, para);
            widest = juce::jmax (widest, juce::jmin (w, 380.0f));
            lines += 1 + (int) (w / 380.0f);
        }
        const int w = (int) widest + 20, h = lines * 15 + 12;
        return juce::Rectangle<int> (screenPos.x + 12, screenPos.y + 16, w, h).constrainedWithin (parentArea);
    }
}
