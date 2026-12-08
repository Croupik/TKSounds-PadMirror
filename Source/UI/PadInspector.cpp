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
            l.setColour (juce::Label::textColourId, colours::inkSoft);
            l.setJustificationType (juce::Justification::centredLeft);
        }
    }

    PadInspector::PadInspector (SampleLibrary& lib, IDeviceSampleUploader& up) : library (lib), uploader (up)
    {
        title.setFont (mono (15.0f, true));
        title.setColour (juce::Label::textColourId, colours::ink);
        addAndMakeVisible (title);

        sampleName.setFont (mono (12.0f));
        sampleName.setColour (juce::Label::textColourId, colours::ink);
        sampleName.setMinimumHorizontalScale (0.6f);
        addAndMakeVisible (sampleName);

        for (auto* b : { &loadButton, &clearButton })
            addAndMakeVisible (*b);

        loadButton.setTooltip (juce::String::fromUTF8 ("wybierz plik wav / aiff (albo przeciągnij plik na pad)"));
        loadButton.onClick = [this] { if (onLoadRequest) onLoadRequest (pad); };
        clearButton.onClick = [this] { library.clearPad (pad); };

        styleLabel (gainLabel, "gain");
        styleLabel (panLabel, "pan");
        styleLabel (pitchLabel, "pitch");
        styleLabel (modeLabel, "play");
        styleLabel (outLabel, "out");
        styleLabel (charLabel, "character");
        styleLabel (slotLabel, "device slot");

        for (auto* l : { &gainLabel, &panLabel, &pitchLabel, &modeLabel, &outLabel, &charLabel, &slotLabel })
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
        gate.setTooltip (juce::String::fromUTF8 ("gate: dźwięk gra, dopóki trzymasz nutę"));

        output.addItem ("main", 1);
        for (int i = 1; i <= numAuxOutputs; ++i)
            output.addItem ("out " + juce::String (i), i + 1);
        output.onChange = [this] { library.settings (pad).output = output.getSelectedId() - 1; refresh(); };

        patternChannel.addItem ("ch --", 1);
        for (int ch = 2; ch <= 16; ++ch)
            patternChannel.addItem ("ch " + juce::String (ch).paddedLeft ('0', 2), ch);
        patternChannel.setTooltip (juce::String::fromUTF8 ("pattern urządzenia: kanał midi tego pada (urządzenie: shift + sound, strona midi, gałka x).\n"
                                                          "urządzenie wysyła kroki patternu jako nutę 60 na kanale pada - plugin rozpoznaje pad po kanale.\n"
                                                          "ustaw każdemu padowi z patternu inny kanał 2-16 (1 zostaje dla padów granych na żywo)."));
        patternChannel.onChange = [this]
        {
            const int id = patternChannel.getSelectedId();
            library.settings (pad).patternChannel = id >= 2 ? id : 0;
        };
        addAndMakeVisible (patternChannel);
        outHint.setFont (mono (11.0f));
        outHint.setColour (juce::Label::textColourId, colours::orange);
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
        character[0].setTooltip (juce::String::fromUTF8 ("charakter urządzenia: przeliczenie sampla do natywnej częstotliwości"));

        setupSlider (slot, 0.0, 999.0, 1.0, false);
        slot.setSliderStyle (juce::Slider::IncDecButtons);
        slot.setIncDecButtonsMode (juce::Slider::incDecButtonsDraggable_Vertical);
        slot.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 60, 22);
        slot.textFromValueFunction = [] (double v) { return v < 0.5 ? juce::String ("--") : juce::String ((int) v).paddedLeft ('0', 3); };
        slot.valueFromTextFunction = [] (const juce::String& t) { return (double) juce::jlimit (0, 999, t.getIntValue()); };
        slot.setTooltip (juce::String::fromUTF8 ("slot dźwięku w urządzeniu (1-999) - pod przyszły upload sampli"));
        slot.onValueChange = [this] { library.settings (pad).deviceSlot = (int) slot.getValue(); };

        uploadButton.setEnabled (uploader.isAvailable());
        uploadButton.setTooltip (uploader.getDescription());
        addAndMakeVisible (uploadButton);

        for (auto* s : { &pan, &pitch, &slot })
            s->updateText();

        setPad (0);
    }

    void PadInspector::setupSlider (juce::Slider& s, double min, double max, double step, bool bipolar)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setColour (juce::Slider::textBoxTextColourId, colours::ink);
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
        refresh();
    }

    void PadInspector::refresh()
    {
        const auto& s = library.settings (pad);
        const auto info = library.getPadInfo (pad);

        title.setText ("pad " + juce::String::charToString ((juce::juce_wchar) groupLetter (groupOfPad (pad)))
                           + " " + padLabel (indexInGroup (pad)) + "   note " + juce::String (noteForPad (pad)),
                       juce::dontSendNotification);

        juce::String text;
        switch (info.state)
        {
            case SampleLibrary::PadState::empty:   text = juce::String::fromUTF8 ("pusty - przeciągnij plik na pad"); break;
            case SampleLibrary::PadState::loading: text = juce::String::fromUTF8 ("ładowanie: ") + info.name; break;
            case SampleLibrary::PadState::loaded:  text = info.name + "  " + juce::String (info.lengthSeconds, 2) + " s"; break;
            case SampleLibrary::PadState::missing: text = "brak pliku: " + info.path; break;
            case SampleLibrary::PadState::error:   text = info.error + ": " + info.name; break;
        }
        sampleName.setText (text.toLowerCase(), juce::dontSendNotification);
        sampleName.setColour (juce::Label::textColourId,
                              info.state == SampleLibrary::PadState::missing || info.state == SampleLibrary::PadState::error
                                  ? colours::orange : colours::ink);
        sampleName.setTooltip (info.path);
        clearButton.setEnabled (info.state != SampleLibrary::PadState::empty);

        gain.setValue (s.gainDb.load(), juce::dontSendNotification);
        pan.setValue (s.pan.load(), juce::dontSendNotification);
        pitch.setValue (s.pitch.load(), juce::dontSendNotification);
        slot.setValue (s.deviceSlot.load(), juce::dontSendNotification);
        output.setSelectedId (s.output.load() + 1, juce::dontSendNotification);
        patternChannel.setSelectedId (s.patternChannel.load() >= 2 ? s.patternChannel.load() : 1, juce::dontSendNotification);

        const int assigned = s.output.load();
        const int actual = effectiveBus != nullptr ? effectiveBus (assigned) : assigned;
        outHint.setText (actual != assigned ? juce::String::fromUTF8 ("→ main") : juce::String(),
                         juce::dontSendNotification);
        outHint.setTooltip (juce::String::fromUTF8 ("to wyjście jest wyłączone w DAW-ie (albo multi-out jest wyłączony) - pad gra na main"));

        oneShot.setToggleState (s.gate.load() == 0, juce::dontSendNotification);
        gate.setToggleState (s.gate.load() != 0, juce::dontSendNotification);

        for (int i = 0; i < 4; ++i)
            character[(size_t) i].setToggleState (s.character.load() == i, juce::dontSendNotification);
    }

    void PadInspector::paint (juce::Graphics& g)
    {
        // cienkie linie podziału jak nadruk na obudowie
        g.setColour (colours::bodyDark);
        g.fillRect (0, 0, getWidth(), 1);
        g.fillRect (0, uploadButton.getY() - 10, getWidth(), 1);
    }

    void PadInspector::resized()
    {
        auto r = getLocalBounds().reduced (0, 8);
        title.setBounds (r.removeFromTop (22));
        sampleName.setBounds (r.removeFromTop (20));
        r.removeFromTop (4);

        auto buttons = r.removeFromTop (24);
        loadButton.setBounds (buttons.removeFromLeft (80));
        buttons.removeFromLeft (6);
        clearButton.setBounds (buttons.removeFromLeft (64));
        r.removeFromTop (10);

        auto row = [&r] (juce::Label& label, int h = 26)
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
        output.setBounds (outRow.removeFromLeft (86));
        outRow.removeFromLeft (4);
        patternChannel.setBounds (outRow.removeFromLeft (66));
        outRow.removeFromLeft (4);
        outHint.setBounds (outRow);

        auto chars = row (charLabel, 24);
        const int w = (chars.getWidth() - 9) / 4;
        for (auto& b : character)
        {
            b.setBounds (chars.removeFromLeft (w));
            chars.removeFromLeft (3);
        }

        r.removeFromTop (12);
        auto slotRow = row (slotLabel, 26);
        slot.setBounds (slotRow.removeFromLeft (110));
        slotRow.removeFromLeft (8);
        uploadButton.setBounds (slotRow.removeFromLeft (76));
    }
}
