#include "PadGrid.h"
#include "MirrorLookAndFeel.h"
#include "Sampler/SampleLibrary.h"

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

    void PadComponent::setContent (Content c, const juce::String& sampleName, int outputBus, int deviceSlot, bool keysPad)
    {
        if (c != content || sampleName != name || outputBus != bus || deviceSlot != slot || keysPad != keys)
        {
            content = c;
            name = sampleName;
            bus = outputBus;
            slot = deviceSlot;
            keys = keysPad;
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

    void PadComponent::paint (juce::Graphics& g)
    {
        using namespace colours;
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        const float corner = r.getWidth() * 0.06f;

        // korpus: ciemnoszary, przy nucie przechodzi w pomarańcz (bez gradientu - jeden płaski kolor)
        g.setColour (colours::pad.interpolatedWith (orange, juce::jlimit (0.0f, 1.0f, pressed ? 1.0f : flash)));
        g.fillRoundedRectangle (r, corner);

        if (selected)
        {
            g.setColour (white);
            g.drawRoundedRectangle (r.reduced (1.5f), corner, 2.0f);
        }

        if (dragOver)
        {
            g.setColour (orange);
            g.drawRoundedRectangle (r.reduced (2.5f), corner, 3.5f);
        }

        const bool lit = flash > 0.35f || pressed;
        const float unit = r.getWidth() / 100.0f;
        auto inner = r.reduced (unit * 8.0f);

        // etykieta pada: duża, jak nadruk na klawiszu
        g.setColour (lit ? white : padText);
        g.setFont (mono (unit * (indexInGroup (pad) == 2 ? 13.0f : 20.0f), true));
        g.drawText (padLabel (indexInGroup (pad)), inner.removeFromBottom (unit * 22.0f), juce::Justification::bottomLeft, false);

        // numer nuty
        g.setFont (mono (unit * 10.0f));
        g.drawText (juce::String (noteForPad (pad)), inner.withTrimmedTop (inner.getHeight() - unit * 12.0f),
                    juce::Justification::bottomRight, false);

        // nazwa sampla / stan
        auto top = inner.removeFromTop (unit * 30.0f);
        juce::String text;
        switch (content)
        {
            case Content::empty:   text = juce::String::fromUTF8 ("—"); break;
            case Content::loading: text = "..."; break;
            case Content::loaded:  text = name.toLowerCase(); break;
            case Content::missing: text = "brak: " + name.toLowerCase(); break;
            case Content::error:   text = juce::String::fromUTF8 ("błąd: ") + name.toLowerCase(); break;
        }

        g.setColour (content == Content::missing || content == Content::error ? (lit ? white : orange)
                                                                               : (lit ? white : bodyLight));
        g.setFont (mono (unit * 10.5f));
        g.drawFittedText (text, top.toNearestInt(), juce::Justification::topLeft, 2, 0.8f);

        // wyjście / slot urządzenia / keys - drobny nadruk
        juce::String tags = bus == 0 ? "main" : "out " + juce::String (bus);
        if (slot > 0)
            tags << "  #" << juce::String (slot).paddedLeft ('0', 3);
        if (keys)
            tags << "  keys";

        g.setColour (lit ? white : padText);
        g.setFont (mono (unit * 9.0f));
        g.drawText (tags, inner.removeFromTop (unit * 14.0f), juce::Justification::topLeft, false);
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
            if (SampleLibrary::isSupportedFile (f))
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
        const float gap = (float) getWidth() * 0.035f;
        const float cell = juce::jmin (((float) getWidth() - gap * (gridColumns - 1)) / gridColumns,
                                       ((float) getHeight() - gap * (gridRows - 1)) / gridRows);
        const float ox = ((float) getWidth() - (cell * gridColumns + gap * (gridColumns - 1))) * 0.5f;
        const float oy = ((float) getHeight() - (cell * gridRows + gap * (gridRows - 1))) * 0.5f;

        for (int i = 0; i < padsPerGroup; ++i)
        {
            const int row = gridRowOfIndex (i), col = gridColumnOfIndex (i);
            pads[(size_t) i].setBounds (juce::Rectangle<float> (ox + (float) col * (cell + gap), oy + (float) row * (cell + gap),
                                                                cell, cell).toNearestInt());
        }
    }
}
