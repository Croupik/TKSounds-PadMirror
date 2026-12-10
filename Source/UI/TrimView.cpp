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
        return getLocalBounds().toFloat().reduced (1.0f);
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
        const auto& colours = themeOf (*this);
        const auto bounds = getLocalBounds().toFloat();
        g.setColour (colours.screen);
        g.fillRoundedRectangle (bounds, 3.0f);

        const auto a = waveArea();
        if (peaks.empty())
        {
            g.setColour (colours.screenOn.withAlpha (0.55f));
            g.setFont (mono (11.0f));
            g.drawText ("no sample", a, juce::Justification::centred);
            return;
        }

        const float mid = a.getCentreY(), half = a.getHeight() * 0.45f;
        const float x0 = fractionToX (shownStart), x1 = fractionToX (shownEnd);

        for (size_t c = 0; c < peaks.size(); ++c)
        {
            const float x = a.getX() + (float) c + 0.5f;
            const bool inside = x >= x0 && x <= x1;
            g.setColour (inside ? colours.screenOn : colours.screenOff.brighter (0.25f));
            g.drawVerticalLine ((int) x, mid - peaks[c].second * half, mid - peaks[c].first * half + 1.0f);
        }

        // markers
        g.setColour (colours.orange);
        g.fillRect (juce::Rectangle<float> (x0 - 1.0f, a.getY(), 2.0f, a.getHeight()));
        g.fillRect (juce::Rectangle<float> (x1 - 1.0f, a.getY(), 2.0f, a.getHeight()));
        juce::Path markerFlags;
        markerFlags.addTriangle (x0, a.getY(), x0 + 7.0f, a.getY(), x0, a.getY() + 7.0f);
        markerFlags.addTriangle (x1, a.getY(), x1 - 7.0f, a.getY(), x1, a.getY() + 7.0f);
        g.fillPath (markerFlags);

        // trimmed length
        if (shownStart > 0.0f || shownEnd < 1.0f)
        {
            g.setColour (colours.screenOn.withAlpha (0.7f));
            g.setFont (mono (10.0f));
            g.drawText (juce::String ((shownEnd - shownStart) * lengthSeconds, 2) + " s",
                        a.reduced (4.0f, 2.0f), juce::Justification::bottomRight);
        }
    }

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
