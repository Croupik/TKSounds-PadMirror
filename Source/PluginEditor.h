#pragma once

#include "PluginProcessor.h"
#include "UI/MirrorLookAndFeel.h"
#include "UI/PixelDisplay.h"
#include "UI/PadGrid.h"
#include "UI/PadInspector.h"
#include "UI/DevicePanel.h"
#include "UI/HelpOverlay.h"

/** Cały panel w rozmiarze bazowym; edytor skaluje go transformacją (100 / 125 / 150 / 200 % albo dowolnie,
    przeciągając róg) - wszystko jest wektorowe, więc ostre w każdej skali. */
class MirrorPanel : public juce::Component,
                    private juce::Timer,
                    private juce::ChangeListener
{
public:
    static constexpr int baseWidth = 1000;
    static constexpr int baseHeight = 640;

    explicit MirrorPanel (PadMirrorProcessor&);
    ~MirrorPanel() override;

    std::function<void()> onScaleButton;
    void setScaleText (const juce::String& text) { scaleButton.setButtonText (text); }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    void selectPad (int pad);
    void selectGroup (int group);
    void updatePads();
    void updateDisplay();
    void chooseFile (int pad);
    void showPadMenu (int pad);
    void syncKnobs();
    void updateKnobLabels();

    PadMirrorProcessor& processor;
    pm::SampleLibrary& library;

    pm::ui::PixelDisplay display;
    pm::ui::PadGrid grid;
    pm::ui::PadInspector inspector;
    pm::ui::DevicePanel devicePanel;

    juce::Slider fxX, fxY;              // gain / pitch wybranego pada (nie są parametrami hosta)
    juce::Label fxXLabel, fxYLabel;

    std::array<juce::TextButton, pm::numGroups> groupButtons;
    std::array<juce::TextButton, pm::numGroups> muteButtons, soloButtons;
    std::vector<std::unique_ptr<ButtonAttachment>> buttonAttachments;

    juce::ToggleButton clockToggle { "clock" }, monitorToggle { "monitor device" }, multiOutToggle { "multi-out" },
                       syncToggle { "sync with device" };
    juce::Label syncStatus;
    juce::TextButton syncTempoButton { "sync tempo" };
    juce::Slider delay, level;
    juce::Label delayLabel, levelLabel;
    std::unique_ptr<SliderAttachment> delayAttachment, levelAttachment;

    juce::TextButton scaleButton { "100%" }, helpButton { "?" }, toolsButton { "device tools" };
    juce::Component::SafePointer<juce::CallOutBox> toolsBox;
    juce::ComboBox modelBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modelAttachment;
    pm::ui::HelpOverlay help;

    std::unique_ptr<juce::FileChooser> chooser;
    std::array<uint32_t, pm::numPads> lastHits {};
    int selectedPad = 0;
    int lastHitPad = -1;
    int tick = 0;
    uint32_t lastDeviceHits = 0;
    int lastDeviceGroup = -1;

    JUCE_DECLARE_NON_COPYABLE (MirrorPanel)
};

class PadMirrorEditor : public juce::AudioProcessorEditor,
                        private juce::Timer
{
public:
    explicit PadMirrorEditor (PadMirrorProcessor&);
    ~PadMirrorEditor() override;

    void resized() override;

private:
    void cycleScale();
    void timerCallback() override;

    /** Buduje panel od nowa w motywie wybranego modelu urządzenia (zmiana modelu = nowy wygląd okna). */
    void buildPanel();

    PadMirrorProcessor& processor;
    std::unique_ptr<pm::ui::MirrorLookAndFeel> lookAndFeel;
    juce::TooltipWindow tooltips { this, 600 };
    std::unique_ptr<MirrorPanel> panel;
    int builtModel = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PadMirrorEditor)
};
