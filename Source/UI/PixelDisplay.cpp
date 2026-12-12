#include "PixelDisplay.h"
#include "MirrorLookAndFeel.h"

namespace pm::ui
{
    juce::String PixelDisplay::toDisplayText (const juce::String& s)
    {
        static const juce::String from = juce::String::fromUTF8 ("ąćęłńóśźżĄĆĘŁŃÓŚŹŻ");
        static const juce::String to = "acelnoszzACELNOSZZ";

        juce::String out;
        for (auto c : s)
        {
            const int idx = from.indexOfChar (c);
            if (idx >= 0)
                c = to[idx];
            out << juce::String::charToString (c).toUpperCase();
        }
        return out;
    }

    void PixelDisplay::setLines (const juce::StringArray& newLines)
    {
        if (newLines != lines)
        {
            lines = newLines;
            repaint();
        }
    }

    void PixelDisplay::paint (juce::Graphics& g)
    {
        // makieta: czarne pole (promień 8, margines 12), 4 wiersze x 20 pól 10 x 20 co 12 px, wiersze co 23 px;
        // znak 15 px / 600 w jasnym kolorze, puste pole lekko jaśniejsze od tła. '~' na początku = wiersz w negatywie.
        const auto& c = themeOf (*this);
        const auto bounds = getLocalBounds().toFloat();
        g.setColour (c.screen);
        g.fillRoundedRectangle (bounds, 8.0f);

        const float cellW = 10.0f, cellH = 20.0f, stepX = 12.0f, stepY = 23.0f;
        const float x0 = 12.0f, y0 = 12.0f;
        const auto f = font (15.0f, 600);
        g.setFont (f);

        for (int row = 0; row < rows; ++row)
        {
            juce::String text = row < lines.size() ? lines[row] : juce::String();
            const bool inverted = text.startsWithChar ('~');
            if (inverted)
                text = text.substring (1);
            text = toDisplayText (text).paddedRight (' ', columns).substring (0, columns);

            for (int col = 0; col < columns; ++col)
            {
                const juce::Rectangle<float> cell (x0 + (float) col * stepX, y0 + (float) row * stepY, cellW, cellH);
                const auto ch = text[col];
                const bool blank = ch == ' ';
                g.setColour (inverted ? c.orange : (blank ? c.screenOff : c.screen));
                g.fillRect (cell);
                if (! blank)
                {
                    g.setColour (inverted ? c.white : c.screenOn);
                    g.drawText (juce::String::charToString (ch), cell.expanded (2.0f, 0.0f), juce::Justification::centred, false);
                }
            }
        }
    }
}
