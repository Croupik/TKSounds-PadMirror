#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Device/EpPatternIO.h"

class PadMirrorProcessor;

namespace pm::ui
{
    /** Zakładki "patterns" i "device" (układ 1:1 z makietą). patterns: patterny i utwór aktywnego projektu jako MIDI
        (przeciąganie do DAW-a), plik MIDI -> nowe patterny na urządzeniu. device: projekty P1..P9, kopia zapasowa,
        sloty sampli wysłanych z pluginu, informacje o urządzeniu, tempo, podgląd MIDI z urządzenia.
        Dane z ostatniego odczytu projektu (sync). */
    class DeviceTools : public juce::Component,
                        public juce::FileDragAndDropTarget,
                        private juce::Timer
    {
    public:
        enum class Page { patterns, device };
        DeviceTools (PadMirrorProcessor& processor, Page page, std::function<int()> selectedPad = nullptr);
        ~DeviceTools() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;

        bool isInterestedInFileDrag (const juce::StringArray& files) override;
        void fileDragEnter (const juce::StringArray&, int, int) override { dropHover = true; repaint(); }
        void fileDragExit (const juce::StringArray&) override            { dropHover = false; repaint(); }
        void filesDropped (const juce::StringArray& files, int x, int y) override;

        static constexpr int rowHeight = 44, rowStep = 54;

        // dla listy wierszy
        int numRows() const { return (int) view.patterns.size(); }
        juce::File fileForRow (int row);
        juce::File songFile();

    private:
        class Rows;
        void timerCallback() override;
        void visibilityChanged() override;
        void refresh();
        void sendMidi (const juce::File& file);
        void paintPatterns (juce::Graphics&);
        void paintDevice (juce::Graphics&);
        juce::String songText() const;
        void updateBackupInfo();
        void showRestoreMenu();
        void confirmRestore (const juce::File& folder, int project);   // project 0 = wszystkie z kopii
        std::unique_ptr<juce::AlertWindow> restoreWindow;

        PadMirrorProcessor& processor;
        Page page;
        pm::ep::ProjectView view;
        int tarVersion = -1;
        int songScenes = 0;
        int projectNumber = 0;
        juce::String readTime;
        juce::String lastMidi, backupInfo;
        bool songDragged = false;

        std::array<juce::TextButton, 9> projectButtons;
        std::unique_ptr<Rows> rows;
        std::unique_ptr<class DeviceLibrary> sampleLibrary;   // zakładka device
        juce::Viewport viewport;
        juce::TextButton readButton { "read from device" },
                         backupProjects { "back up all projects" }, backupAll { "back up + samples" },
                         openBackups { "open backup folder" }, syncTempo { "sync tempo" }, leadState { "daw leads" },
                         restoreButton { "restore..." };
        std::unique_ptr<juce::FileChooser> chooser;
        juce::Rectangle<int> dropArea, songArea;
        bool dropHover = false;
    };
}
