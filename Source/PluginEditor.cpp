#include "PluginEditor.h"
#include "UI/DeviceTools.h"
#include "UI/KitBrowser.h"
#include "Sampler/Kits.h"
#include "UI/FaderText.h"
#include "Core/OutputRouting.h"

using namespace pm::ui;

namespace
{
    const juce::Identifier uiScaleProp ("uiScale"), uiGroupProp ("uiGroup"), uiPadProp ("uiPad"), uiStartTabProp ("uiStartTab");

    juce::String letterOf (int group) { return juce::String::charToString ((juce::juce_wchar) pm::groupLetter (group)); }

    /** "C:\Users\x\AppData\Roaming\TKSounds\Kits" -> "appdata ... \Kits" (jak w makiecie). */
    juce::String shortFolder (const juce::File& f)
    {
        const auto path = f.getFullPathName();
        const auto docs = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getFullPathName();
        const auto appData = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getFullPathName();
        auto name = f.getFileName();
        if (name.length() > 14)
            name = name.fromLastOccurrenceOf (" ", false, false);   // "TKSounds PadMirror Backups" -> "Backups"
        const auto tail = "\\" + name;
        if (path.startsWithIgnoreCase (appData)) return "appdata ..." + tail;
        if (path.startsWithIgnoreCase (docs))    return "documents ..." + tail;
        return "... " + tail;
    }

    void setupBox (juce::ComboBox& box, const juce::StringArray& items, const juce::String& tip = {})
    {
        box.addItemList (items, 1);
        box.setTooltip (tip);
    }
}

//==================================================================================================
void GroupFader::setFromY (int y)
{
    const float top = (float) capHalf, bottom = (float) getHeight() - (float) capHalf;
    const int v = juce::jlimit (0, 127, juce::roundToInt ((bottom - (float) y) / (bottom - top) * 127.0f));
    if (v != value)
    {
        value = v;
        repaint();
        if (onChange)
            onChange (v);
    }
}

void GroupFader::paint (juce::Graphics& g)
{
    const auto& c = pm::ui::themeOf (*this);
    const auto r = getLocalBounds().toFloat();
    const float top = (float) capHalf, bottom = r.getHeight() - (float) capHalf;
    const auto track = juce::Rectangle<float> ((float) capOverhang, top, r.getWidth() - 2.0f * (float) capOverhang, bottom - top);
    auto yOf = [&] (double v) { return bottom - (float) (v / 127.0) * (bottom - top); };

    g.setColour (c.groove);
    g.fillRoundedRectangle (track, 6.0f);

    const bool off = value < 0;
    const float y = yOf (off ? neutral : (double) value);
    if (! off)
    {
        const float from = bipolar ? yOf (64.0) : bottom;
        const float y0 = juce::jmin (y, from), y1 = juce::jmax (y, from);
        if (y1 - y0 > 0.5f)
        {
            g.setColour (c.orange);
            g.fillRoundedRectangle (track.withY (y0).withHeight (y1 - y0), juce::jmin (6.0f, (y1 - y0) * 0.5f));
        }
    }

    const juce::Rectangle<float> cap (0.0f, y - (float) capHalf, r.getWidth(), 2.0f * (float) capHalf);
    g.setColour (off ? c.dark.withAlpha (0.35f) : c.dark);
    g.fillRoundedRectangle (cap, 4.0f);
}

//==================================================================================================
void SettingBox::paint (juce::Graphics& g)
{
    const auto& c = pm::ui::themeOf (*this);
    const auto r = getLocalBounds().toFloat();
    g.setColour (c.bodyLight);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (onClick != nullptr && isMouseOver() ? c.inkSoft : c.border);
    g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
    draw::text (g, text, r.reduced (11.0f, 0.0f), 12.0f, 400, c.ink);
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
    const auto& theme = buildTheme;

    addAndMakeVisible (display);
    grid.setLibrary (&library);
    addAndMakeVisible (grid);
    addAndMakeVisible (inspector);
    addAndMakeVisible (devicePanel);
    devicePanel.midiInText = [this] { return processor.getMidiInText(); };

    const juce::String model = pm::modelName (processor.getDeviceModel());
    inspector.setDeviceModelName (model);

    // --- gałki X / Y: gain i pitch wybranego pada ------------------------------------------------
    for (auto* s : { &fxX, &fxY })
    {
        s->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s->setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
        s->setMouseDragSensitivity (220);
        addAndMakeVisible (*s);
    }
    fxX.setRange (-48.0, 12.0, 0.1);
    fxX.setSkewFactorFromMidPoint (-6.0);
    fxX.setDoubleClickReturnValue (true, 0.0);
    fxY.setRange (-24.0, 24.0, 1.0);
    fxY.getProperties().set ("bipolar", true);
    fxY.setDoubleClickReturnValue (true, 0.0);
    fxX.setTooltip ("x: gain of the selected pad (double-click = 0 db)");
    fxY.setTooltip ("y: pitch of the selected pad in semitones (double-click = 0)");
    fxX.onValueChange = [this] { library.settings (selectedPad).gainDb = (float) fxX.getValue(); inspector.refresh(); repaint (192, 330, 262, 30); };
    fxY.onValueChange = [this] { library.settings (selectedPad).pitch = (float) fxY.getValue(); inspector.refresh(); repaint (192, 330, 262, 30); };

    // --- jeden fader grupy -----------------------------------------------------------------------
    fader.onChange = [this] (int v)
    {
        processor.setFader (grid.getGroup(), faderParam, v);
        faderSeen[(size_t) grid.getGroup()][(size_t) faderParam] = v;
        repaint (192, 660, 60, 70);
    };
    fader.onReset = [this]
    {
        processor.setFader (grid.getGroup(), faderParam, -1);
        faderSeen[(size_t) grid.getGroup()][(size_t) faderParam] = -1;
        repaint (192, 660, 60, 70);
    };
    fader.setTooltip ("group fader for the mirror sound (like FADER on the device; the device itself does not get it).\n"
                      "double-click = off (the pad's own setting). a pattern played from the daw moves it too.");
    addAndMakeVisible (fader);

    for (int param = 0; param < 12; ++param)
    {
        auto& c = faderChips[(size_t) param];
        c.setButtonText (pm::ui::faderName (param));
        c.setClickingTogglesState (false);
        c.getProperties().set ("fontPx", 11.0f);
        const bool mirrored = param != 2 && param != 5 && param != 11;     // tim / fx / mod: lustro ich nie gra
        if (! mirrored)
            c.getProperties().set ("kind", "dashed");
        c.setTooltip (mirrored ? "fader " + pm::ui::faderName (param) + " (cc " + juce::String (102 + param) + " on the group's channel)"
                               : "fader " + pm::ui::faderName (param) + ": recorded and sent as cc, no effect on the mirror sound");
        c.onClick = [this, param] { selectFaderParam (param, true); };
        addAndMakeVisible (c);
    }
    faderAutoButton.getProperties().set ("kind", "link");
    faderAutoButton.getProperties().set ("fontPx", 11.0f);
    faderAutoButton.setTooltip ("auto: the fader switches to the parameter a pattern (daw) is moving. click = fixed on this parameter");
    faderAuto = (bool) apvts.state.getProperty ("uiFaderAuto", true);
    faderAutoButton.onClick = [this]
    {
        faderAuto = ! faderAuto;
        processor.apvts.state.setProperty ("uiFaderAuto", faderAuto, nullptr);
        selectFaderParam (faderParam, false);
    };
    addAndMakeVisible (faderAutoButton);
    faderResetButton.getProperties().set ("fontPx", 11.0f);
    faderResetButton.setTooltip ("all faders of this group off (like cc 121)");
    faderResetButton.onClick = [this]
    {
        for (int prm = 0; prm < 12; ++prm)
            processor.setFader (grid.getGroup(), prm, -1);
        faderSeen[(size_t) grid.getGroup()].fill (-1);
        fader.setValue (-1);
        repaint();
    };
    addAndMakeVisible (faderResetButton);
    for (auto& grp : faderSeen)
        grp.fill (-1);

    // --- strony okna (pasek boczny) ---------------------------------------------------------------
    static const char* pageNames[numPages] = { "pads", "kits", "patterns", "device", "settings" };
    static const char* pageHints[numPages] = { "48 pads", "save / load", "ep <-> midi", "projects, backup", "midi, sync" };
    for (int i = 0; i < numPages; ++i)
    {
        auto& b = pageButtons[(size_t) i];
        b.setButtonText (pageNames[i]);
        b.setClickingTogglesState (false);
        b.getProperties().set ("kind", "tab");
        b.getProperties().set ("hint", pageHints[i]);
        b.onClick = [this, i] { setPage (i); };
        addAndMakeVisible (b);
    }
    kitsPage = std::make_unique<pm::ui::KitBrowser> (processor, [this] { return grid.getGroup(); },
                                                     [this] (const juce::StringArray& paths, int g) { return dropFilesOnGroup (paths, g); });
    patternsPage = std::make_unique<pm::ui::DeviceTools> (processor, pm::ui::DeviceTools::Page::patterns);
    devicePage = std::make_unique<pm::ui::DeviceTools> (processor, pm::ui::DeviceTools::Page::device, [this] { return selectedPad; });
    addChildComponent (*kitsPage);
    addChildComponent (*patternsPage);
    addChildComponent (*devicePage);

    // --- grupy -----------------------------------------------------------------------------------
    for (int g = 0; g < pm::numGroups; ++g)
    {
        const auto letter = letterOf (g);

        auto& gb = groupButtons[(size_t) g];
        gb.setButtonText (letter);
        gb.getProperties().set ("fontPx", 14.0f);
        gb.onClick = [this, g] { selectGroup (g); };
        gb.setTooltip ("group " + letter + juce::String::fromUTF8 (": notes ") + juce::String (36 + g * 12)
                       + "-" + juce::String (47 + g * 12));
        addAndMakeVisible (gb);

        auto& mb = muteButtons[(size_t) g];
        mb.setButtonText ("m");
        mb.getProperties().set ("fontPx", 11.0f);
        mb.setClickingTogglesState (true);
        mb.setTooltip ("mute " + letter + " (mirror)");
        addAndMakeVisible (mb);
        buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, mute (g), mb));

        auto& sb = soloButtons[(size_t) g];
        sb.setButtonText ("s");
        sb.getProperties().set ("fontPx", 11.0f);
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
        pad.onFilesDropped = [this] (int padIndex, const juce::StringArray& files)
        {
            showNotice (dropFilesOnGroup (files, pm::groupOfPad (padIndex)));
            selectPad (padIndex);
        };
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

    // --- stopka ----------------------------------------------------------------------------------
    clockToggle.setTooltip ("midi clock 24 ppqn + start/stop following the daw transport (port mode). paused automatically while the device sends its own clock (device leads)");
    monitorToggle.setTooltip ("mutes the mirror - only device control remains");
    multiOutToggle.setTooltip ("off: all pads on main");
    for (auto* t : { &clockToggle, &monitorToggle, &multiOutToggle })
    {
        t->getProperties().set ("kind", "square");
        addAndMakeVisible (*t);
    }
    buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, clockOn, clockToggle));
    buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, monitorDevice, monitorToggle));
    buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, multiOut, multiOutToggle));

    delay.getProperties().set ("label", "mirror delay ");
    level.getProperties().set ("label", "mirror level ");
    for (auto* s : { &delay, &level, &delayBox, &levelBox })
    {
        s->setSliderStyle (juce::Slider::LinearBar);
        s->setSliderSnapsToMousePosition (false);
        s->setDoubleClickReturnValue (true, 0.0);
        addAndMakeVisible (*s);
    }
    for (auto* s : { &delay, &level })
    {
        s->getProperties().set ("kind", "text");
        s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s->setMouseDragSensitivity (300);
    }
    for (auto* s : { &delayBox, &levelBox })
        s->setTextBoxStyle (juce::Slider::TextBoxLeft, false, 190, 32);
    delayAttachment = std::make_unique<SliderAttachment> (apvts, mirrorDelayMs, delay);
    levelAttachment = std::make_unique<SliderAttachment> (apvts, mirrorLevel, level);
    delayBoxAttachment = std::make_unique<SliderAttachment> (apvts, mirrorDelayMs, delayBox);
    levelBoxAttachment = std::make_unique<SliderAttachment> (apvts, mirrorLevel, levelBox);
    for (auto* s : { &delay, &delayBox })
    {
        s->textFromValueFunction = [] (double v) { return juce::String (v, 1) + " ms"; };
        s->setTooltip ("mirror delay relative to the device audio (compensation). drag, double-click = 0");
    }
    for (auto* s : { &level, &levelBox })
    {
        s->textFromValueFunction = [] (double v) { return juce::String (v, 1) + " db"; };
        s->setTooltip ("mirror level. drag, double-click = 0 db");
    }
    for (auto* s : { &delay, &level, &delayBox, &levelBox })
        s->updateText();
    for (auto* s : { &delay, &level })
        s->onValueChange = [this] { resized(); };

    // --- ustawienia ------------------------------------------------------------------------------
    for (int m = 0; m < pm::numDeviceModels; ++m)
        modelBox.addItem (juce::String (pm::modelLongName (m)).toLowerCase(), m + 1);
    modelBox.setTooltip ("device model: sysex for sample transfer and the look of the window.\n"
                         "ep-1320 uses the ep-133 settings - compatibility not confirmed.");
    comboAttachments.push_back (std::make_unique<ComboAttachment> (apvts, deviceModel, modelBox));

    setupBox (syncBox, { "off", "on" }, "experimental two-way sync with the device (sysex):\n"
                                         "- device -> plugin: every 2 s the pads of the active project appear in the mirror\n"
                                         "- plugin -> device: a file loaded onto a pad, a chop or a trim is sent to the same pad.\n"
                                         "turn off while using the browser sample tool.");
    comboAttachments.push_back (std::make_unique<ComboAttachment> (apvts, deviceSync, syncBox));
    setupBox (multiOutBox, { "off (all on main)", "on (" + juce::String (pm::numAuxOutputs) + " stereo outs)" });
    comboAttachments.push_back (std::make_unique<ComboAttachment> (apvts, multiOut, multiOutBox));
    setupBox (monitorBox, { "off", "on (mirror muted)" });
    comboAttachments.push_back (std::make_unique<ComboAttachment> (apvts, monitorDevice, monitorBox));
    setupBox (clockBox, { "off", "on" }, clockToggle.getTooltip());
    comboAttachments.push_back (std::make_unique<ComboAttachment> (apvts, clockOn, clockBox));

    setupBox (sizeBox, { "75%", "100%", "125%", "150%", "200%" }, "window size (or drag the corner)");
    sizeBox.onChange = [this]
    {
        static constexpr double scales[] = { 0.75, 1.0, 1.25, 1.5, 2.0 };
        const int i = sizeBox.getSelectedItemIndex();
        if (i >= 0 && onScaleChosen)
            onScaleChosen (scales[i]);
    };
    setupBox (startTabBox, { "last used", "pads", "kits", "patterns", "device", "settings" }, "tab shown when the window opens");
    startTabBox.setSelectedId ((int) apvts.state.getProperty (uiStartTabProp, -1) + 2, juce::dontSendNotification);
    startTabBox.onChange = [this] { processor.apvts.state.setProperty (uiStartTabProp, startTabBox.getSelectedId() - 2, nullptr); };

    knobSendInfo.setText ("after 0.4 s of quiet");
    knobSendInfo.setTooltip ("gain / pitch / pan changed in the window go to the same pad on the device once the value settles");
    whilePlayingInfo.setText ("pause, send after stop");
    whilePlayingInfo.setTooltip ("from play to stop the plugin does not talk to the device (sysex), so the pattern plays clean");
    slotsInfo.setText (juce::String (pm::firstUploadSlot) + "-" + juce::String (pm::lastUploadSlot));
    slotsInfo.setTooltip ("free slots in this range get the samples sent from the plugin");
    epLeadsInfo.setText ("turn plugin clock off");
    epLeadsInfo.setTooltip ("when the device sends its own clock, the plugin clock switches off (otherwise the device resets while saving a pattern)");
    tempoSourceInfo.setText ("daw");
    kitsFolderBox.setText (shortFolder (pm::kit::getKitsFolder()));
    kitsFolderBox.setTooltip (pm::kit::getKitsFolder().getFullPathName() + "\nclick = show in explorer");
    kitsFolderBox.onClick = [] { auto f = pm::kit::getKitsFolder(); f.createDirectory(); f.revealToUser(); };
    backupFolderBox.setText (shortFolder (PadMirrorProcessor::getBackupFolder()));
    backupFolderBox.setTooltip (PadMirrorProcessor::getBackupFolder().getFullPathName() + "\nclick = show in explorer");
    backupFolderBox.onClick = [] { auto f = PadMirrorProcessor::getBackupFolder(); f.createDirectory(); f.revealToUser(); };
    samplesFolderInfo.setText ("last used folder");
    static const char* themeNames[] = { "ep-133 grey", "ep-40 cream", "ep-1320 sand" };
    themeInfo.setText (themeNames[juce::jlimit (0, 2, processor.getDeviceModel())]);
    themeInfo.setTooltip ("follows the device model");
    helpBox.setText ("? button, tooltips on");
    helpBox.onClick = [this] { help.setVisible (true); help.toFront (false); };

    // --- nagłówek --------------------------------------------------------------------------------
    for (auto* b : { &scaleButton, &helpButton })
    {
        b->getProperties().set ("kind", "header");
        b->getProperties().set ("radius", 6.0f);
        addAndMakeVisible (*b);
    }
    scaleButton.onClick = [this] { if (onScaleButton) onScaleButton(); };
    scaleButton.setTooltip ("window size");
    helpButton.setTooltip ("help");
    helpButton.onClick = [this] { help.setVisible (! help.isVisible()); help.toFront (false); };

    for (auto* c : std::initializer_list<juce::Component*> { &modelBox, &syncBox, &multiOutBox, &monitorBox, &clockBox, &sizeBox,
                                                             &startTabBox, &knobSendInfo, &whilePlayingInfo, &slotsInfo, &epLeadsInfo,
                                                             &tempoSourceInfo, &kitsFolderBox, &backupFolderBox, &samplesFolderInfo,
                                                             &themeInfo, &helpBox })
        addChildComponent (*c);

    addChildComponent (help);
    addChildComponent (picker);
    juce::ignoreUnused (theme);

    // stan okna
    selectGroup ((int) apvts.state.getProperty (uiGroupProp, 0));
    selectPad ((int) apvts.state.getProperty (uiPadProp, 0));
    selectFaderParam (juce::jlimit (0, 11, (int) apvts.state.getProperty ("uiFaderParam", 3)), false);
    const int startTab = (int) apvts.state.getProperty (uiStartTabProp, -1);
    setPage (juce::jlimit (0, numPages - 1, startTab >= 0 ? startTab : (int) apvts.state.getProperty ("uiPage", 0)));

    for (int i = 0; i < pm::numPads; ++i)
        lastHits[(size_t) i] = processor.getPadHitCount (i);
    lastDeviceHits = processor.getDeviceHitCount();

    library.addChangeListener (this);
    updatePads();
    updateDisplay();
    updateFooter();
    startTimerHz (30);
}

MirrorPanel::~MirrorPanel()
{
    library.removeChangeListener (this);
}

void MirrorPanel::setScaleText (const juce::String& text)
{
    scaleButton.setButtonText (text);
    const int idx = juce::StringArray { "75%", "100%", "125%", "150%", "200%" }.indexOf (text);
    if (idx >= 0)
        sizeBox.setSelectedItemIndex (idx, juce::dontSendNotification);
    else
        sizeBox.setText (text, juce::dontSendNotification);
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
    faderResetButton.setButtonText ("reset group " + letterOf (group) + " faders");
    syncFader();
    repaint();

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

    // wyświetlacz jak w makiecie: pad + nuta + kanał / sampel / tempo i transport / fader
    juce::StringArray lines;
    lines.add (("pad " + letterOf (pm::groupOfPad (pad)) + "." + pm::padLabel (pm::indexInGroup (pad))).paddedRight (' ', 11)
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

    const float epBpm = processor.getUploader().getProjectBpm();
    juce::String tempo = "bpm " + juce::String (processor.getHostBpm(), 1) + (processor.isHostPlaying() ? " > play" : " # stop");
    if (epBpm > 0.0f && std::abs (epBpm - (float) processor.getHostBpm()) > 0.05f)
        tempo = "bpm " + juce::String (processor.getHostBpm(), 1) + " ep " + juce::String (epBpm, 1) + (processor.isHostPlaying() ? " >" : " #");
    lines.add (tempo);

    auto value = pm::ui::faderText (faderParam, fader.getValue()).replace (" khz", "k").replace (" hz", "").replace (" ", "");
    lines.add ("fdr " + pm::ui::faderName (faderParam).paddedRight (' ', 5) + value.paddedRight (' ', 6) + (faderAuto ? "auto" : ""));
    display.setLines (lines);

    // nagłówek: model / projekt / tempo / sync
    const auto st = processor.getBridge().getStatus();
    std::vector<PillPart> parts;
    const auto& c = themeOf (*this);
    juce::Colour dot = c.faint;
    juce::String dev;
    if (mode == pm::param::bridgeOff)        dev = "midi off";
    else if (mode == pm::param::bridgeHost)  { dev = "via daw"; dot = c.goodDot; }
    else switch (st.state)
    {
        case pm::MidiBridge::State::connected: dev = juce::String (pm::modelLongName (processor.getDeviceModel())).toLowerCase(); dot = c.goodDot; break;
        case pm::MidiBridge::State::busy:      dev = "port busy"; dot = c.orange; break;
        case pm::MidiBridge::State::missing:   dev = "not found"; dot = c.orange; break;
        case pm::MidiBridge::State::off:       dev = "mirror only"; break;
    }
    parts.push_back ({ dev, c.panel });
    const int project = processor.getUploader().getProjectNumber();
    if (project > 0 && processor.isSyncOn())
        parts.push_back ({ "P" + juce::String (project).paddedLeft ('0', 2), c.panel });
    parts.push_back ({ juce::String (processor.getHostBpm(), 1) + " bpm", c.panel });
    parts.push_back (processor.isSyncOn() ? PillPart { "sync on", c.orangeLight } : PillPart { "sync off", c.border });

    bool changed = dot != pillDot || parts.size() != pill.size();
    for (size_t i = 0; ! changed && i < parts.size(); ++i)
        changed = parts[i].text != pill[i].text || parts[i].colour != pill[i].colour;
    if (changed)
    {
        pill = std::move (parts);
        pillDot = dot;
        repaint (500, 0, 650, headerHeight);
    }

    // pasek boczny: urządzenie, port, ostatni komunikat z urządzenia
    juce::StringArray side;
    side.add ("device");
    side.add (mode == pm::param::bridgeOff ? juce::String ("midi off")
              : mode == pm::param::bridgeHost ? juce::String ("via daw (host)")
              : processor.getBridge().getSelectedName().isNotEmpty() ? processor.getBridge().getSelectedName() : juce::String ("not found"));
    const auto inLines = processor.getMidiInLines();
    side.add (inLines.isEmpty() ? juce::String ("in: -") : "in: " + inLines[inLines.size() - 1].fromFirstOccurrenceOf ("in: ", false, false));
    if (side != sideLines)
    {
        sideLines = side;
        repaint (0, 680, sideWidth, 64);
    }
}

void MirrorPanel::updateFooter()
{
    const auto& c = themeOf (*this);
    const auto st = processor.getUploader().getStatus();
    juce::String sync;
    juce::Colour colour = c.inkSoft;
    if (notice.isNotEmpty() && juce::Time::getMillisecondCounter() < noticeUntilMs)
        sync = notice;
    else if (processor.doesDeviceLeadClock() && ! clockToggle.getToggleState())
        sync = "clock off: the device sends its own clock";
    else if (processor.isSyncOn())
    {
        sync = st.syncText.isNotEmpty() ? "sync: " + st.syncText.fromFirstOccurrenceOf ("sync: ", false, false) : juce::String ("sync: on");
        colour = st.syncError ? c.orangeInk : c.good;
    }
    else
        sync = "sync off";

    const auto voices = "voices " + juce::String (processor.getActiveVoices()) + " / " + juce::String (PadMirrorProcessor::maxVoices);
    if (sync != footerSync || colour != footerSyncColour || voices != footerVoices)
    {
        footerSync = sync;
        footerSyncColour = colour;
        footerVoices = voices;
        repaint (680, baseHeight - footerHeight, baseWidth - 680, footerHeight);
    }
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
    syncFader();

    if (tick % 3 == 0)
    {
        syncKnobs();    // zmiany z inspektora pada
        inspector.refreshUpload();
        updateDisplay();
        updateFooter();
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
    const double g = fxX.getValue(), pt = fxY.getValue();
    if (! fxX.isMouseButtonDown())
        fxX.setValue (s.gainDb.load(), juce::dontSendNotification);
    if (! fxY.isMouseButtonDown())
        fxY.setValue (s.pitch.load(), juce::dontSendNotification);
    if (g != fxX.getValue() || pt != fxY.getValue())
        repaint (192, 330, 262, 30);
}

void MirrorPanel::selectFaderParam (int param, bool fromUser)
{
    juce::ignoreUnused (fromUser);
    faderParam = juce::jlimit (0, 11, param);
    processor.apvts.state.setProperty ("uiFaderParam", faderParam, nullptr);
    for (int i = 0; i < 12; ++i)
        faderChips[(size_t) i].setToggleState (i == faderParam, juce::dontSendNotification);
    fader.neutral = pm::ui::faderNeutral (faderParam);
    fader.bipolar = pm::ui::faderBipolar (faderParam);
    fader.repaint();

    // "auto" zaraz za nazwą parametru (26 px / 600), jak w makiecie
    faderAutoButton.setButtonText (faderAuto ? "auto" : "fixed");
    if (faderAuto) faderAutoButton.getProperties().remove ("textColour");
    else           faderAutoButton.getProperties().set ("textColour", themeOf (*this).faint.toString());
    const float nameW = textWidth (font (26.0f, 600), pm::ui::faderName (faderParam).toUpperCase());
    faderAutoButton.setBounds ((int) std::round (256.0f + nameW + 8.0f), 410, 48, 24);
    faderAutoButton.repaint();

    syncFader();
    repaint();
}

void MirrorPanel::syncFader()
{
    const int g = grid.getGroup();
    // auto: parametr, który zmienił się bez ruchu w oknie (pattern z DAW-a, CC) - fader przełącza się na niego
    int changed = -1;
    for (int p = 0; p < 12; ++p)
    {
        const int v = processor.getFader (g, p);
        auto& seen = faderSeen[(size_t) g][(size_t) p];
        if (v != seen)
        {
            if (v >= 0 && ! (p == faderParam && fader.isDragging()))
                changed = p;
            seen = v;
        }
    }
    if (faderAuto && changed >= 0 && changed != faderParam && ! fader.isDragging())
        selectFaderParam (changed, false);

    if (! fader.isDragging())
    {
        const int v = processor.getFader (g, faderParam);
        if (v != fader.getValue())
        {
            fader.setValue (v);
            repaint (192, 660, 60, 70);
        }
    }
}

void MirrorPanel::setPage (int newPage)
{
    page = juce::jlimit (0, numPages - 1, newPage);
    processor.apvts.state.setProperty ("uiPage", page, nullptr);
    for (int p = 0; p < numPages; ++p)
    {
        pageButtons[(size_t) p].setToggleState (p == page, juce::dontSendNotification);
        if (p != page)
            for (auto* c : pageComponents (p))
                c->setVisible (false);
    }
    for (auto* c : pageComponents (page))
        c->setVisible (true);
    if (page == pagePatterns || page == pageDevice)
        processor.getUploader().requestProjectRead();     // świeże patterny przy wejściu na zakładkę
    repaint();
}

std::vector<juce::Component*> MirrorPanel::pageComponents (int p)
{
    std::vector<juce::Component*> list;
    switch (p)
    {
        case pagePads:
            list = { &display, &fxX, &fxY, &fader, &faderAutoButton, &faderResetButton, &grid, &inspector };
            for (auto& c : faderChips) list.push_back (&c);
            for (auto& b : groupButtons) list.push_back (&b);
            for (auto& b : muteButtons) list.push_back (&b);
            for (auto& b : soloButtons) list.push_back (&b);
            break;
        case pageKits:     list = { kitsPage.get() }; break;
        case pagePatterns: list = { patternsPage.get() }; break;
        case pageDevice:   list = { devicePage.get() }; break;
        case pageSettings:
            list = { &devicePanel, &modelBox, &syncBox, &knobSendInfo, &whilePlayingInfo, &slotsInfo, &delayBox, &levelBox,
                     &multiOutBox, &monitorBox, &clockBox, &epLeadsInfo, &tempoSourceInfo, &kitsFolderBox, &backupFolderBox,
                     &samplesFolderInfo, &sizeBox, &themeInfo, &startTabBox, &helpBox };
            break;
        default: break;
    }
    return list;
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

//==================================================================================================
void MirrorPanel::paint (juce::Graphics& g)
{
    const auto& c = pm::ui::themeOf (*this);
    g.fillAll (c.body);
    paintHeader (g);
    paintSidebar (g);
    paintFooter (g);
    if (page == pagePads)
        paintPads (g);
    else if (page == pageSettings)
        paintSettings (g);
}

void MirrorPanel::paintHeader (juce::Graphics& g)
{
    const auto& c = pm::ui::themeOf (*this);
    g.setColour (c.panel);
    g.fillRect (0, 0, baseWidth, headerHeight);
    g.setColour (c.bodyDark);
    g.fillRect (0, headerHeight - 1, baseWidth, 1);

    // "padmirror" 20 px / 600 (odstęp liter -0,5 px) + "tksounds" 12 px
    auto logo = font (20.0f, 600);
    logo.setExtraKerningFactor (-0.025f);
    g.setFont (logo);
    g.setColour (c.ink);
    g.drawText ("padmirror", juce::Rectangle<float> (20.0f, 11.5f, 140.0f, 32.0f), juce::Justification::centredLeft, false);
    const float logoW = textWidth (logo, "padmirror");
    draw::text (g, "tksounds", { 20.0f + logoW + 16.0f, 20.0f, 100.0f, 15.0f }, 12.0f, 400, c.inkSoft);

    // stan: ciemny pasek z kropką i polami rozdzielonymi "|", prawą krawędzią 16 px przed "?"
    const auto f = font (12.0f);
    const float sepW = textWidth (f, "|"), gap = 10.0f;
    float w = 12.0f + 8.0f + gap + 12.0f;
    for (size_t i = 0; i < pill.size(); ++i)
        w += textWidth (f, pill[i].text) + (i > 0 ? sepW + 2.0f * gap : 0.0f);
    const float right = (float) helpButton.getX() - 16.0f;
    const juce::Rectangle<float> box (right - w, 14.0f, w, 27.0f);
    g.setColour (c.dark);
    g.fillRoundedRectangle (box, 6.0f);
    g.setColour (pillDot);
    g.fillEllipse (box.getX() + 12.0f, 23.5f, 8.0f, 8.0f);
    float x = box.getX() + 12.0f + 8.0f + gap;
    for (size_t i = 0; i < pill.size(); ++i)
    {
        if (i > 0)
        {
            draw::text (g, "|", { x, 20.0f, sepW, 15.0f }, 12.0f, 400, c.border);
            x += sepW + gap;
        }
        const float tw = textWidth (f, pill[i].text);
        draw::text (g, pill[i].text, { x, 20.0f, tw + 2.0f, 15.0f }, 12.0f, 400, pill[i].colour);
        x += tw + gap;
    }
}

void MirrorPanel::paintSidebar (juce::Graphics& g)
{
    const auto& c = pm::ui::themeOf (*this);
    const int h = baseHeight - headerHeight - footerHeight;
    g.setColour (c.side);
    g.fillRect (0, headerHeight, sideWidth, h);
    g.setColour (c.bodyDark);
    g.fillRect (sideWidth - 1, headerHeight, 1, h);

    // urządzenie, port, ostatni komunikat z urządzenia (11 px, wiersze co 16)
    for (int i = 0; i < sideLines.size(); ++i)
        draw::text (g, sideLines[i], { 12.0f, 688.0f + (float) i * 16.0f, 147.0f, 16.0f }, 11.0f, 400, c.inkSoft);
}

void MirrorPanel::paintFooter (juce::Graphics& g)
{
    const auto& c = pm::ui::themeOf (*this);
    const int y = baseHeight - footerHeight;
    g.setColour (c.panel);
    g.fillRect (0, y, baseWidth, footerHeight);
    g.setColour (c.bodyDark);
    g.fillRect (0, y, baseWidth, 1);

    const auto f = font (12.0f);
    const float syncW = textWidth (f, footerSync);
    draw::text (g, footerSync, { (float) baseWidth - 20.0f - syncW - 2.0f, 769.0f, syncW + 2.0f, 15.0f }, 12.0f, 400, footerSyncColour,
                juce::Justification::centredRight);
    const float voicesW = textWidth (f, footerVoices);
    const float voicesRight = (float) baseWidth - 20.0f - syncW - 22.0f;
    draw::text (g, footerVoices, { voicesRight - voicesW - 2.0f, 769.0f, voicesW + 2.0f, 15.0f }, 12.0f, 400, c.inkSoft,
                juce::Justification::centredRight);
}

void MirrorPanel::paintPads (juce::Graphics& g)
{
    const auto& c = pm::ui::themeOf (*this);

    // karta X / Y
    draw::card (g, { 192.0f, 205.0f, 262.0f, 160.0f }, c.panel);
    draw::text (g, "pad gain / pitch", { 206.0f, 217.0f, 160.0f, 15.0f }, 12.0f, 400, c.inkSoft);
    draw::text (g, "x / y", { 380.0f, 217.0f, 60.0f, 15.0f }, 12.0f, 400, c.inkSoft, juce::Justification::centredRight);
    const double gain = fxX.getValue();
    const int st = juce::roundToInt (fxY.getValue());
    draw::text (g, "gain " + juce::String (gain > 0.04 ? "+" : "") + juce::String (gain, 1) + " db", { 206.0f, 338.0f, 117.0f, 15.0f },
                12.0f, 400, c.ink, juce::Justification::centred);
    draw::text (g, "pitch " + juce::String (st > 0 ? "+" : "") + juce::String (st) + " st", { 323.0f, 338.0f, 117.0f, 15.0f },
                12.0f, 400, c.ink, juce::Justification::centred);

    // karta fadera
    draw::card (g, { 192.0f, 381.0f, 262.0f, 351.0f }, c.panel);
    draw::text (g, "fader", { 206.0f, 395.0f, 36.0f, 15.0f }, 12.0f, 400, c.inkSoft, juce::Justification::centred);
    draw::wrapped (g, pm::ui::faderText (faderParam, fader.getValue()), { 206.0f, 674.0f, 40.0f, 44.0f }, 13.0f, 600, c.ink, 22.0f);
    draw::text (g, pm::ui::faderName (faderParam).toUpperCase(), { 256.0f, 395.0f, 120.0f, 40.0f }, 26.0f, 600, c.ink);
    draw::wrapped (g, faderAuto ? "follows the parameter that moves in the pattern; click one to pick it"
                                : "stays on this parameter; click auto to follow the pattern again",
                   { 256.0f, 443.0f, 184.0f, 45.0f }, 11.0f, 400, c.inkSoft, 15.0f);

    // grupa: opis obok przycisków
    const int grp = grid.getGroup();
    draw::wrapped (g, "group " + letterOf (grp) + juce::String::fromUTF8 (" · 12 pads · notes ") + juce::String (36 + grp * 12) + "-"
                      + juce::String (47 + grp * 12) + "\ndrop a folder to fill",
                   { 740.5f, 82.5f, 209.0f, 51.0f }, 12.0f, 400, c.inkSoft, 17.0f);
}

void MirrorPanel::paintSettings (juce::Graphics& g)
{
    const auto& c = pm::ui::themeOf (*this);
    struct Card { const char* title; int col, row; std::array<const char*, 4> labels; };
    static const Card cards[] =
    {
        { "midi",    0, 0, { "midi out", "channel", "port", "device model" } },
        { "sync",    1, 0, { "sync with ep", "send knob changes", "while playing", "upload slots" } },
        { "mirror",  2, 0, { "mirror delay", "mirror level", "multi-out", "monitor device" } },
        { "clock",   0, 1, { "plugin clock", "when ep leads", "tempo source", nullptr } },
        { "folders", 1, 1, { "kits", "backups", "samples", nullptr } },
        { "window",  2, 1, { "size", "theme", "start tab", "help" } },
    };
    const float cardW = (contentW - 40.0f) / 3.0f;
    for (auto& card : cards)
    {
        const float x = (float) contentX + (float) card.col * (cardW + 20.0f), y = (float) contentY + (float) card.row * 255.0f;
        draw::card (g, { x, y, cardW, 235.0f }, c.panel);
        draw::text (g, card.title, { x + 16.0f, y + 16.0f, cardW - 32.0f, 27.0f }, 16.0f, 600, c.ink);
        for (int i = 0; i < 4; ++i)
            if (card.labels[(size_t) i] != nullptr)
                draw::wrapped (g, card.labels[(size_t) i], { x + 16.0f, y + 55.0f + (float) i * 44.0f, 110.0f, 32.0f }, 12.0f, 400,
                               c.inkSoft, 15.0f, juce::Justification::centredLeft);
    }
}

void MirrorPanel::resized()
{
    helpButton.setBounds (1157, 12, 33, 32);
    scaleButton.setBounds (1206, 12, 54, 32);
    const juce::Rectangle<int> main (sideWidth, headerHeight, baseWidth - sideWidth, baseHeight - headerHeight - footerHeight);
    help.setBounds (main);
    picker.setBounds (main);

    for (int i = 0; i < numPages; ++i)
        pageButtons[(size_t) i].setBounds (12, 72 + i * 48, 147, 44);

    // --- pads: lewa kolumna 192..454 ---
    display.setBounds (192, 76, 262, 113);
    fxX.setBounds (216, 238, 97, 97);
    fxY.setBounds (333, 238, 97, 97);
    fader.setBounds (206 - GroupFader::capOverhang, 418 - GroupFader::capHalf, 36 + 2 * GroupFader::capOverhang, 248 + 2 * GroupFader::capHalf);
    for (int i = 0; i < 12; ++i)
        faderChips[(size_t) i].setBounds (256 + (i % 3) * 63, 496 + (i / 3) * 33, 58, 28);
    faderResetButton.setBounds (256, 631, 184, 28);

    // --- pads: środek 474..950 ---
    for (int g = 0; g < pm::numGroups; ++g)
    {
        const int x = juce::roundToInt (474.0f + (float) g * 64.1f);
        groupButtons[(size_t) g].setBounds (x, 76, 58, 36);
        muteButtons[(size_t) g].setBounds (x, 116, 27, 24);
        soloButtons[(size_t) g].setBounds (x + 31, 116, 27, 24);
    }
    grid.setBounds (474 - PadGrid::outline, 150 - PadGrid::outline, 476 + 2 * PadGrid::outline, 582 + 2 * PadGrid::outline);

    // --- pads: panel pada 970..1260 ---
    inspector.setBounds (970, 76, 290, 656);

    // --- strony z narzędziami ---
    const juce::Rectangle<int> content (contentX, contentY, contentW, contentH);
    kitsPage->setBounds (content);
    patternsPage->setBounds (content);
    devicePage->setBounds (content);

    // --- settings: 3 x 2 karty, wiersze co 44 px, pole od 136 px ---
    const float cardW = (contentW - 40.0f) / 3.0f;
    auto row = [&] (int col, int cardRow, int i)
    {
        const float x = (float) contentX + (float) col * (cardW + 20.0f);
        const float y = (float) contentY + (float) cardRow * 255.0f + 55.0f + (float) i * 44.0f;
        return juce::Rectangle<float> (x + 136.0f, y, cardW - 152.0f, 32.0f).toNearestInt();
    };
    {
        const auto r0 = row (0, 0, 0);
        devicePanel.setBounds (r0.getX() - 120, r0.getY(), r0.getWidth() + 120, 3 * 44 - 12);
    }
    modelBox.setBounds (row (0, 0, 3));
    syncBox.setBounds (row (1, 0, 0));
    knobSendInfo.setBounds (row (1, 0, 1));
    whilePlayingInfo.setBounds (row (1, 0, 2));
    slotsInfo.setBounds (row (1, 0, 3));
    delayBox.setBounds (row (2, 0, 0));
    levelBox.setBounds (row (2, 0, 1));
    multiOutBox.setBounds (row (2, 0, 2));
    monitorBox.setBounds (row (2, 0, 3));
    clockBox.setBounds (row (0, 1, 0));
    epLeadsInfo.setBounds (row (0, 1, 1));
    tempoSourceInfo.setBounds (row (0, 1, 2));
    kitsFolderBox.setBounds (row (1, 1, 0));
    backupFolderBox.setBounds (row (1, 1, 1));
    samplesFolderInfo.setBounds (row (1, 1, 2));
    sizeBox.setBounds (row (2, 1, 0));
    themeInfo.setBounds (row (2, 1, 1));
    startTabBox.setBounds (row (2, 1, 2));
    helpBox.setBounds (row (2, 1, 3));

    // --- stopka: przełączniki i wartości co 22 px ---
    const auto f = font (12.0f);
    int x = 20;
    for (juce::Component* comp : std::initializer_list<juce::Component*> { &clockToggle, &multiOutToggle, &monitorToggle, &delay, &level })
    {
        int w = 0;
        if (auto* t = dynamic_cast<juce::ToggleButton*> (comp))
            w = 16 + (int) std::ceil (textWidth (f, t->getButtonText()));
        else if (auto* s = dynamic_cast<juce::Slider*> (comp))
            w = (int) std::ceil (textWidth (f, s->getProperties()["label"].toString() + s->getTextFromValue (s->getValue()))) + 8;
        comp->setBounds (x, 766, w, 20);
        x += w + 22;
    }
}

//==================================================================================================
PadMirrorEditor::PadMirrorEditor (PadMirrorProcessor& p)
    : AudioProcessorEditor (p), processor (p)
{
    buildPanel();
    startTimer (250);

    // zrzuty z przykładowymi samplami (PADMIRROR_UI_DEMO=<folder kitu>): tylko bez połączonego urządzenia
    const auto demo = juce::SystemStats::getEnvironmentVariable ("PADMIRROR_UI_DEMO", {});
    if (demo.isNotEmpty() && processor.getBridge().getStatus().state != pm::MidiBridge::State::connected)
    {
        if (auto* syncParam = processor.apvts.getParameter (pm::param::deviceSync))   // nic nie idzie do urządzenia
            syncParam->setValueNotifyingHost (0.0f);
        const auto kit = pm::kit::loadKit (juce::File (demo));
        for (auto& e : kit.pads)
            if (! kit.allGroups)
                processor.getLibrary().loadFile (pm::padFromGroupIndex (0, e.index), e.file);
    }

    const auto shots = juce::SystemStats::getEnvironmentVariable ("PADMIRROR_UI_SHOTS", {});
    const int shotsDelay = juce::jmax (1500, juce::SystemStats::getEnvironmentVariable ("PADMIRROR_UI_SHOTS_DELAY", "1500").getIntValue());
    if (shots.isNotEmpty() && shotsDelay > 1500)
        processor.getUploader().requestLibraryScan();     // zrzut z odczytaną biblioteką urządzenia (sync włączony)
    if (shots.isNotEmpty())
        juce::Timer::callAfterDelay (shotsDelay, [safe = juce::Component::SafePointer<PadMirrorEditor> (this), shots]
        {
            if (safe != nullptr && safe->panel != nullptr)
                safe->panel->saveShots (juce::File (shots));
        });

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
    panel->onScaleChosen = [this] (double s) { setSize (juce::roundToInt (MirrorPanel::baseWidth * s), juce::roundToInt (MirrorPanel::baseHeight * s)); };
    addAndMakeVisible (*panel);
    panel->sendLookAndFeelChange();     // dzieci tworzone przed podpięciem do edytora: pola tekstowe suwaków w motywie okna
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

void MirrorPanel::showNotice (const juce::String& text)
{
    notice = text;
    noticeUntilMs = juce::Time::getMillisecondCounter() + 6000;
}

juce::String MirrorPanel::dropFilesOnGroup (const juce::StringArray& paths, int group)
{
    // urządzenie ma 4 x 12 padów: folder zaczyna od grupy upuszczenia i może zająć kolejne grupy (do D);
    // za dużo sampli = okno wyboru z checkboxami, mniej niż miejsca = tylko uwaga w wyniku
    const auto files = pm::kit::collectAudioFiles (paths);
    if (files.isEmpty())
        return "no audio files found";

    const int capacity = PadMirrorProcessor::groupCapacity (group);
    if (files.size() <= capacity)
        return processor.loadFileList (files, group);

    const auto letter = juce::String::charToString ((juce::juce_wchar) pm::groupLetter (group));
    picker.show (files, capacity, "groups " + letter + (group < pm::numGroups - 1 ? "-d" : juce::String()), [this, group] (const juce::Array<juce::File>& chosen)
    {
        showNotice (processor.loadFileList (chosen, group));
    });
    return "too many samples (" + juce::String (files.size()) + ", room for " + juce::String (capacity) + "): choose them in the window";
}

void MirrorPanel::saveShots (const juce::File& folder)
{
    folder.createDirectory();
    static const char* names[numPages] = { "pads", "kits", "patterns", "device", "settings" };
    const int previous = page;
    for (int p = 0; p < numPages; ++p)
    {
        setPage (p);
        const auto image = createComponentSnapshot (getLocalBounds(), true, 2.0f);
        juce::FileOutputStream out (folder.getChildFile (juce::String ("padmirror_") + names[p] + ".png"));
        if (out.openedOk())
        {
            out.setPosition (0);
            out.truncate();
            juce::PNGImageFormat().writeImageToStream (image, out);
        }
    }
    setPage (previous);
}
