#include "PluginEditor.h"

using namespace pm::ui;

namespace
{
    void styleSliderText (juce::Slider& s)
    {
        s.setColour (juce::Slider::textBoxTextColourId, colours::ink);
        s.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    }

    const juce::Identifier uiScaleProp ("uiScale"), uiGroupProp ("uiGroup"), uiPadProp ("uiPad");

    void printLabel (juce::Label& l, const juce::String& text, juce::Justification j = juce::Justification::centredLeft)
    {
        l.setText (text, juce::dontSendNotification);
        l.setFont (mono (11.5f));
        l.setColour (juce::Label::textColourId, colours::inkSoft);
        l.setJustificationType (j);
    }
}

//==================================================================================================
MirrorPanel::MirrorPanel (PadMirrorProcessor& p)
    : processor (p),
      library (p.getLibrary()),
      inspector (p.getLibrary(), p.getUploader()),
      devicePanel (p.getBridge(), p.apvts)
{
    using namespace pm::param;
    auto& apvts = processor.apvts;

    addAndMakeVisible (display);
    addAndMakeVisible (grid);
    addAndMakeVisible (inspector);
    addAndMakeVisible (devicePanel);
    devicePanel.midiInText = [this] { return processor.getMidiInText(); };

    // --- FX X / Y: duże okrągłe pokrętła ----------------------------------------------------------
    for (auto* s : { &fxX, &fxY })
    {
        s->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s->setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
        s->getProperties().set ("fx", true);
        s->setMouseDragSensitivity (220);
        addAndMakeVisible (*s);
    }
    fxXAttachment = std::make_unique<SliderAttachment> (apvts, pm::param::fxX, fxX);
    fxYAttachment = std::make_unique<SliderAttachment> (apvts, pm::param::fxY, fxY);
    fxX.setTooltip ("fx x - cc 12");
    fxY.setTooltip ("fx y - cc 13");
    printLabel (fxXLabel, {}, juce::Justification::centred);
    printLabel (fxYLabel, {}, juce::Justification::centred);
    addAndMakeVisible (fxXLabel);
    addAndMakeVisible (fxYLabel);

    // --- grupy -----------------------------------------------------------------------------------
    for (int g = 0; g < pm::numGroups; ++g)
    {
        const auto letter = juce::String::charToString ((juce::juce_wchar) pm::groupLetter (g));

        auto& gb = groupButtons[(size_t) g];
        gb.setButtonText (letter);
        gb.onClick = [this, g] { selectGroup (g); };
        gb.setTooltip ("grupa " + letter + juce::String::fromUTF8 (": nuty ") + juce::String (36 + g * 12)
                       + "-" + juce::String (47 + g * 12));
        addAndMakeVisible (gb);

        auto& mb = muteButtons[(size_t) g];
        mb.setButtonText ("m");
        mb.setClickingTogglesState (true);
        mb.setTooltip ("mute " + letter + " (lustro)");
        addAndMakeVisible (mb);
        buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, mute (g), mb));

        auto& sb = soloButtons[(size_t) g];
        sb.setButtonText ("s");
        sb.setClickingTogglesState (true);
        sb.setTooltip ("solo " + letter + " (lustro)");
        addAndMakeVisible (sb);
        buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, solo (g), sb));
    }

    // --- pady ------------------------------------------------------------------------------------
    for (auto& pad : grid.getPads())
    {
        pad.onSelect = [this] (int padIndex) { selectPad (padIndex); };
        pad.onPress = [this] (int padIndex, bool down) { processor.sendUiNote (pm::noteForPad (padIndex), down); };
        pad.onFileDropped = [this] (int padIndex, const juce::File& f) { library.loadFile (padIndex, f); selectPad (padIndex); };
        pad.onDoubleClick = [this] (int padIndex) { chooseFile (padIndex); };
        pad.onMenu = [this] (int padIndex) { showPadMenu (padIndex); };
    }

    inspector.onLoadRequest = [this] (int pad) { chooseFile (pad); };
    inspector.effectiveBus = [this] (int assigned)
    {
        const bool multi = processor.apvts.getRawParameterValue (pm::param::multiOut)->load() > 0.5f;
        return multi ? pm::resolveOutputBus (assigned, processor.getEnabledBuses()) : pm::mainBus;
    };

    // --- pasek globalny --------------------------------------------------------------------------
    clockToggle.setTooltip (juce::String::fromUTF8 ("midi clock 24 ppqn + start/stop wg transportu DAW-a (tryb port)"));
    monitorToggle.setTooltip (juce::String::fromUTF8 ("wycisza lustro - zostaje samo sterowanie urządzeniem"));
    multiOutToggle.setTooltip (juce::String::fromUTF8 ("wyłączone: wszystkie pady na main"));
    keysToggle.setTooltip (juce::String::fromUTF8 ("lustro gra wybrany pad chromatycznie (60 = oryginał)"));
    programToggle.setTooltip (juce::String::fromUTF8 ("eksperymentalne: przekazuj program change do urządzenia"));

    pickupToggle.setTooltip (juce::String::fromUTF8 ("gałki x / y urządzenia przejmują parametr dopiero, gdy miną zapisaną wartość\n"
                                                     "(do tego czasu plugin od razu przywraca w urządzeniu zapisaną wartość)"));

    for (auto* t : { &clockToggle, &monitorToggle, &multiOutToggle, &keysToggle, &programToggle, &pickupToggle })
        addAndMakeVisible (*t);

    buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, clockOn, clockToggle));
    buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, monitorDevice, monitorToggle));
    buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, multiOut, multiOutToggle));
    buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, keysMode, keysToggle));
    buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, programChange, programToggle));
    buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, knobPickup, pickupToggle));

    keysToggle.onClick = [this]
    {
        if (keysToggle.getToggleState())
            if (auto* kp = processor.apvts.getParameter (pm::param::keysPad))
                kp->setValueNotifyingHost (kp->convertTo0to1 ((float) selectedPad));
        updatePads();
    };

    for (auto* s : { &delay, &level })
    {
        styleSliderText (*s);
        s->setSliderStyle (juce::Slider::LinearHorizontal);
        s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 20);
        addAndMakeVisible (*s);
    }
    delayAttachment = std::make_unique<SliderAttachment> (apvts, mirrorDelayMs, delay);
    levelAttachment = std::make_unique<SliderAttachment> (apvts, mirrorLevel, level);
    delay.setTextValueSuffix (" ms");
    level.setTextValueSuffix (" db");
    delay.setTooltip (juce::String::fromUTF8 ("opóźnienie lustra względem dźwięku z urządzenia (kompensacja)"));
    printLabel (delayLabel, "mirror delay");
    printLabel (levelLabel, "mirror level");
    addAndMakeVisible (delayLabel);
    addAndMakeVisible (levelLabel);

    scaleButton.onClick = [this] { if (onScaleButton) onScaleButton(); };
    scaleButton.setTooltip ("rozmiar okna");
    addAndMakeVisible (scaleButton);

    helpButton.setTooltip ("instrukcja");
    helpButton.onClick = [this] { help.setVisible (! help.isVisible()); help.toFront (false); };
    addAndMakeVisible (helpButton);
    addChildComponent (help);

    // stan okna
    selectGroup ((int) apvts.state.getProperty (uiGroupProp, 0));
    selectPad ((int) apvts.state.getProperty (uiPadProp, 0));

    for (int i = 0; i < pm::numPads; ++i)
        lastHits[(size_t) i] = processor.getPadHitCount (i);
    lastDeviceHits = processor.getDeviceHitCount();

    library.addChangeListener (this);
    updatePads();
    updateDisplay();
    startTimerHz (30);
}

MirrorPanel::~MirrorPanel()
{
    library.removeChangeListener (this);
}

void MirrorPanel::changeListenerCallback (juce::ChangeBroadcaster*)
{
    updatePads();
    inspector.refresh();
    updateDisplay();
}

void MirrorPanel::selectGroup (int group)
{
    group = juce::jlimit (0, pm::numGroups - 1, group);
    grid.setGroup (group);
    processor.apvts.state.setProperty (uiGroupProp, group, nullptr);

    for (int g = 0; g < pm::numGroups; ++g)
        groupButtons[(size_t) g].setToggleState (g == group, juce::dontSendNotification);

    if (pm::groupOfPad (selectedPad) != group)
        selectPad (pm::padFromGroupIndex (group, pm::indexInGroup (selectedPad)));

    updatePads();
}

void MirrorPanel::selectPad (int pad)
{
    selectedPad = juce::jlimit (0, pm::numPads - 1, pad);
    processor.apvts.state.setProperty (uiPadProp, selectedPad, nullptr);
    inspector.setPad (selectedPad);

    for (auto& p : grid.getPads())
        p.setSelected (p.getPad() == selectedPad);

    updateDisplay();
}

void MirrorPanel::updatePads()
{
    const bool keys = processor.apvts.getRawParameterValue (pm::param::keysMode)->load() > 0.5f;
    const int keysPad = juce::roundToInt (processor.apvts.getRawParameterValue (pm::param::keysPad)->load());
    const bool multi = processor.apvts.getRawParameterValue (pm::param::multiOut)->load() > 0.5f;
    const auto enabled = processor.getEnabledBuses();

    for (auto& p : grid.getPads())
    {
        const int pad = p.getPad();
        const auto info = library.getPadInfo (pad);
        const auto& s = library.settings (pad);

        PadComponent::Content c = PadComponent::Content::empty;
        switch (info.state)
        {
            case pm::SampleLibrary::PadState::empty:   c = PadComponent::Content::empty; break;
            case pm::SampleLibrary::PadState::loading: c = PadComponent::Content::loading; break;
            case pm::SampleLibrary::PadState::loaded:  c = PadComponent::Content::loaded; break;
            case pm::SampleLibrary::PadState::missing: c = PadComponent::Content::missing; break;
            case pm::SampleLibrary::PadState::error:   c = PadComponent::Content::error; break;
        }

        // pokazujemy wyjście, na które pad faktycznie trafi (fallback na main, gdy DAW wyłączył bus)
        const int bus = multi ? pm::resolveOutputBus (s.output.load(), enabled) : pm::mainBus;
        p.setContent (c, info.name, bus, s.deviceSlot.load(), keys && keysPad == pad);
        p.setSelected (pad == selectedPad);
    }
}

void MirrorPanel::updateDisplay()
{
    const int pad = lastHitPad >= 0 ? lastHitPad : selectedPad;
    const auto info = library.getPadInfo (pad);
    const int channel = juce::roundToInt (processor.apvts.getRawParameterValue (pm::param::midiChannel)->load());
    const int mode = juce::roundToInt (processor.apvts.getRawParameterValue (pm::param::bridgeMode)->load());

    juce::StringArray lines;

    lines.add (("pad " + juce::String::charToString ((juce::juce_wchar) pm::groupLetter (pm::groupOfPad (pad))) + "-"
                + pm::padLabel (pm::indexInGroup (pad))).paddedRight (' ', 12)
               + "n" + juce::String (pm::noteForPad (pad)) + " ch" + juce::String (channel).paddedLeft ('0', 2));

    juce::String name;
    switch (info.state)
    {
        case pm::SampleLibrary::PadState::empty:   name = "-- empty --"; break;
        case pm::SampleLibrary::PadState::loading: name = "loading..."; break;
        case pm::SampleLibrary::PadState::loaded:  name = info.name; break;
        case pm::SampleLibrary::PadState::missing: name = "~missing " + info.name; break;
        case pm::SampleLibrary::PadState::error:   name = "~error " + info.name; break;
    }
    lines.add (name);

    const bool clockOn = processor.apvts.getRawParameterValue (pm::param::clockOn)->load() > 0.5f;
    lines.add ("bpm " + juce::String (processor.getHostBpm(), 1).paddedLeft (' ', 5)
               + (processor.isHostPlaying() ? " > play" : " # stop")
               + (clockOn && processor.getClock().isClockRunning() ? " clk" : ""));

    const auto st = processor.getBridge().getStatus();
    juce::String dev;
    if (mode == pm::param::bridgeOff)          dev = "dev: midi off";
    else if (mode == pm::param::bridgeHost)    dev = "dev: via host";
    else switch (st.state)
    {
        case pm::MidiBridge::State::connected: dev = "dev: connected"; break;
        case pm::MidiBridge::State::busy:      dev = "~dev: port busy!"; break;
        case pm::MidiBridge::State::missing:   dev = "~dev: not found"; break;
        case pm::MidiBridge::State::off:       dev = "dev: -- mirror only"; break;
    }
    lines.add (dev);

    display.setLines (lines);
}

void MirrorPanel::timerCallback()
{
    ++tick;

    for (int pad = 0; pad < pm::numPads; ++pad)
    {
        const auto hits = processor.getPadHitCount (pad);
        if (hits != lastHits[(size_t) pad])
        {
            lastHits[(size_t) pad] = hits;
            lastHitPad = pad;
            if (auto* comp = grid.findPad (pad))
                comp->trigger();
        }
    }

    // Grupa wybrana na urządzeniu: urządzenie jej nie wysyła, więc okno idzie za padami granymi na urządzeniu
    // (dopiero gdy dwa uderzenia z rzędu są z tej samej grupy - pattern grający kilka grup nie skacze po oknie).
    const auto deviceHitCount = processor.getDeviceHitCount();
    if (deviceHitCount != lastDeviceHits)
    {
        lastDeviceHits = deviceHitCount;
        const int pad = processor.getLastDevicePad();
        if (pm::isValidPad (pad))
        {
            const int g = pm::groupOfPad (pad);
            if (g == lastDeviceGroup && g != grid.getGroup())
                selectGroup (g);
            lastDeviceGroup = g;
        }
    }

    for (auto& p : grid.getPads())
        p.advanceFlash (0.09f);

    // Stan gałki urządzenia: "czeka" = gałka jest w innym miejscu niż zapisana wartość (pickup ją ignoruje),
    // "gałka" = gałka przejęła parametr.
    for (int k = 0; k < 2; ++k)
    {
        auto& label = k == 0 ? fxXLabel : fxYLabel;
        const auto& slider = k == 0 ? fxX : fxY;
        const int state = processor.getKnobState (k);
        const auto suffix = state == 1 ? juce::String ("czeka") : state == 2 ? juce::String::fromUTF8 ("gałka")
                                                                         : juce::String (k == 0 ? "cc12" : "cc13");
        label.setText (juce::String (k == 0 ? "x  " : "y  ") + juce::String ((int) slider.getValue()).paddedLeft ('0', 3)
                         + "  " + suffix, juce::dontSendNotification);
        label.setColour (juce::Label::textColourId, state == 1 ? colours::orange : colours::inkSoft);
    }

    if (tick % 3 == 0)
        updateDisplay();

    if (tick % 10 == 0)
        devicePanel.update();

    if (tick % 15 == 0)
    {
        updatePads();
        inspector.refresh();
    }
}

void MirrorPanel::chooseFile (int pad)
{
    chooser = std::make_unique<juce::FileChooser> ("sampel dla pada", juce::File(), "*.wav;*.aif;*.aiff;*.flac");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, pad] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f.existsAsFile())
                              {
                                  library.loadFile (pad, f);
                                  selectPad (pad);
                              }
                          });
}

void MirrorPanel::showPadMenu (int pad)
{
    juce::PopupMenu m;
    m.addItem (1, "load sample...");
    m.addItem (2, "clear", library.getPadInfo (pad).state != pm::SampleLibrary::PadState::empty);
    m.addSeparator();
    m.addItem (3, "use as keys pad");

    m.showMenuAsync (juce::PopupMenu::Options(), [this, pad] (int result)
    {
        if (result == 1)
            chooseFile (pad);
        else if (result == 2)
            library.clearPad (pad);
        else if (result == 3)
        {
            if (auto* kp = processor.apvts.getParameter (pm::param::keysPad))
                kp->setValueNotifyingHost (kp->convertTo0to1 ((float) pad));
            if (auto* km = processor.apvts.getParameter (pm::param::keysMode))
                km->setValueNotifyingHost (1.0f);
            updatePads();
        }
    });
}

void MirrorPanel::paint (juce::Graphics& g)
{
    using namespace colours;
    g.fillAll (body);

    // nagłówek: nazwa jak nadruk
    g.setColour (ink);
    g.setFont (mono (20.0f, true));
    g.drawText ("padmirror", 24, 10, 200, 26, juce::Justification::centredLeft);
    g.setColour (inkSoft);
    g.setFont (mono (11.5f));
    g.drawText ("tksounds  /  midi control + sample mirror", 152, 12, 400, 24, juce::Justification::centredLeft);

    // linie podziału
    g.setColour (bodyDark);
    g.fillRect (24, 46, baseWidth - 48, 1);
    g.fillRect (24, 522, baseWidth - 48, 1);
    g.fillRect (686, 56, 1, 456);
    g.fillRect (330, 56, 1, 456);

    // drobne nadruki sekcji
    g.setColour (inkSoft);
    g.setFont (mono (11.0f));
    g.drawText ("fx", 24, 192, 100, 14, juce::Justification::centredLeft);
    g.drawText ("group", 24, 396, 100, 14, juce::Justification::centredLeft);
    g.drawText ("mute / solo", 24, 452, 160, 14, juce::Justification::centredLeft);
    g.drawText ("device", 700, 52, 100, 14, juce::Justification::centredLeft);
    g.drawText ("pad", 700, 186, 100, 14, juce::Justification::centredLeft);
}

void MirrorPanel::resized()
{
    scaleButton.setBounds (baseWidth - 24 - 64, 12, 64, 24);
    helpButton.setBounds (baseWidth - 24 - 64 - 34, 12, 26, 24);
    help.setBounds (getLocalBounds().withTrimmedTop (44));

    display.setBounds (24, 58, 290, 124);

    fxX.setBounds (24, 210, 140, 140);
    fxY.setBounds (174, 210, 140, 140);
    fxXLabel.setBounds (24, 354, 140, 18);
    fxYLabel.setBounds (174, 354, 140, 18);

    for (int g = 0; g < pm::numGroups; ++g)
    {
        const int x = 24 + g * 74;
        groupButtons[(size_t) g].setBounds (x, 414, 66, 32);
        muteButtons[(size_t) g].setBounds (x, 470, 31, 24);
        soloButtons[(size_t) g].setBounds (x + 35, 470, 31, 24);
    }

    grid.setBounds (344, 58, 328, 454);

    devicePanel.setBounds (700, 70, 276, 114);
    inspector.setBounds (700, 200, 276, 316);

    clockToggle.setBounds (24, 536, 90, 26);
    multiOutToggle.setBounds (124, 536, 110, 26);
    monitorToggle.setBounds (244, 536, 160, 26);
    keysToggle.setBounds (414, 536, 120, 26);
    programToggle.setBounds (544, 536, 190, 26);
    pickupToggle.setBounds (744, 536, 140, 26);

    delayLabel.setBounds (24, 580, 100, 28);
    delay.setBounds (124, 580, 330, 28);
    levelLabel.setBounds (490, 580, 100, 28);
    level.setBounds (590, 580, 330, 28);
}

//==================================================================================================
PadMirrorEditor::PadMirrorEditor (PadMirrorProcessor& p)
    : AudioProcessorEditor (p), processor (p), panel (p)
{
    setLookAndFeel (&lookAndFeel);
    addAndMakeVisible (panel);
    panel.onScaleButton = [this] { cycleScale(); };

    const double scale = juce::jlimit (0.75, 2.5, (double) processor.apvts.state.getProperty (uiScaleProp, 1.0));

    setResizable (true, true);
    setResizeLimits ((int) (MirrorPanel::baseWidth * 0.75), (int) (MirrorPanel::baseHeight * 0.75),
                     (int) (MirrorPanel::baseWidth * 2.5), (int) (MirrorPanel::baseHeight * 2.5));
    getConstrainer()->setFixedAspectRatio ((double) MirrorPanel::baseWidth / MirrorPanel::baseHeight);
    setSize (juce::roundToInt (MirrorPanel::baseWidth * scale), juce::roundToInt (MirrorPanel::baseHeight * scale));
}

PadMirrorEditor::~PadMirrorEditor()
{
    setLookAndFeel (nullptr);
}

void PadMirrorEditor::cycleScale()
{
    static constexpr double steps[] = { 1.0, 1.25, 1.5, 2.0 };
    const double current = (double) getWidth() / MirrorPanel::baseWidth;

    double next = steps[0];
    for (auto s : steps)
        if (s > current + 0.01) { next = s; break; }

    setSize (juce::roundToInt (MirrorPanel::baseWidth * next), juce::roundToInt (MirrorPanel::baseHeight * next));
}

void PadMirrorEditor::resized()
{
    const float scale = (float) getWidth() / (float) MirrorPanel::baseWidth;
    panel.setBounds (0, 0, MirrorPanel::baseWidth, MirrorPanel::baseHeight);
    panel.setTransform (juce::AffineTransform::scale (scale));
    panel.setScaleText (juce::String (juce::roundToInt (scale * 100.0f)) + "%");
    processor.apvts.state.setProperty (uiScaleProp, scale, nullptr);
}
