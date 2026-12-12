#pragma once

#include "PluginProcessor.h"
#include "UI/MirrorLookAndFeel.h"
#include "UI/PixelDisplay.h"
#include "UI/PadGrid.h"
#include "UI/PadInspector.h"
#include "UI/DevicePanel.h"
#include "UI/HelpOverlay.h"
#include "UI/SamplePicker.h"

namespace pm::ui { class KitBrowser; class DeviceTools; }

/** Fader grupy (jak FADER urządzenia): pionowy tor 0..127, -1 = wyłączony; dwuklik = wyłącz. Wygląd jak w makiecie:
    szary tor 36 px, pomarańczowe wypełnienie od dołu (od środka dla ptc / pan / tune), ciemna gałka 48 x 18. */
class GroupFader : public juce::Component, public juce::SettableTooltipClient
{
public:
    void setValue (int v) { if (v != value) { value = v; repaint(); } }
    int getValue() const noexcept { return value; }
    bool isDragging() const noexcept { return dragging; }
    std::function<void (int)> onChange;
    std::function<void()> onReset;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { dragging = true; setFromY (e.y); }
    void mouseDrag (const juce::MouseEvent& e) override { setFromY (e.y); }
    void mouseUp (const juce::MouseEvent&) override { dragging = false; }
    void mouseDoubleClick (const juce::MouseEvent&) override { value = -1; repaint(); if (onReset) onReset(); }
    double neutral = 127.0;   // położenie rysowane, gdy wyłączony
    bool bipolar = false;     // ptc / pan / tune: pasek od środka
    static constexpr int capOverhang = 6, capHalf = 9;
private:
    void setFromY (int y);
    int value = -1;
    bool dragging = false;
};

/** Pole ustawienia jak w makiecie (jasne pole z obwódką, tekst 12 px); z onClick = klikalne (np. pokaż folder). */
class SettingBox : public juce::Component, public juce::SettableTooltipClient
{
public:
    void setText (const juce::String& t) { if (t != text) { text = t; repaint(); } }
    std::function<void()> onClick;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (onClick && e.mouseWasClicked()) onClick(); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
private:
    juce::String text;
};

/** Cały panel w rozmiarze bazowym; edytor skaluje go transformacją (100 / 125 / 150 / 200 % albo dowolnie,
    przeciągając róg) - wszystko jest wektorowe, więc ostre w każdej skali. Układ 1:1 z makietą
    "PadMirror app redesign" (nagłówek 56, pasek boczny 172, stopka 48, treść od 192 / 76). */
class MirrorPanel : public juce::Component,
                    private juce::Timer,
                    private juce::ChangeListener
{
public:
    static constexpr int baseWidth = 1280;
    static constexpr int baseHeight = 800;
    static constexpr int headerHeight = 56, sideWidth = 172, footerHeight = 48;
    static constexpr int contentX = 192, contentY = 76, contentW = 1068, contentH = 656;
    enum Page { pagePads = 0, pageKits, pagePatterns, pageDevice, pageSettings, numPages };

    explicit MirrorPanel (PadMirrorProcessor&);
    ~MirrorPanel() override;

    std::function<void()> onScaleButton;
    std::function<void (double)> onScaleChosen;
    void setScaleText (const juce::String& text);
    /** Zrzuty każdej zakładki do folderu (PADMIRROR_UI_SHOTS - dokumentacja / sprawdzanie wyglądu). */
    void saveShots (const juce::File& folder);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    void selectPad (int pad);
    void selectGroup (int group);
    void updatePads();
    void updateDisplay();
    void updateFooter();
    void chooseFile (int pad);
    void showPadMenu (int pad);
    void syncKnobs();
    void paintHeader (juce::Graphics&);
    void paintSidebar (juce::Graphics&);
    void paintFooter (juce::Graphics&);
    void paintPads (juce::Graphics&);
    void paintSettings (juce::Graphics&);

    PadMirrorProcessor& processor;
    pm::SampleLibrary& library;

    pm::ui::PixelDisplay display;
    pm::ui::PadGrid grid;
    pm::ui::PadInspector inspector;
    pm::ui::DevicePanel devicePanel;

    juce::Slider fxX, fxY;              // gain / pitch wybranego pada (nie są parametrami hosta)

    // jeden fader grupy: parametr wybierany siatką jak FADER + pad urządzenia albo sam (auto = ten, który zmienia pattern)
    GroupFader fader;
    std::array<juce::TextButton, 12> faderChips;
    juce::TextButton faderAutoButton { "auto" }, faderResetButton { "reset group faders" };
    int faderParam = 3;
    bool faderAuto = true;
    std::array<std::array<int, 12>, 4> faderSeen {};
    void selectFaderParam (int param, bool fromUser);
    void syncFader();

    // strony okna
    int page = pagePads;
    std::array<juce::TextButton, numPages> pageButtons;
    std::unique_ptr<pm::ui::KitBrowser> kitsPage;
    std::unique_ptr<pm::ui::DeviceTools> patternsPage, devicePage;
    void setPage (int newPage);
    std::vector<juce::Component*> pageComponents (int p);

    // nagłówek / pasek boczny / stopka (rysowane)
    struct PillPart { juce::String text; juce::Colour colour; };
    std::vector<PillPart> pill;
    juce::Colour pillDot;
    juce::StringArray sideLines;
    juce::String footerVoices, footerSync;
    juce::Colour footerSyncColour;

    std::array<juce::TextButton, pm::numGroups> groupButtons;
    std::array<juce::TextButton, pm::numGroups> muteButtons, soloButtons;
    std::vector<std::unique_ptr<ButtonAttachment>> buttonAttachments;

    juce::ToggleButton clockToggle { "clock (ep)" }, monitorToggle { "monitor device" }, multiOutToggle { "multi-out" };
    juce::Slider delay, level;                // stopka: tekst "mirror delay 0.0 ms", przeciąganie zmienia
    juce::Slider delayBox, levelBox;          // ustawienia: to samo w polu
    std::unique_ptr<SliderAttachment> delayAttachment, levelAttachment, delayBoxAttachment, levelBoxAttachment;

    // ustawienia: pola jak w makiecie
    juce::ComboBox modelBox, syncBox, multiOutBox, monitorBox, clockBox, sizeBox, startTabBox;
    std::vector<std::unique_ptr<ComboAttachment>> comboAttachments;
    SettingBox knobSendInfo, whilePlayingInfo, slotsInfo, epLeadsInfo, tempoSourceInfo, kitsFolderBox, backupFolderBox,
               samplesFolderInfo, themeInfo, helpBox;

    juce::TextButton scaleButton { "100%" }, helpButton { "?" };
    juce::String notice;              // krótki komunikat (folder -> grupa) w miejscu statusu sync
    juce::uint32 noticeUntilMs = 0;
    pm::ui::HelpOverlay help;
    pm::ui::SamplePicker picker;      // za dużo sampli w upuszczonym folderze: wybór
    /** Pliki / foldery na grupę i dalsze grupy; za dużo sampli = okno wyboru. Tekst wyniku (albo prośba o wybór). */
    juce::String dropFilesOnGroup (const juce::StringArray& paths, int group);
    void showNotice (const juce::String& text);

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
