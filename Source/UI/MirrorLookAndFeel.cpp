#include "MirrorLookAndFeel.h"

namespace pm::ui
{
    Theme Theme::forModel (int model)
    {
        auto c = [] (juce::uint32 argb) { return juce::Colour (argb); };
        switch (model)
        {
            case 1:   // EP-40 riddim: kremowa obudowa, jasne klawisze, zielony wyświetlacz, pomarańcz
                return { c (0xffe6e0cf), c (0xffcfc8b3), c (0xfff3efe4), c (0xfff8f5ed), c (0xff6b6656), c (0xff1e1c17),
                         c (0xff1e1c17), c (0xff1e1c17), c (0xff6a6455), c (0xfffbfaf5), c (0xffe2532a),
                         c (0xff1d5a42), c (0xff27694f), c (0xffe9f3dc) };
            case 2:   // EP-1320 medieval: oliwkowo-piaskowa obudowa, ciemne bordowe pady, czerwień
                return { c (0xffb8ac80), c (0xffa0946a), c (0xffcdc29a), c (0xff4a2b26), c (0xffc4a597), c (0xffeadccb),
                         c (0xfff3e9d2), c (0xff221c13), c (0xff4c4331), c (0xfff6efdc), c (0xffc4321f),
                         c (0xff17140f), c (0xff29231a), c (0xffff4a2a) };
            default:  // EP-133 K.O. II: jasnoszara obudowa, ciemnoszare pady, pomarańcz
                return { c (0xffd8d8d4), c (0xffc6c6c1), c (0xffe8e8e5), c (0xff3a3a3a), c (0xffa8a8a4), c (0xffe8e8e5),
                         c (0xfffafaf8), c (0xff141414), c (0xff5c5c5a), c (0xfffafaf8), c (0xffff5a14),
                         c (0xff161616), c (0xff262626), c (0xfff2f2ee) };
        }
    }

    const Theme& themeOf (const juce::Component& comp)
    {
        if (auto* lf = dynamic_cast<const MirrorLookAndFeel*> (&comp.getLookAndFeel()))
            return lf->theme;
        return buildTheme;
    }

    juce::Font mono (float height, bool bold)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), height,
                                              bold ? juce::Font::bold : juce::Font::plain));
    }

    MirrorLookAndFeel::MirrorLookAndFeel (const Theme& t) : theme (t)
    {
        const auto& [body, bodyDark, bodyLight, pad, padText, padInk, padEdge, ink, inkSoft, white, orange, screen, screenOff, screenOn] = theme;

        setColour (juce::ResizableWindow::backgroundColourId, body);
        setColour (juce::Label::textColourId, ink);
        setColour (juce::Slider::textBoxTextColourId, ink);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxHighlightColourId, orange.withAlpha (0.4f));
        setColour (juce::ComboBox::backgroundColourId, bodyLight);
        setColour (juce::ComboBox::textColourId, ink);
        setColour (juce::ComboBox::outlineColourId, ink);
        setColour (juce::ComboBox::arrowColourId, ink);
        setColour (juce::PopupMenu::backgroundColourId, bodyLight);
        setColour (juce::PopupMenu::textColourId, ink);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, orange);
        setColour (juce::PopupMenu::highlightedTextColourId, white);
        setColour (juce::TextButton::buttonColourId, bodyLight);
        setColour (juce::TextButton::buttonOnColourId, orange);
        setColour (juce::TextButton::textColourOffId, ink);
        setColour (juce::TextButton::textColourOnId, white);
        setColour (juce::ToggleButton::textColourId, ink);
        setColour (juce::TextEditor::backgroundColourId, bodyLight);
        setColour (juce::TextEditor::textColourId, ink);
        setColour (juce::TextEditor::highlightColourId, orange.withAlpha (0.4f));
        setColour (juce::TextEditor::outlineColourId, ink);
        setColour (juce::TextEditor::focusedOutlineColourId, orange);
        setColour (juce::CaretComponent::caretColourId, orange);
        setColour (juce::TooltipWindow::backgroundColourId, ink);
        setColour (juce::TooltipWindow::textColourId, white);
    }

    juce::Font MirrorLookAndFeel::getLabelFont (juce::Label& l)                  { return mono (l.getFont().getHeight()); }
    juce::Font MirrorLookAndFeel::getComboBoxFont (juce::ComboBox& c)            { return mono (juce::jmin (13.0f, c.getHeight() * 0.62f)); }
    juce::Font MirrorLookAndFeel::getPopupMenuFont()                             { return mono (13.0f); }
    juce::Font MirrorLookAndFeel::getTextButtonFont (juce::TextButton&, int h)   { return mono (juce::jmin (13.0f, h * 0.55f)); }

    void MirrorLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                                              float startAngle, float endAngle, juce::Slider& s)
    {
        const auto& [body, bodyDark, bodyLight, pad, padText, padInk, padEdge, ink, inkSoft, white, orange, screen, screenOff, screenOn] = theme;

        const bool big = s.getProperties().contains ("fx");
        auto area = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (2.0f);
        const float size = juce::jmin (area.getWidth(), area.getHeight());
        auto circle = area.withSizeKeepingCentre (size, size);
        const auto centre = circle.getCentre();
        const float angle = startAngle + pos * (endAngle - startAngle);

        // skala: kreski jak nadruk na obudowie
        const float rOuter = size * 0.5f;
        const int marks = big ? 11 : 7;
        for (int i = 0; i < marks; ++i)
        {
            const float a = startAngle + (endAngle - startAngle) * (float) i / (float) (marks - 1);
            const float r1 = rOuter * 0.86f, r2 = rOuter * (i == 0 || i == marks - 1 ? 1.0f : 0.94f);
            g.setColour (inkSoft);
            g.drawLine (centre.x + r1 * std::sin (a), centre.y - r1 * std::cos (a),
                        centre.x + r2 * std::sin (a), centre.y - r2 * std::cos (a), big ? 1.4f : 1.0f);
        }

        // łuk wartości
        const float arcR = rOuter * 0.78f;
        juce::Path arc;
        const bool bipolar = s.getProperties().contains ("bipolar");
        const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
        arc.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
        g.setColour (orange);
        g.strokePath (arc, juce::PathStrokeType (big ? 4.0f : 2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));

        // korpus gałki: płaskie koło z ciemnym obrzeżem
        const float bodyR = rOuter * (big ? 0.66f : 0.62f);
        g.setColour (big ? pad : bodyLight);
        g.fillEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);
        g.setColour (ink);
        g.drawEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, big ? 1.6f : 1.2f);

        // wskaźnik
        const float in = bodyR * 0.25f, out = bodyR * 0.9f;
        g.setColour (big ? padInk : ink);
        g.drawLine (centre.x + in * std::sin (angle), centre.y - in * std::cos (angle),
                    centre.x + out * std::sin (angle), centre.y - out * std::cos (angle), big ? 3.0f : 2.0f);
    }

    void MirrorLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                              float, float, juce::Slider::SliderStyle style, juce::Slider& s)
    {
        const auto& [body, bodyDark, bodyLight, pad, padText, padInk, padEdge, ink, inkSoft, white, orange, screen, screenOff, screenOn] = theme;

        if (style != juce::Slider::LinearHorizontal)
        {
            LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, 0, 0, style, s);
            return;
        }

        const float cy = (float) y + (float) height * 0.5f;
        const float x0 = (float) x, x1 = (float) (x + width);

        g.setColour (inkSoft);
        g.fillRect (x0, cy - 0.75f, x1 - x0, 1.5f);

        const bool bipolar = s.getProperties().contains ("bipolar");
        const float from = bipolar ? (x0 + x1) * 0.5f : x0;
        g.setColour (orange);
        g.fillRect (juce::jmin (from, sliderPos), cy - 2.0f, std::abs (sliderPos - from), 4.0f);

        if (bipolar)
        {
            g.setColour (ink);
            g.fillRect ((x0 + x1) * 0.5f - 0.5f, cy - 5.0f, 1.0f, 10.0f);
        }

        g.setColour (ink);
        g.fillRect (sliderPos - 3.0f, cy - 7.0f, 6.0f, 14.0f);
    }

    void MirrorLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                                  bool isMouseOver, bool isDown)
    {
        const auto& [body, bodyDark, bodyLight, pad, padText, padInk, padEdge, ink, inkSoft, white, orange, screen, screenOff, screenOn] = theme;
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();

        g.setColour (! b.isEnabled() ? body : on ? orange : (isDown ? bodyDark : bodyLight));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (! b.isEnabled() ? bodyDark : (on ? orange : (isMouseOver ? orange : ink)));
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
    }

    void MirrorLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
    {
        const auto& [body, bodyDark, bodyLight, pad, padText, padInk, padEdge, ink, inkSoft, white, orange, screen, screenOff, screenOn] = theme;
        g.setFont (getTextButtonFont (b, b.getHeight()));
        g.setColour (! b.isEnabled() ? inkSoft : (b.getToggleState() ? white : ink));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (3, 1), juce::Justification::centred, 1);
    }

    void MirrorLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool isMouseOver, bool)
    {
        const auto& [body, bodyDark, bodyLight, pad, padText, padInk, padEdge, ink, inkSoft, white, orange, screen, screenOff, screenOn] = theme;
        const float h = (float) b.getHeight();
        const float box = juce::jmin (12.0f, h - 4.0f);
        juce::Rectangle<float> r (2.0f, (h - box) * 0.5f, box, box);

        g.setColour (b.getToggleState() ? orange : bodyLight);
        g.fillRect (r);
        g.setColour (b.getToggleState() ? orange : (isMouseOver ? orange : ink));
        g.drawRect (r, 1.0f);

        g.setColour (b.isEnabled() ? ink : inkSoft);
        g.setFont (mono (juce::jmin (12.5f, h * 0.6f)));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft ((int) box + 7), juce::Justification::centredLeft, 1);
    }

    void MirrorLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool,
                                          int, int, int, int, juce::ComboBox& box)
    {
        const auto& [body, bodyDark, bodyLight, pad, padText, padInk, padEdge, ink, inkSoft, white, orange, screen, screenOff, screenOn] = theme;
        juce::Rectangle<float> r (0.5f, 0.5f, (float) width - 1.0f, (float) height - 1.0f);
        g.setColour (bodyLight);
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (box.hasKeyboardFocus (true) || box.isMouseOver (true) ? orange : ink);
        g.drawRoundedRectangle (r, 3.0f, 1.0f);

        // strzałka: mały trójkąt
        const float ax = (float) width - 12.0f, ay = (float) height * 0.5f;
        juce::Path p;
        p.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
        g.setColour (ink);
        g.fillPath (p);
    }

    void MirrorLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
    {
        label.setBounds (4, 1, box.getWidth() - 22, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }

    void MirrorLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
    {
        g.fillAll (theme.bodyLight);
        g.setColour (theme.ink);
        g.drawRect (0, 0, width, height, 1);
    }

    void MirrorLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator,
                                               bool isActive, bool isHighlighted, bool isTicked, bool hasSubMenu,
                                               const juce::String& text, const juce::String&, const juce::Drawable*,
                                               const juce::Colour*)
    {
        const auto& [body, bodyDark, bodyLight, pad, padText, padInk, padEdge, ink, inkSoft, white, orange, screen, screenOff, screenOn] = theme;

        if (isSeparator)
        {
            g.setColour (bodyDark);
            g.fillRect (area.reduced (6, 0).withSizeKeepingCentre (area.getWidth() - 12, 1));
            return;
        }

        if (isHighlighted && isActive)
        {
            g.setColour (orange);
            g.fillRect (area);
        }

        g.setColour (! isActive ? inkSoft : (isHighlighted ? white : ink));
        g.setFont (getPopupMenuFont());
        auto r = area.reduced (8, 0);

        if (isTicked)
        {
            g.fillRect (r.removeFromLeft (8).withSizeKeepingCentre (6, 6));
            r.removeFromLeft (4);
        }
        else
        {
            r.removeFromLeft (12);
        }

        g.drawFittedText (text + (hasSubMenu ? "  >" : ""), r, juce::Justification::centredLeft, 1);
    }

    void MirrorLookAndFeel::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor&)
    {
        g.setColour (theme.bodyLight);
        g.fillRect (0, 0, w, h);
    }

    void MirrorLookAndFeel::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& e)
    {
        g.setColour (e.hasKeyboardFocus (true) ? theme.orange : theme.ink);
        g.drawRect (0, 0, w, h, 1);
    }

    void MirrorLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height)
    {
        g.fillAll (theme.ink);
        g.setColour (theme.white);
        g.setFont (mono (12.0f));
        g.drawFittedText (text, juce::Rectangle<int> (width, height).reduced (6, 4), juce::Justification::centredLeft, 8);
    }

    juce::Rectangle<int> MirrorLookAndFeel::getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                                              juce::Rectangle<int> parentArea)
    {
        const int w = juce::jmin (360, 14 + tipText.length() * 7);
        const int lines = 1 + (tipText.length() * 7) / 340;
        const int h = 10 + lines * 15;
        return juce::Rectangle<int> (screenPos.x + 12, screenPos.y + 16, w, h).constrainedWithin (parentArea);
    }
}
