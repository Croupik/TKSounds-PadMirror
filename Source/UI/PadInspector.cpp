#include "PadInspector.h"
#include "MirrorLookAndFeel.h"

namespace pm::ui
{
    namespace
    {
        void styleLabel (juce::Label& l, const juce::String& text, float size = 11.5f)
        {
            l.setText (text, juce::dontSendNotification);
            l.setFont (mono (size));
            l.setColour (juce::Label::textColourId, buildTheme.inkSoft);
            l.setJustificationType (juce::Justification::centredLeft);
        }
    }

    PadInspector::PadInspector (SampleLibrary& lib, DeviceLink& up) : library (lib), uploader (up)
    {
        title.setFont (mono (15.0f, true));
        title.setColour (juce::Label::textColourId, buildTheme.ink);
        addAndMakeVisible (title);

        sampleName.setFont (mono (12.0f));
        sampleName.setColour (juce::Label::textColourId, buildTheme.ink);
        sampleName.setMinimumHorizontalScale (0.6f);
        addAndMakeVisible (sampleName);

        for (auto* b : { &loadButton, &clearButton })
            addAndMakeVisible (*b);

        trim.onTrimEdited = [this] (int p) { if (onTrimEdited != nullptr) onTrimEdited (p); };

        chopButton.setTooltip ("chop: cut this pad's sample (the trimmed part) into up to 12 slices. the first slice stays on this pad,\n"
                               "the others go to free (empty) pads of this group, then the next groups (7 8 9 / 4 5 6 / 1 2 3 / . 0 enter).\n"
                               "pads with a sample are never overwritten.");
        chopButton.onClick = [this] { showChopMenu(); };
        addAndMakeVisible (chopButton);
        addAndMakeVisible (trim);

        loadButton.setTooltip (juce::String::fromUTF8 ("choose a wav / aiff file (or drop a file on a pad)"));
        loadButton.onClick = [this] { if (onLoadRequest) onLoadRequest (pad); };
        clearButton.onClick = [this] { library.clearPad (pad); };

        styleLabel (gainLabel, "gain");
        styleLabel (panLabel, "pan");
        styleLabel (pitchLabel, "pitch");
        styleLabel (modeLabel, "play");
        styleLabel (outLabel, "out");
        styleLabel (charLabel, "character");

        for (auto* l : { &gainLabel, &panLabel, &pitchLabel, &modeLabel, &outLabel, &charLabel })
            addAndMakeVisible (*l);

        setupSlider (gain, -48.0, 12.0, 0.1, false);
        gain.setTextValueSuffix (" db");
        gain.setDoubleClickReturnValue (true, 0.0);
        gain.onValueChange = [this] { library.settings (pad).gainDb = (float) gain.getValue(); };

        setupSlider (pan, -1.0, 1.0, 0.01, true);
        pan.setDoubleClickReturnValue (true, 0.0);
        pan.textFromValueFunction = [] (double v)
        {
            const int p = juce::roundToInt (std::abs (v) * 100.0);
            return p == 0 ? juce::String ("c") : (v < 0 ? "l" : "r") + juce::String (p);
        };
        pan.onValueChange = [this] { library.settings (pad).pan = (float) pan.getValue(); };

        setupSlider (pitch, -24.0, 24.0, 1.0, true);
        pitch.setDoubleClickReturnValue (true, 0.0);
        pitch.textFromValueFunction = [] (double v) { return (v > 0 ? "+" : "") + juce::String (juce::roundToInt (v)) + " st"; };
        pitch.onValueChange = [this] { library.settings (pad).pitch = (float) pitch.getValue(); };

        for (auto* b : { &oneShot, &gate })
        {
            b->setClickingTogglesState (false);
            addAndMakeVisible (*b);
        }
        oneShot.onClick = [this] { setGate (false); };
        gate.onClick = [this] { setGate (true); };
        gate.setTooltip (juce::String::fromUTF8 ("gate: the sound plays while the note is held"));

        output.addItem ("main", 1);
        for (int i = 1; i <= numAuxOutputs; ++i)
            output.addItem ("out " + juce::String (i), i + 1);
        output.onChange = [this] { library.settings (pad).output = output.getSelectedId() - 1; refresh(); };

        outHint.setFont (mono (11.0f));
        outHint.setColour (juce::Label::textColourId, buildTheme.orange);
        addAndMakeVisible (outHint);
        addAndMakeVisible (output);

        const char* charNames[] = { "off", "46.9k", "32k", "26.3k" };
        for (int i = 0; i < 4; ++i)
        {
            auto& b = character[(size_t) i];
            b.setButtonText (charNames[i]);
            b.onClick = [this, i] { setCharacter (i); };
            addAndMakeVisible (b);
        }
        character[0].setTooltip (juce::String::fromUTF8 ("device character: resample to the device's native rate"));

        styleLabel (deviceLabel, "device");
        addAndMakeVisible (deviceLabel);
        uploadButton.setTooltip (juce::String::fromUTF8 ("experimental: uploads the pad sample to a free slot on the device (mono 46 875 hz)\n"
                                                         "and assigns it to the same pad in the device's active project.\n"
                                                         "close the browser sample tool meanwhile. about 3 s of sending per 1 s of audio."));
        uploadButton.onClick = [this] { if (onUploadRequest) onUploadRequest (pad); };
        addAndMakeVisible (uploadButton);
        uploadStatus.setFont (mono (10.5f));
        uploadStatus.setMinimumHorizontalScale (0.6f);
        uploadStatus.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (uploadStatus);

        for (auto* s : { &pan, &pitch })
            s->updateText();

        setPad (0);
    }

    void PadInspector::setupSlider (juce::Slider& s, double min, double max, double step, bool bipolar)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setColour (juce::Slider::textBoxTextColourId, buildTheme.ink);
        s.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 62, 20);
        s.setRange (min, max, step);
        if (bipolar)
            s.getProperties().set ("bipolar", true);
        addAndMakeVisible (s);
    }

    void PadInspector::setGate (bool g)
    {
        library.settings (pad).gate = g ? 1 : 0;
        refresh();
    }

    void PadInspector::setCharacter (int c)
    {
        library.settings (pad).character = c;
        refresh();
    }

    void PadInspector::setPad (int newPad)
    {
        pad = juce::jlimit (0, numPads - 1, newPad);
        trim.setPad (pad);
        refresh();
    }

    void PadInspector::refresh()
    {
        const auto& colours = themeOf (*this);
        const auto& s = library.settings (pad);
        const auto info = library.getPadInfo (pad);

        title.setText ("pad " + juce::String::charToString ((juce::juce_wchar) groupLetter (groupOfPad (pad)))
                           + " " + padLabel (indexInGroup (pad)) + "   note " + juce::String (noteForPad (pad)),
                       juce::dontSendNotification);

        juce::String text;
        switch (info.state)
        {
            case SampleLibrary::PadState::empty:   text = juce::String::fromUTF8 ("empty - drop a file on the pad"); break;
            case SampleLibrary::PadState::loading: text = juce::String::fromUTF8 ("loading: ") + info.name; break;
            case SampleLibrary::PadState::loaded:  text = info.name + "  " + juce::String (info.lengthSeconds, 2) + " s"; break;
            case SampleLibrary::PadState::missing: text = "file not found: " + info.path; break;
            case SampleLibrary::PadState::error:   text = info.error + ": " + info.name; break;
        }
        sampleName.setText (text.toLowerCase(), juce::dontSendNotification);
        sampleName.setColour (juce::Label::textColourId,
                              info.state == SampleLibrary::PadState::missing || info.state == SampleLibrary::PadState::error
                                  ? colours.orange : colours.ink);
        sampleName.setTooltip (info.path);
        clearButton.setEnabled (info.state != SampleLibrary::PadState::empty);
        refreshUpload();

        gain.setValue (s.gainDb.load(), juce::dontSendNotification);
        pan.setValue (s.pan.load(), juce::dontSendNotification);
        pitch.setValue (s.pitch.load(), juce::dontSendNotification);
        output.setSelectedId (s.output.load() + 1, juce::dontSendNotification);

        const int assigned = s.output.load();
        const int actual = effectiveBus != nullptr ? effectiveBus (assigned) : assigned;
        outHint.setText (actual != assigned ? juce::String::fromUTF8 ("→ main") : juce::String(),
                         juce::dontSendNotification);
        outHint.setTooltip (juce::String::fromUTF8 ("this output is disabled in the DAW (or multi-out is off) - the pad plays on main"));

        oneShot.setToggleState (s.gate.load() == 0, juce::dontSendNotification);
        gate.setToggleState (s.gate.load() != 0, juce::dontSendNotification);

        for (int i = 0; i < 4; ++i)
            character[(size_t) i].setToggleState (s.character.load() == i, juce::dontSendNotification);
    }

    void PadInspector::refreshUpload()
    {
        const auto& colours = themeOf (*this);
        trim.refresh();

        const auto st = uploader.getStatus();
        const auto info = library.getPadInfo (pad);
        const bool hasFile = info.state == SampleLibrary::PadState::loaded;
        const bool thisPadBusy = st.busy && st.pad == pad;

        uploadButton.setEnabled (hasFile && ! thisPadBusy);
        chopButton.setEnabled (hasFile);

        juce::String text;
        bool error = false;
        if (thisPadBusy && st.progress > 0.0f)
            text = juce::String::fromUTF8 ("sending ") + juce::String (juce::roundToInt (st.progress * 100.0f)) + " %";
        else if (chopText.isNotEmpty() && juce::Time::getMillisecondCounter() - chopTime < 8000)
            text = chopText;
        else if (st.lastPad == pad && st.text.isNotEmpty())
        {
            text = st.text;
            error = st.error;
        }
        else if (const int slot = library.settings (pad).deviceSlot.load(); slot > 0)
            text = juce::String::fromUTF8 ("on device: slot ") + juce::String (slot);

        if (st.queued > 0)
            text << "  (+" << st.queued << ")";

        uploadStatus.setText (text, juce::dontSendNotification);
        uploadStatus.setColour (juce::Label::textColourId, error ? colours.orange : colours.inkSoft);
        uploadStatus.setTooltip (text);
    }

    void PadInspector::showChopMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader ("chop: 1st slice here, the rest on free pads");
        juce::PopupMenu equal, hits;
        for (int n : { 2, 3, 4, 6, 8, 12 })
            equal.addItem (n, juce::String (n) + " equal slices");
        for (int n : { 4, 6, 8, 12 })
            hits.addItem (100 + n, "up to " + juce::String (n) + " slices");
        m.addSubMenu ("at transients (hits)", hits);
        m.addSubMenu ("equal slices", equal);

        const int forPad = pad;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (chopButton),
                         [safe = juce::Component::SafePointer<PadInspector> (this), forPad] (int id)
                         {
                             if (safe == nullptr || id == 0 || safe->onChopRequest == nullptr)
                                 return;
                             safe->chopText = safe->onChopRequest (forPad, id > 100, id > 100 ? id - 100 : id);
                             safe->chopTime = juce::Time::getMillisecondCounter();
                             safe->refreshUpload();
                         });
    }

    void PadInspector::paint (juce::Graphics& g)
    {
        const auto& colours = themeOf (*this);
        // cienkie linie podziału jak nadruk na obudowie
        g.setColour (colours.bodyDark);
        g.fillRect (0, 0, getWidth(), 1);
        g.fillRect (0, uploadButton.getY() - 8, getWidth(), 1);
    }

    void PadInspector::resized()
    {
        auto r = getLocalBounds().reduced (0, 8);
        auto top = r.removeFromTop (24);
        clearButton.setBounds (top.removeFromRight (56));
        top.removeFromRight (6);
        loadButton.setBounds (top.removeFromRight (56));
        title.setBounds (top);
        auto nameRow = r.removeFromTop (22);
        chopButton.setBounds (nameRow.removeFromRight (56).reduced (0, 1));
        nameRow.removeFromRight (6);
        sampleName.setBounds (nameRow);
        trim.setBounds (r.removeFromTop (44));
        r.removeFromTop (6);

        auto row = [&r] (juce::Label& label, int h = 22)
        {
            auto line = r.removeFromTop (h);
            label.setBounds (line.removeFromLeft (70));
            r.removeFromTop (4);
            return line;
        };

        gain.setBounds (row (gainLabel));
        pan.setBounds (row (panLabel));
        pitch.setBounds (row (pitchLabel));

        auto mode = row (modeLabel, 24);
        oneShot.setBounds (mode.removeFromLeft (mode.getWidth() / 2 - 2));
        mode.removeFromLeft (4);
        gate.setBounds (mode);

        auto outRow = row (outLabel, 24);
        output.setBounds (outRow.removeFromLeft (100));
        outRow.removeFromLeft (6);
        outHint.setBounds (outRow);

        auto chars = row (charLabel, 24);
        const int w = (chars.getWidth() - 9) / 4;
        for (auto& b : character)
        {
            b.setBounds (chars.removeFromLeft (w));
            chars.removeFromLeft (3);
        }

        auto dev = row (deviceLabel, 24);
        uploadButton.setBounds (dev.removeFromLeft (130));
        uploadStatus.setBounds (r.removeFromTop (22).withTrimmedLeft (70));
    }
}
