#include "PadInspector.h"
#include "MirrorLookAndFeel.h"

namespace pm::ui
{
    // Układ jak w makiecie (karta 290 x 656, margines 16): tytuł, sampel, przebieg 70 px, gain / pan / pitch,
    // one-shot / gate, wyjście, charakter, na dole load / chop / clear i stan na urządzeniu.

    PadInspector::PadInspector (SampleLibrary& lib, DeviceLink& up) : library (lib), uploader (up)
    {
        for (auto* b : { &loadButton, &clearButton, &chopButton })
            addAndMakeVisible (*b);

        trim.onTrimEdited = [this] (int p) { if (onTrimEdited != nullptr) onTrimEdited (p); };
        addAndMakeVisible (trim);

        chopButton.setTooltip ("chop: cut this pad's sample (the trimmed part) into up to 12 slices. the first slice stays on this pad,\n"
                               "the others go to free (empty) pads of this group, then the next groups (7 8 9 / 4 5 6 / 1 2 3 / . 0 enter).\n"
                               "pads with a sample are never overwritten.");
        chopButton.onClick = [this] { showChopMenu(); };

        loadButton.setTooltip ("choose a wav / aiff file (or drop a file on a pad)");
        loadButton.onClick = [this] { if (onLoadRequest) onLoadRequest (pad); };
        clearButton.onClick = [this] { library.clearPad (pad); };

        setupSlider (gain, -48.0, 12.0, 0.1, false);
        gain.setSkewFactorFromMidPoint (-6.0);
        gain.setDoubleClickReturnValue (true, 0.0);
        gain.textFromValueFunction = [] (double v) { return juce::String (v, 1) + " db"; };
        gain.onValueChange = [this] { library.settings (pad).gainDb = (float) gain.getValue(); repaint(); };

        setupSlider (pan, -1.0, 1.0, 0.01, true);
        pan.setDoubleClickReturnValue (true, 0.0);
        pan.textFromValueFunction = [] (double v)
        {
            const int p = juce::roundToInt (std::abs (v) * 100.0);
            return p == 0 ? juce::String ("c") : (v < 0 ? "l" : "r") + juce::String (p);
        };
        pan.onValueChange = [this] { library.settings (pad).pan = (float) pan.getValue(); repaint(); };

        setupSlider (pitch, -24.0, 24.0, 1.0, true);
        pitch.setDoubleClickReturnValue (true, 0.0);
        pitch.textFromValueFunction = [] (double v) { return (v > 0 ? "+" : "") + juce::String (juce::roundToInt (v)) + " st"; };
        pitch.onValueChange = [this] { library.settings (pad).pitch = (float) pitch.getValue(); repaint(); };

        for (auto* b : { &oneShot, &gate })
        {
            b->setClickingTogglesState (false);
            addAndMakeVisible (*b);
        }
        oneShot.onClick = [this] { setGate (false); };
        gate.onClick = [this] { setGate (true); };
        gate.setTooltip ("gate: the sound plays while the note is held");

        output.addItem ("main", 1);
        for (int i = 1; i <= numAuxOutputs; ++i)
            output.addItem ("out " + juce::String (i), i + 1);
        output.onChange = [this] { library.settings (pad).output = output.getSelectedId() - 1; refresh(); };
        addAndMakeVisible (output);

        const char* charNames[] = { "off", "46.9k", "32k", "26.3k" };
        for (int i = 0; i < 4; ++i)
        {
            auto& b = character[(size_t) i];
            b.setButtonText (charNames[i]);
            b.getProperties().set ("fontPx", 11.0f);
            b.onClick = [this, i] { setCharacter (i); };
            addAndMakeVisible (b);
        }
        character[0].setTooltip ("device character: resample to the device's native rate");

        uploadButton.setTooltip ("experimental: uploads the pad sample to a free slot on the device (mono 46 875 hz)\n"
                                 "and assigns it to the same pad in the device's active project.");
        uploadButton.onClick = [this] { if (onUploadRequest) onUploadRequest (pad); };

        setPad (0);
    }

    void PadInspector::setupSlider (juce::Slider& s, double min, double max, double step, bool bipolar)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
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
        const auto& s = library.settings (pad);
        const auto info = library.getPadInfo (pad);

        juce::String text;
        switch (info.state)
        {
            case SampleLibrary::PadState::empty:   text = "empty - drop a file on the pad"; break;
            case SampleLibrary::PadState::loading: text = "loading: " + info.name; break;
            case SampleLibrary::PadState::loaded:  text = info.name + juce::String::fromUTF8 (" · ") + juce::String (info.lengthSeconds, 2) + " s"; break;
            case SampleLibrary::PadState::missing: text = "file not found: " + info.path; break;
            case SampleLibrary::PadState::error:   text = info.error + ": " + info.name; break;
        }
        sampleText = text.toLowerCase();
        sampleProblem = info.state == SampleLibrary::PadState::missing || info.state == SampleLibrary::PadState::error;
        clearButton.setEnabled (info.state != SampleLibrary::PadState::empty);

        if (! gain.isMouseButtonDown())  gain.setValue (s.gainDb.load(), juce::dontSendNotification);
        if (! pan.isMouseButtonDown())   pan.setValue (s.pan.load(), juce::dontSendNotification);
        if (! pitch.isMouseButtonDown()) pitch.setValue (s.pitch.load(), juce::dontSendNotification);
        output.setSelectedId (s.output.load() + 1, juce::dontSendNotification);

        const int assigned = s.output.load();
        const int actual = effectiveBus != nullptr ? effectiveBus (assigned) : assigned;
        outFallback = actual != assigned;
        output.setTooltip (outFallback ? "this output is disabled in the daw (or multi-out is off) - the pad plays on main" : juce::String());

        oneShot.setToggleState (s.gate.load() == 0, juce::dontSendNotification);
        gate.setToggleState (s.gate.load() != 0, juce::dontSendNotification);

        for (int i = 0; i < 4; ++i)
            character[(size_t) i].setToggleState (s.character.load() == i, juce::dontSendNotification);

        refreshUpload();
        repaint();
    }

    void PadInspector::refreshUpload()
    {
        trim.refresh();

        const auto st = uploader.getStatus();
        const auto info = library.getPadInfo (pad);
        const bool hasFile = info.state == SampleLibrary::PadState::loaded;
        const bool thisPadBusy = st.busy && st.pad == pad;
        chopButton.setEnabled (hasFile);

        juce::String text;
        int tone = 0;    // 0 zwykły, 1 w porządku, 2 błąd
        if (thisPadBusy && st.progress > 0.0f)
            text = "sending to the device " + juce::String (juce::roundToInt (st.progress * 100.0f)) + " %";
        else if (chopText.isNotEmpty() && juce::Time::getMillisecondCounter() - chopTime < 8000)
            text = chopText;
        else if (st.lastPad == pad && st.text.isNotEmpty())
        {
            text = st.text;
            tone = st.error ? 2 : 1;
        }
        else if (const int slot = library.settings (pad).deviceSlot.load(); slot > 0)
        {
            text = "on device: synced (slot " + juce::String (slot) + ")";
            tone = 1;
        }
        else if (hasFile)
            text = "not on the device (pad menu: send)";

        if (st.queued > 0)
            text << "  (+" << st.queued << ")";

        if (text != statusText || tone != statusTone)
        {
            statusText = text;
            statusTone = tone;
            repaint (0, 620, getWidth(), 30);
        }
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
        const auto& c = themeOf (*this);
        draw::card (g, getLocalBounds().toFloat(), c.panel);

        const float x = 16.0f, w = (float) getWidth() - 32.0f;
        const juce::String title = "pad " + juce::String::charToString ((juce::juce_wchar) groupLetter (groupOfPad (pad)))
                                   + "." + padLabel (indexInGroup (pad));
        draw::text (g, title, { x, 16.0f, w, 27.0f }, 16.0f, 600, c.ink);
        draw::text (g, "note " + juce::String (noteForPad (pad)), { x, 24.0f, w, 15.0f }, 12.0f, 400, c.inkSoft,
                    juce::Justification::centredRight);
        draw::text (g, sampleText, { x, 55.0f, w, 15.0f }, 12.0f, 400, sampleProblem ? c.orangeInk : c.ink);

        const struct { const char* name; juce::Slider* s; float y; } rows[] = { { "gain", &gain, 164.0f }, { "pan", &pan, 191.0f },
                                                                                 { "pitch", &pitch, 218.0f } };
        for (auto& r : rows)
        {
            draw::text (g, r.name, { x, r.y, 44.0f, 15.0f }, 12.0f, 400, c.inkSoft);
            draw::text (g, r.s->getTextFromValue (r.s->getValue()), { x + w - 56.0f, r.y, 56.0f, 15.0f }, 12.0f, 400, c.ink,
                        juce::Justification::centredRight);
        }

        draw::text (g, "out", { x, 295.5f, 70.0f, 15.0f }, 12.0f, 400, c.inkSoft);
        draw::text (g, "character", { x, 338.5f, 70.0f, 15.0f }, 12.0f, 400, c.inkSoft);

        draw::text (g, statusText, { x, 626.0f, w, 14.0f }, 11.0f, 400,
                    statusTone == 1 ? c.good : statusTone == 2 ? c.orangeInk : c.inkSoft);
    }

    void PadInspector::paintOverChildren (juce::Graphics& g)
    {
        if (! outFallback)
            return;
        // "out 1 -> main": pad gra na main, bo wyjście jest wyłączone w DAW-ie
        const auto& c = themeOf (*this);
        const auto f = font (12.0f);
        const float tx = (float) output.getX() + 11.0f + textWidth (f, output.getText());
        draw::text (g, juce::String::fromUTF8 (" → main"), { tx, (float) output.getY(), (float) output.getRight() - tx - 4.0f,
                                                                (float) output.getHeight() }, 12.0f, 400, c.ink);
    }

    void PadInspector::resized()
    {
        const int x = 16, w = getWidth() - 32;
        trim.setBounds (x, 82, w, 70);

        const int trackX = x + 54, trackW = w - 54 - 66;
        gain.setBounds (trackX, 162, trackW, 20);
        pan.setBounds (trackX, 189, trackW, 20);
        pitch.setBounds (trackX, 216, trackW, 20);

        const int half = (w - 6) / 2;
        oneShot.setBounds (x, 245, half, 30);
        gate.setBounds (x + w - half, 245, half, 30);

        output.setBounds (x + 76, 287, w - 76, 32);

        const int cw = (w - 76 - 3 * 6) / 4;
        for (int i = 0; i < 4; ++i)
            character[(size_t) i].setBounds (x + 76 + i * (cw + 6), 331, i == 3 ? w - 76 - 3 * (cw + 6) : cw, 30);

        const int bw = (w - 12) / 3;
        loadButton.setBounds (x, 582, bw, 32);
        chopButton.setBounds (x + bw + 6, 582, bw, 32);
        clearButton.setBounds (x + 2 * (bw + 6), 582, w - 2 * (bw + 6), 32);
    }
}
