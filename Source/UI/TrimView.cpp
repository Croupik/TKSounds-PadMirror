#include "TrimView.h"
#include "MirrorLookAndFeel.h"

namespace pm::ui
{
    namespace
    {
        constexpr float minLength = 0.002f;   // shortest trim, as a fraction of the sample
    }

    TrimView::TrimView (SampleLibrary& lib) : library (lib)
    {
        setTooltip (juce::String::fromUTF8 ("trim: drag the start / end markers (double-click = whole sample).\n"
                                            "with auto send on, a pad that is on the device gets the same trim there."));
    }

    void TrimView::setPad (int p)
    {
        if (p == pad)
            return;
        pad = p;
        shownSample = nullptr;
        refresh();
    }

    void TrimView::refresh()
    {
        if (! isValidPad (pad))
            return;

        const void* current = library.getSample (pad);
        bool dirty = false;
        if (current != shownSample)
        {
            shownSample = current;
            rebuildPeaks();
            dirty = true;
        }

        const auto& s = library.settings (pad);
        const float a = s.trimStart.load(), b = s.trimEnd.load();
        if (a != shownStart || b != shownEnd)
        {
            shownStart = a;
            shownEnd = b;
            dirty = true;
        }

        if (dirty)
            repaint();
    }

    void TrimView::rebuildPeaks()
    {
        peaks.clear();
        lengthSeconds = 0.0;

        // message thread: the sample stays alive at least until the next message-thread cleanup
        auto* data = library.getSample (pad);
        if (data == nullptr || data->original.getNumSamples() < 2)
            return;

        const auto& buf = data->original;
        lengthSeconds = data->getLengthSeconds();
        const int columns = juce::jmax (1, (int) waveArea().getWidth());
        const int n = buf.getNumSamples();
        peaks.resize ((size_t) columns);

        for (int c = 0; c < columns; ++c)
        {
            const int i0 = (int) ((int64_t) n * c / columns);
            const int i1 = juce::jmax (i0 + 1, (int) ((int64_t) n * (c + 1) / columns));
            float lo = 0.0f, hi = 0.0f;
            for (int ch = 0; ch < buf.getNumChannels(); ++ch)
            {
                auto range = juce::FloatVectorOperations::findMinAndMax (buf.getReadPointer (ch, i0), i1 - i0);
                lo = juce::jmin (lo, range.getStart());
                hi = juce::jmax (hi, range.getEnd());
            }
            peaks[(size_t) c] = { lo, hi };
        }
    }

    void TrimView::resized()
    {
        shownSample = nullptr;    // overview depends on the width
        refresh();
    }

    juce::Rectangle<float> TrimView::waveArea() const
    {
        return getLocalBounds().toFloat().reduced (8.0f, 20.0f);
    }

    float TrimView::fractionToX (float f) const
    {
        const auto a = waveArea();
        return a.getX() + f * a.getWidth();
    }

    float TrimView::xToFraction (float x) const
    {
        const auto a = waveArea();
        return juce::jlimit (0.0f, 1.0f, (x - a.getX()) / juce::jmax (1.0f, a.getWidth()));
    }

    void TrimView::paint (juce::Graphics& g)
    {
        // makieta: ciemne pole (promień 6), przebieg pomarańczowymi słupkami 2 px co 5 px (8 px od boków, 20 od góry / dołu)
        const auto& colours = themeOf (*this);
        const auto bounds = getLocalBounds().toFloat();
        g.setColour (colours.dark);
        g.fillRoundedRectangle (bounds, 6.0f);

        const auto a = waveArea();
        if (peaks.empty())
        {
            draw::text (g, "no sample", bounds, 11.0f, 400, colours.screenOn.withAlpha (0.5f), juce::Justification::centred);
            return;
        }

        const float x0 = fractionToX (shownStart), x1 = fractionToX (shownEnd);
        float top = 0.0f;
        for (auto& p : peaks)
            top = juce::jmax (top, std::abs (p.first), std::abs (p.second));
        const float scale = top > 0.0f ? 1.0f / top : 1.0f;

        const int bars = (int) ((a.getWidth() + 3.0f) / 5.0f);
        for (int i = 0; i < bars; ++i)
        {
            const float x = a.getX() + (float) i * 5.0f;
            const int c0 = juce::jlimit (0, (int) peaks.size() - 1, (int) ((float) i / (float) bars * (float) peaks.size()));
            const int c1 = juce::jlimit (c0 + 1, (int) peaks.size(), (int) ((float) (i + 1) / (float) bars * (float) peaks.size()));
            float m = 0.0f;
            for (int c = c0; c < c1; ++c)
                m = juce::jmax (m, std::abs (peaks[(size_t) c].first), std::abs (peaks[(size_t) c].second));
            const float h = juce::jmax (2.0f, m * scale * a.getHeight());
            const bool inside = x + 1.0f >= x0 && x + 1.0f <= x1;
            g.setColour (inside ? colours.orangeLight.withAlpha (0.85f) : colours.screenOn.withAlpha (0.18f));
            g.fillRect (x, a.getCentreY() - h * 0.5f, 2.0f, h);
        }

        // znaczniki początku / końca (tylko gdy przycięte albo pod myszą)
        if (shownStart > 0.0f || shownEnd < 1.0f || isMouseOver())
        {
            g.setColour (colours.white);
            for (float mx : { x0, x1 })
                g.fillRect (juce::Rectangle<float> (mx - 1.0f, bounds.getY() + 8.0f, 2.0f, bounds.getHeight() - 16.0f));
        }

        if (shownStart > 0.0f || shownEnd < 1.0f)
            draw::text (g, juce::String ((shownEnd - shownStart) * lengthSeconds, 2) + " s", bounds.reduced (8.0f, 3.0f), 10.0f, 400,
                        colours.screenOn.withAlpha (0.7f), juce::Justification::bottomRight);
    }

    void TrimView::mouseEnter (const juce::MouseEvent&) { repaint(); }
    void TrimView::mouseExit (const juce::MouseEvent&)  { repaint(); }

    void TrimView::mouseMove (const juce::MouseEvent& e)
    {
        if (peaks.empty())
            return setMouseCursor (juce::MouseCursor::NormalCursor);
        const float x = e.position.x;
        const bool near = std::abs (x - fractionToX (shownStart)) < 8.0f || std::abs (x - fractionToX (shownEnd)) < 8.0f;
        setMouseCursor (near ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    }

    void TrimView::mouseDown (const juce::MouseEvent& e)
    {
        if (peaks.empty() || e.mods.isPopupMenu())
            return;
        // the nearer marker follows the mouse; a click left of the middle of the trimmed part moves the start
        const float x = e.position.x;
        dragging = std::abs (x - fractionToX (shownStart)) <= std::abs (x - fractionToX (shownEnd)) ? 1 : 2;
        edited = false;
        mouseDrag (e);
    }

    void TrimView::mouseDrag (const juce::MouseEvent& e)
    {
        if (dragging == 0 || ! isValidPad (pad))
            return;

        auto& s = library.settings (pad);
        const float f = xToFraction (e.position.x);
        if (dragging == 1)
            s.trimStart = juce::jlimit (0.0f, s.trimEnd.load() - minLength, f);
        else
            s.trimEnd = juce::jlimit (s.trimStart.load() + minLength, 1.0f, f);
        edited = true;
        refresh();
    }

    void TrimView::mouseUp (const juce::MouseEvent&)
    {
        const bool changed = dragging != 0 && edited;
        dragging = 0;
        if (changed)
        {
            library.sendChangeMessage();
            if (onTrimEdited != nullptr)
                onTrimEdited (pad);
        }
    }

    void TrimView::mouseDoubleClick (const juce::MouseEvent&)
    {
        if (peaks.empty() || ! isValidPad (pad))
            return;
        auto& s = library.settings (pad);
        s.trimStart = 0.0f;
        s.trimEnd = 1.0f;
        refresh();
        library.sendChangeMessage();
        if (onTrimEdited != nullptr)
            onTrimEdited (pad);
    }
}
