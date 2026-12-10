#include "PluginEditor.h"
#include "UI/DeviceTools.h"

using namespace pm::ui;

namespace
{
    void styleSliderText (juce::Slider& s)
    {
        s.setColour (juce::Slider::textBoxTextColourId, buildTheme.ink);
        s.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    }

    const juce::Identifier uiScaleProp ("uiScale"), uiGroupProp ("uiGroup"), uiPadProp ("uiPad");

    void printLabel (juce::Label& l, const juce::String& text, juce::Justification j = juce::Justification::centredLeft)
    {
        l.setText (text, juce::dontSendNotification);
        l.setFont (mono (11.5f));
        l.setColour (juce::Label::textColourId, buildTheme.inkSoft);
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

    // model urządzenia: mapa nut i SysEx (EP-40 ma inny bajt produktu) + wygląd okna
    const juce::String model = pm::modelName (processor.getDeviceModel());
    for (int m = 0; m < pm::numDeviceModels; ++m)
        modelBox.addItem (juce::String (pm::modelLongName (m)).toLowerCase(), m + 1);
    modelBox.setTooltip ("device model: sysex for sample transfer and the look of the window.\n"
                         "ep-1320 uses the ep-133 settings - compatibility not confirmed.");
    addAndMakeVisible (modelBox);
    modelAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, deviceModel, modelBox);
    syncToggle.setButtonText ("sync with " + model);
    inspector.setDeviceModelName (model);

    // --- duże pokrętła: gain i pitch wybranego pada ------------------------------------------------
    for (auto* s : { &fxX, &fxY })
    {
        s->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s->setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
        s->getProperties().set ("fx", true);
        s->setMouseDragSensitivity (220);
        addAndMakeVisible (*s);
    }
    fxX.setRange (-48.0, 12.0, 0.1);
    fxX.setSkewFactorFromMidPoint (-6.0);
    fxX.setDoubleClickReturnValue (true, 0.0);
    fxY.setRange (-24.0, 24.0, 1.0);
    fxY.getProperties().set ("bipolar", true);
    fxY.setDoubleClickReturnValue (true, 0.0);
    fxX.setTooltip (juce::String::fromUTF8 ("gain of the selected pad (double-click = 0 db)"));
    fxY.setTooltip (juce::String::fromUTF8 ("pitch of the selected pad in semitones (double-click = 0)"));
    fxX.onValueChange = [this] { library.settings (selectedPad).gainDb = (float) fxX.getValue(); inspector.refresh(); updateKnobLabels(); };
    fxY.onValueChange = [this] { library.settings (selectedPad).pitch = (float) fxY.getValue(); inspector.refresh(); updateKnobLabels(); };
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
        gb.setTooltip ("group " + letter + juce::String::fromUTF8 (": notes ") + juce::String (36 + g * 12)
                       + "-" + juce::String (47 + g * 12));
        addAndMakeVisible (gb);

        auto& mb = muteButtons[(size_t) g];
        mb.setButtonText ("m");
        mb.setClickingTogglesState (true);
        mb.setTooltip ("mute " + letter + " (mirror)");
        addAndMakeVisible (mb);
        buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, mute (g), mb));

        auto& sb = soloButtons[(size_t) g];
        sb.setButtonText ("s");
        sb.setClickingTogglesState (true);
        sb.setTooltip ("solo " + letter + " (mirror)");
        addAndMakeVisible (sb);
        buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, solo (g), sb));
    }

    // --- pady ------------------------------------------------------------------------------------
    for (auto& pad : grid.getPads())
    {
        pad.onSelect = [this] (int padIndex) { selectPad (padIndex); };
        pad.onPress = [this] (int padIndex, bool down) { processor.sendUiNote (pm::noteForPad (padIndex), down); };
        pad.onFileDropped = [this] (int padIndex, const juce::File& f) { library.loadFile (padIndex, f); selectPad (padIndex); };
        // podwójne kliknięcie padu nic nie robi (decyzja użytkownika 2026-12-10: otwieranie pliku przeszkadzało przy graniu)
        pad.onMenu = [this] (int padIndex) { showPadMenu (padIndex); };
    }

    inspector.onLoadRequest = [this] (int pad) { chooseFile (pad); };
    inspector.onUploadRequest = [this] (int pad) { processor.uploadPadToDevice (pad); inspector.refreshUpload(); };
    inspector.onTrimEdited = [this] (int pad) { processor.trimEditedOnPad (pad); };
    inspector.onChopRequest = [this] (int pad, bool hits, int count) { return processor.chopPad (pad, hits, count); };
    inspector.effectiveBus = [this] (int assigned)
    {
        const bool multi = processor.apvts.getRawParameterValue (pm::param::multiOut)->load() > 0.5f;
        return multi ? pm::resolveOutputBus (assigned, processor.getEnabledBuses()) : pm::mainBus;
    };

    // --- pasek globalny --------------------------------------------------------------------------
    clockToggle.setTooltip (juce::String::fromUTF8 ("midi clock 24 ppqn + start/stop following the DAW transport (port mode). paused automatically while the device sends its own clock (device leads)"));
    monitorToggle.setTooltip (juce::String::fromUTF8 ("mutes the mirror - only device control remains"));
    multiOutToggle.setTooltip (juce::String::fromUTF8 ("off: all pads on main"));
    syncToggle.setTooltip (juce::String::fromUTF8 ("experimental two-way sync with the device (sysex), both directions with one switch:\n"
                                                   "- device -> plugin: every 2 s the pads of the active project appear in the mirror\n"
                                                   "  (sound, gain / pitch / pan / gate, start / end trim)\n"
                                                   "- plugin -> device: a file loaded onto a pad, a chop or a trim is sent to the same pad;\n"
                                                   "  a cleared pad becomes empty on the device too (the sound stays in the device library).\n"
                                                   "turn off while using the browser sample tool."));
    for (auto* t : { &clockToggle, &monitorToggle, &multiOutToggle, &syncToggle })
        addAndMakeVisible (*t);
    printLabel (syncStatus, {});
    syncStatus.setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (syncStatus);
    buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, deviceSync, syncToggle));
    syncTempoButton.setTooltip ("sends the daw tempo to the device and reads the device tempo back (needs sync; reads and writes the whole project file, so only on click)");
    syncTempoButton.onClick = [this] { processor.syncTempoNow(); };
    addAndMakeVisible (syncTempoButton);

    buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, clockOn, clockToggle));
    buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, monitorDevice, monitorToggle));
    buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, multiOut, multiOutToggle));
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
    delay.setTooltip (juce::String::fromUTF8 ("mirror delay relative to the device audio (compensation)"));
    printLabel (delayLabel, "mirror delay");
    printLabel (levelLabel, "mirror level");
    addAndMakeVisible (delayLabel);
    addAndMakeVisible (levelLabel);

    scaleButton.onClick = [this] { if (onScaleButton) onScaleButton(); };
    scaleButton.setTooltip ("window size");
    addAndMakeVisible (scaleButton);

    helpButton.setTooltip ("help");
    helpButton.onClick = [this] { help.setVisible (! help.isVisible()); help.toFront (false); };
    addAndMakeVisible (helpButton);

    toolsButton.setTooltip ("device projects, patterns -> midi, midi -> patterns, backup (sysex, needs sync)");
    toolsButton.onClick = [this]
    {
        auto content = std::make_unique<pm::ui::DeviceTools> (processor);
        content->setLookAndFeel (&getLookAndFeel());
        if (auto* old = toolsBox.getComponent())
            delete old;
        auto& box = juce::CallOutBox::launchAsynchronously (std::move (content), toolsButton.getScreenBounds(), nullptr);
        box.setLookAndFeel (&getLookAndFeel());
        toolsBox = &box;
    };
    addAndMakeVisible (toolsButton);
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
    if (auto* box = toolsBox.getComponent())    // okno narzędzi korzysta z procesora i wyglądu tego panelu
        delete box;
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
    syncKnobs();

    for (auto& p : grid.getPads())
        p.setSelected (p.getPad() == selectedPad);

    updateDisplay();
}

void MirrorPanel::updatePads()
{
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
        p.setContent (c, info.name, bus);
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
    // tempo aktywnego projektu w urządzeniu (SysEx, odczytywane przy włączonym sync): w tej samej linii co tempo DAW-a
    const float epBpm = processor.getUploader().getProjectBpm();
    if (epBpm > 0.0f)
        lines.add ("bpm " + juce::String (processor.getHostBpm(), 1).paddedLeft (' ', 5)
                   + " ep " + juce::String (epBpm, 1).paddedLeft (' ', 5)
                   + (processor.isHostPlaying() ? " >" : " #"));
    else
        lines.add ("bpm " + juce::String (processor.getHostBpm(), 1).paddedLeft (' ', 5)
                   + (processor.isHostPlaying() ? " > play" : " # stop")
                   + (clockOn && processor.getClock().isClockRunning() ? " clk" : ""));

    const auto st = processor.getBridge().getStatus();
    juce::String dev;
    if (mode == pm::param::bridgeOff)          dev = "dev: midi off";
    else if (mode == pm::param::bridgeHost)    dev = "dev: via host";
    else switch (st.state)
    {
        case pm::MidiBridge::State::connected:
        {
            const auto devInfo = processor.getUploader().getDeviceInfo().toLowerCase();   // np. "ep-133 os 2.6.1" (sync)
            dev = devInfo.isNotEmpty() ? "dev: " + devInfo : juce::String ("dev: connected");
            break;
        }
        case pm::MidiBridge::State::busy:      dev = "~dev: port busy!"; break;
        case pm::MidiBridge::State::missing:   dev = "~dev: not found"; break;
        case pm::MidiBridge::State::off:       dev = "dev: -- mirror only"; break;
    }
    lines.add (dev);

    display.setLines (lines);
}

void MirrorPanel::timerCallback()
{
    const auto& colours = pm::ui::themeOf (*this);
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
            // pad naciśnięty na urządzeniu = wybrany w oknie (inspektor), gdy DAW nie gra (wtedy grają patterny)
            if (! processor.isHostPlaying() && pad != selectedPad)
            {
                if (g != grid.getGroup())
                    selectGroup (g);
                selectPad (pad);
            }
        }
    }

    for (auto& p : grid.getPads())
        p.advanceFlash (0.09f);

    if (tick % 3 == 0)
    {
        syncKnobs();    // zmiany z inspektora pada
        inspector.refreshUpload();
        const auto st = processor.getUploader().getStatus();
        syncStatus.setText (syncToggle.getToggleState() ? st.syncText : juce::String(), juce::dontSendNotification);
        syncTempoButton.setEnabled (syncToggle.getToggleState());
        // Urządzenie prowadzi (samo wysyła zegar): clock pluginu wyłączamy na stałe - przy włączonym urządzenie
        // resetowało się przy zapisie nagrywanego patternu (test użytkownika 2026-12-10, mimo wstrzymanego zegara).
        // (robi to procesor, zob. checkDeviceClock)
        if (processor.doesDeviceLeadClock() && ! clockToggle.getToggleState() && ! syncToggle.getToggleState())
            syncStatus.setText ("clock off: the device sends its own clock", juce::dontSendNotification);
        syncStatus.setColour (juce::Label::textColourId, st.syncError ? colours.orange : colours.inkSoft);
        updateDisplay();
    }

    if (tick % 10 == 0)
        devicePanel.update();

    if (tick % 15 == 0)
    {
        updatePads();
        inspector.refresh();
    }
}

void MirrorPanel::syncKnobs()
{
    const auto& s = library.settings (selectedPad);
    if (! fxX.isMouseButtonDown())
        fxX.setValue (s.gainDb.load(), juce::dontSendNotification);
    if (! fxY.isMouseButtonDown())
        fxY.setValue (s.pitch.load(), juce::dontSendNotification);
    updateKnobLabels();
}

void MirrorPanel::updateKnobLabels()
{
    const double gain = fxX.getValue(), pitch = fxY.getValue();
    fxXLabel.setText ("gain  " + juce::String (gain > 0.0 ? "+" : "") + juce::String (gain, 1) + " db", juce::dontSendNotification);
    const int st = juce::roundToInt (pitch);
    fxYLabel.setText ("pitch  " + juce::String (st > 0 ? "+" : "") + juce::String (st) + " st", juce::dontSendNotification);
}

void MirrorPanel::chooseFile (int pad)
{
    chooser = std::make_unique<juce::FileChooser> ("sample for pad", juce::File(), "*.wav;*.aif;*.aiff;*.flac");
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
    const bool loaded = library.getPadInfo (pad).state == pm::SampleLibrary::PadState::loaded;
    m.addItem (2, "clear", library.getPadInfo (pad).state != pm::SampleLibrary::PadState::empty);
    m.addSeparator();
    const juce::String model = pm::modelName (processor.getDeviceModel());
    m.addItem (3, "send to " + model + " (exp.)", loaded);
    m.addItem (4, "send all loaded pads to " + model + " (exp.)");

    m.showMenuAsync (juce::PopupMenu::Options(), [this, pad] (int result)
    {
        if (result == 1)
            chooseFile (pad);
        else if (result == 2)
            library.clearPad (pad);
        else if (result == 3)
            processor.uploadPadToDevice (pad);
        else if (result == 4)
            for (int p = 0; p < pm::numPads; ++p)
                processor.uploadPadToDevice (p);
    });
}

void MirrorPanel::paint (juce::Graphics& g)
{
    const auto& colours = pm::ui::themeOf (*this);
    g.fillAll (colours.body);

    // nagłówek: nazwa jak nadruk
    g.setColour (colours.ink);
    g.setFont (mono (20.0f, true));
    g.drawText ("padmirror", 24, 10, 200, 26, juce::Justification::centredLeft);
    g.setColour (colours.inkSoft);
    g.setFont (mono (11.5f));
    g.drawText ("tksounds  /  midi control + sample mirror", 152, 12, 410, 24, juce::Justification::centredLeft);   // do przycisku device tools (x 572)

    // linie podziału
    g.setColour (colours.bodyDark);
    g.fillRect (24, 46, baseWidth - 48, 1);
    g.fillRect (24, 522, baseWidth - 48, 1);
    g.fillRect (686, 56, 1, 456);
    g.fillRect (330, 56, 1, 456);

    // drobne nadruki sekcji
    g.setColour (colours.inkSoft);
    g.setFont (mono (11.0f));
    g.drawText ("pad gain / pitch", 24, 192, 200, 14, juce::Justification::centredLeft);
    g.drawText ("group", 24, 396, 100, 14, juce::Justification::centredLeft);
    g.drawText ("mute / solo", 24, 452, 160, 14, juce::Justification::centredLeft);
    g.drawText ("device", 700, 52, 100, 14, juce::Justification::centredLeft);
    g.drawText ("pad", 700, 186, 100, 14, juce::Justification::centredLeft);
}

void MirrorPanel::resized()
{
    scaleButton.setBounds (baseWidth - 24 - 64, 12, 64, 24);
    helpButton.setBounds (baseWidth - 24 - 64 - 34, 12, 26, 24);
    toolsButton.setBounds (baseWidth - 24 - 64 - 34 - 8 - 180 - 8 - 110, 12, 110, 24);
    modelBox.setBounds (baseWidth - 24 - 64 - 34 - 8 - 180, 12, 180, 24);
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
    inspector.setBounds (700, 196, 276, 324);

    clockToggle.setBounds (24, 536, 90, 26);
    multiOutToggle.setBounds (124, 536, 110, 26);
    monitorToggle.setBounds (244, 536, 160, 26);
    syncToggle.setBounds (414, 536, 160, 26);
    syncTempoButton.setBounds (580, 536, 96, 26);
    syncStatus.setBounds (684, 536, 292, 26);

    delayLabel.setBounds (24, 580, 100, 28);
    delay.setBounds (124, 580, 330, 28);
    levelLabel.setBounds (490, 580, 100, 28);
    level.setBounds (590, 580, 330, 28);
}

//==================================================================================================
PadMirrorEditor::PadMirrorEditor (PadMirrorProcessor& p)
    : AudioProcessorEditor (p), processor (p)
{
    buildPanel();
    startTimer (250);

    const double scale = juce::jlimit (0.75, 2.5, (double) processor.apvts.state.getProperty (uiScaleProp, 1.0));

    setResizable (true, true);
    setResizeLimits ((int) (MirrorPanel::baseWidth * 0.75), (int) (MirrorPanel::baseHeight * 0.75),
                     (int) (MirrorPanel::baseWidth * 2.5), (int) (MirrorPanel::baseHeight * 2.5));
    getConstrainer()->setFixedAspectRatio ((double) MirrorPanel::baseWidth / MirrorPanel::baseHeight);
    setSize (juce::roundToInt (MirrorPanel::baseWidth * scale), juce::roundToInt (MirrorPanel::baseHeight * scale));
}

PadMirrorEditor::~PadMirrorEditor()
{
    panel.reset();
    setLookAndFeel (nullptr);
}

void PadMirrorEditor::buildPanel()
{
    builtModel = processor.getDeviceModel();

    // kolejność: stary panel znika przed swoim LookAndFeel; nowy motyw obowiązuje w konstruktorach
    panel.reset();
    const auto theme = pm::ui::Theme::forModel (builtModel);
    pm::ui::buildTheme = theme;
    auto newLookAndFeel = std::make_unique<pm::ui::MirrorLookAndFeel> (theme);
    setLookAndFeel (newLookAndFeel.get());
    lookAndFeel = std::move (newLookAndFeel);

    panel = std::make_unique<MirrorPanel> (processor);
    panel->onScaleButton = [this] { cycleScale(); };
    addAndMakeVisible (*panel);
    if (getWidth() > 0)
        resized();
    repaint();
}

void PadMirrorEditor::timerCallback()
{
    if (processor.getDeviceModel() != builtModel)
        buildPanel();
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
    if (panel == nullptr)
        return;
    panel->setBounds (0, 0, MirrorPanel::baseWidth, MirrorPanel::baseHeight);
    panel->setTransform (juce::AffineTransform::scale (scale));
    panel->setScaleText (juce::String (juce::roundToInt (scale * 100.0f)) + "%");
    processor.apvts.state.setProperty (uiScaleProp, scale, nullptr);
}
