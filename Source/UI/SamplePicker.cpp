#include "SamplePicker.h"
#include "MirrorLookAndFeel.h"

namespace pm::ui
{
    SamplePicker::SamplePicker()
    {
        auto setup = [this] (juce::Label& l, float size, bool soft)
        {
            l.setFont (mono (size, ! soft));
            l.setColour (juce::Label::textColourId, soft ? buildTheme.inkSoft : buildTheme.ink);
            l.setMinimumHorizontalScale (0.7f);
            addAndMakeVisible (l);
        };
        setup (title, 15.0f, false);
        setup (count, 13.0f, false);
        setup (hint, 11.5f, true);
        hint.setJustificationType (juce::Justification::topLeft);

        viewport.setViewedComponent (&rows, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);

        firstButton.onClick = [this]
        {
            for (int i = 0; i < boxes.size(); ++i)
                boxes[i]->setToggleState (i < capacity, juce::dontSendNotification);
            updateCount();
        };
        noneButton.onClick = [this]
        {
            for (auto* b : boxes)
                b->setToggleState (false, juce::dontSendNotification);
            updateCount();
        };
        cancelButton.onClick = [this] { setVisible (false); boxes.clear(); };
        loadButton.onClick = [this]
        {
            const auto list = chosen();
            if (list.isEmpty() || list.size() > capacity)
                return;
            setVisible (false);
            auto callback = onLoad;
            boxes.clear();
            if (callback)
                callback (list);
        };
        for (auto* b : { &firstButton, &noneButton, &cancelButton, &loadButton })
            addAndMakeVisible (*b);
    }

    SamplePicker::~SamplePicker() = default;

    void SamplePicker::show (const juce::Array<juce::File>& newFiles, int newCapacity, const juce::String& where,
                             std::function<void (const juce::Array<juce::File>&)> callback)
    {
        files = newFiles;
        capacity = newCapacity;
        onLoad = std::move (callback);

        title.setText ("too many samples: " + juce::String (files.size()) + " files, room for " + juce::String (capacity)
                           + " (" + where + ")", juce::dontSendNotification);
        hint.setText ("the device has 4 groups x 12 pads. tick the samples to load (each folder starts a new group, "
                      "more than 12 = next group).", juce::dontSendNotification);
        firstButton.setButtonText ("first " + juce::String (capacity));

        boxes.clear();
        rows.removeAllChildren();
        for (int i = 0; i < files.size(); ++i)
        {
            const auto& f = files[i];
            const auto label = f.getParentDirectory().getFileName() + " / " + f.getFileName();
            auto* b = boxes.add (new juce::ToggleButton (label));
            b->setToggleState (i < capacity, juce::dontSendNotification);
            b->onClick = [this] { updateCount(); };
            rows.addAndMakeVisible (b);
        }
        updateCount();
        resized();
        setVisible (true);
        toFront (true);
    }

    juce::Array<juce::File> SamplePicker::chosen() const
    {
        juce::Array<juce::File> list;
        for (int i = 0; i < boxes.size(); ++i)
            if (boxes[i]->getToggleState())
                list.add (files[i]);
        return list;
    }

    void SamplePicker::updateCount()
    {
        const int n = chosen().size();
        count.setText ("selected " + juce::String (n) + " / " + juce::String (capacity)
                           + (n > capacity ? "  - untick " + juce::String (n - capacity) + " more" : juce::String()),
                       juce::dontSendNotification);
        count.setColour (juce::Label::textColourId, n > capacity ? buildTheme.orange : buildTheme.ink);
        loadButton.setEnabled (n > 0 && n <= capacity);
    }

    void SamplePicker::paint (juce::Graphics& g)
    {
        const auto& c = themeOf (*this);
        g.fillAll (c.body.withAlpha (0.98f));
        g.setColour (c.bodyDark);
        g.drawRect (viewport.getBounds().expanded (1), 1);
    }

    void SamplePicker::resized()
    {
        auto r = getLocalBounds().reduced (36, 16);
        title.setBounds (r.removeFromTop (26));
        hint.setBounds (r.removeFromTop (34));
        count.setBounds (r.removeFromTop (24));
        auto bottom = r.removeFromBottom (30);
        r.removeFromBottom (8);
        viewport.setBounds (r);

        const int w = juce::jmax (10, viewport.getWidth() - viewport.getScrollBarThickness());
        rows.setSize (w, juce::jmax (1, boxes.size()) * rowHeight);
        for (int i = 0; i < boxes.size(); ++i)
            boxes[i]->setBounds (6, i * rowHeight, w - 12, rowHeight);

        loadButton.setBounds (bottom.removeFromRight (120));
        bottom.removeFromRight (8);
        cancelButton.setBounds (bottom.removeFromRight (100));
        firstButton.setBounds (bottom.removeFromLeft (110));
        bottom.removeFromLeft (8);
        noneButton.setBounds (bottom.removeFromLeft (80));
    }
}
