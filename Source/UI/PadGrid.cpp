#include "PadGrid.h"
#include "MirrorLookAndFeel.h"
#include "Sampler/SampleLibrary.h"
#include "Sampler/SampleData.h"

namespace pm::ui
{
    void PadComponent::setPad (int newPad)
    {
        if (pad != newPad)
        {
            pad = newPad;
            flash = 0.0f;
            repaint();
        }
    }

    void PadComponent::setContent (Content c, const juce::String& sampleName, int outputBus)
    {
        if (c != content || sampleName != name || outputBus != bus)
        {
            content = c;
            name = sampleName;
            bus = outputBus;
            repaint();
        }
    }

    void PadComponent::setSelected (bool s)
    {
        if (s != selected)
        {
            selected = s;
            repaint();
        }
    }

    void PadComponent::trigger()
    {
        flash = 1.0f;
        repaint();
    }

    bool PadComponent::advanceFlash (float amount)
    {
        if (flash <= 0.0f)
            return false;

        flash = juce::jmax (0.0f, flash - amount);
        repaint();
        return true;
    }

    void PadComponent::updatePeaks (int columns)
    {
        const auto* data = library != nullptr && content == Content::loaded ? library->getSample (pad) : nullptr;
        if (data == peaksOf && (int) peaks.size() == columns)
            return;
        peaksOf = data;
        peaks.assign ((size_t) juce::jmax (0, columns), 0.0f);
        if (data == nullptr || data->original.getNumSamples() < 2 || columns <= 0)
            return;

        const auto& buf = data->original;
        const int n = buf.getNumSamples();
        float top = 0.0f;
        for (int c = 0; c < columns; ++c)
        {
            const int i0 = (int) ((int64_t) n * c / columns);
            const int i1 = juce::jmax (i0 + 1, (int) ((int64_t) n * (c + 1) / columns));
            float m = 0.0f;
            for (int ch = 0; ch < buf.getNumChannels(); ++ch)
                m = juce::jmax (m, buf.getMagnitude (ch, i0, i1 - i0));
            peaks[(size_t) c] = m;
            top = juce::jmax (top, m);
        }
        if (top > 0.0f)
            for (auto& p : peaks)
                p /= top;
    }

    void PadComponent::paint (juce::Graphics& g)
    {
        // makieta: pad z promieniem 8, margines 10 / 12; u góry nazwa sampla i nuta (11 px), w środku przebieg
        // (słupki 2 px co 4 px, 22 px), na dole etykieta (24 px / 600) i wyjście (11 px). Wybrany = obwódka 3 px.
        const auto& c = themeOf (*this);
        const auto outer = getLocalBounds().toFloat();
        const auto r = outer.reduced ((float) PadGrid::outline);
        const bool empty = content == Content::empty;

        if (selected || dragOver)
        {
            g.setColour (dragOver ? c.orangeLight : c.padEdge);
            g.fillRoundedRectangle (outer, 11.0f);
        }

        const float lit = juce::jlimit (0.0f, 1.0f, pressed ? 1.0f : flash);
        g.setColour ((empty ? c.padEmpty : c.pad).interpolatedWith (c.orange, lit));
        g.fillRoundedRectangle (r, 8.0f);

        const float x = r.getX() + 12.0f, w = r.getWidth() - 24.0f;
        const auto soft = lit > 0.35f ? c.white : c.padText;

        juce::String text;
        switch (content)
        {
            case Content::empty:   text = juce::String::fromUTF8 ("—"); break;
            case Content::loading: text = "..."; break;
            case Content::loaded:  text = name.upToLastOccurrenceOf (".", false, false).toLowerCase(); break;
            case Content::missing: text = "missing: " + name.toLowerCase(); break;
            case Content::error:   text = "error: " + name.toLowerCase(); break;
        }
        if (text.isEmpty())
            text = name.toLowerCase();

        const juce::String note (noteForPad (pad));
        const auto small = font (11.0f);
        const float noteW = textWidth (small, note);
        draw::text (g, text, { x, r.getY() + 10.0f, w - noteW - 8.0f, 14.0f }, 11.0f, 400,
                    content == Content::missing || content == Content::error ? c.orangeLight : soft);
        draw::text (g, note, { x, r.getY() + 10.0f, w, 14.0f }, 11.0f, 400, soft, juce::Justification::centredRight);

        // przebieg: słupki 2 px co 4 px
        const juce::Rectangle<float> wave (x, r.getY() + 46.0f, w, 22.0f);
        if (! empty)
        {
            const int columns = (int) ((wave.getWidth() + 2.0f) / 4.0f);
            updatePeaks (columns);
            g.setColour (lit > 0.35f ? c.white.withAlpha (0.8f) : c.wave);
            for (int i = 0; i < columns; ++i)
            {
                const float v = peaks.empty() ? 1.0f : peaks[(size_t) i];
                const float h = juce::jmax (2.0f, std::round (v * wave.getHeight()));
                g.fillRect (wave.getX() + (float) i * 4.0f, wave.getCentreY() - h * 0.5f, 2.0f, h);
            }
        }

        draw::text (g, padLabel (indexInGroup (pad)), { x, r.getY() + 90.0f, w, 38.0f }, 24.0f, 600,
                    lit > 0.35f ? c.white : c.padInk, juce::Justification::bottomLeft);
        if (! empty)
            draw::text (g, bus == 0 ? juce::String ("main") : "out " + juce::String (bus), { x, r.getY() + 114.0f, w, 14.0f },
                        11.0f, 400, soft, juce::Justification::centredRight);
    }

    void PadComponent::mouseDown (const juce::MouseEvent& e)
    {
        if (e.mods.isPopupMenu())
        {
            if (onSelect) onSelect (pad);
            if (onMenu) onMenu (pad);
            return;
        }

        pressed = true;
        repaint();
        if (onSelect) onSelect (pad);
        if (onPress) onPress (pad, true);
    }

    void PadComponent::mouseUp (const juce::MouseEvent& e)
    {
        if (! pressed || e.mods.isPopupMenu())
            return;

        pressed = false;
        flash = 0.6f;
        repaint();
        if (onPress) onPress (pad, false);
    }

    void PadComponent::mouseDoubleClick (const juce::MouseEvent& e)
    {
        if (! e.mods.isPopupMenu() && onDoubleClick)
            onDoubleClick (pad);
    }

    bool PadComponent::isInterestedInFileDrag (const juce::StringArray& files)
    {
        for (auto& f : files)
            if (SampleLibrary::isSupportedFile (f) || juce::File (f).isDirectory())
                return true;
        return false;
    }

    void PadComponent::fileDragEnter (const juce::StringArray&, int, int)
    {
        dragOver = true;
        repaint();
    }

    void PadComponent::fileDragExit (const juce::StringArray&)
    {
        dragOver = false;
        repaint();
    }

    void PadComponent::filesDropped (const juce::StringArray& files, int, int)
    {
        dragOver = false;
        repaint();

        // folder albo kilka plików: rozkład na całą grupę (kit)
        int audio = 0;
        bool folder = false;
        for (auto& f : files)
        {
            folder = folder || juce::File (f).isDirectory();
            audio += SampleLibrary::isSupportedFile (f) ? 1 : 0;
        }
        if ((folder || audio > 1) && onFilesDropped)
        {
            onFilesDropped (pad, files);
            return;
        }

        for (auto& f : files)
        {
            if (SampleLibrary::isSupportedFile (f))
            {
                if (onFileDropped) onFileDropped (pad, juce::File (f));
                break;
            }
        }
    }

    //==============================================================================================
    PadGrid::PadGrid()
    {
        for (auto& p : pads)
            addAndMakeVisible (p);

        setGroup (0);
    }

    void PadGrid::setGroup (int newGroup)
    {
        group = juce::jlimit (0, numGroups - 1, newGroup);

        for (int i = 0; i < padsPerGroup; ++i)
            pads[(size_t) i].setPad (padFromGroupIndex (group, i));
    }

    PadComponent* PadGrid::findPad (int pad)
    {
        if (groupOfPad (pad) != group)
            return nullptr;
        return &pads[(size_t) indexInGroup (pad)];
    }

    void PadGrid::resized()
    {
        // makieta: 3 x 4, odstęp 10 px, pady wypełniają pole (nie muszą być kwadratowe)
        const auto area = getLocalBounds().toFloat().reduced ((float) outline);
        const float gap = 10.0f;
        const float w = (area.getWidth() - gap * (gridColumns - 1)) / gridColumns;
        const float h = (area.getHeight() - gap * (gridRows - 1)) / gridRows;

        for (int i = 0; i < padsPerGroup; ++i)
        {
            const int row = gridRowOfIndex (i), col = gridColumnOfIndex (i);
            const juce::Rectangle<float> cell (area.getX() + (float) col * (w + gap), area.getY() + (float) row * (h + gap), w, h);
            pads[(size_t) i].setBounds (cell.expanded ((float) outline).getSmallestIntegerContainer());
        }
    }
}
