#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Device/EpPatternIO.h"

class PadMirrorProcessor;

namespace pm::ui
{
    /** Okno "device tools": projekty P1..P9, patterny i utwór jako MIDI (przeciąganie do DAW-a),
        plik MIDI -> nowe patterny na urządzeniu, kopia zapasowa. Dane z ostatniego odczytu projektu (sync). */
    class DeviceTools : public juce::Component,
                        public juce::FileDragAndDropTarget,
                        private juce::Timer
    {
    public:
        explicit DeviceTools (PadMirrorProcessor& processor);
        ~DeviceTools() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        bool isInterestedInFileDrag (const juce::StringArray& files) override;
        void fileDragEnter (const juce::StringArray&, int, int) override { dropHover = true; repaint(); }
        void fileDragExit (const juce::StringArray&) override            { dropHover = false; repaint(); }
        void filesDropped (const juce::StringArray& files, int x, int y) override;

        static constexpr int rowHeight = 22;

    private:
        void timerCallback() override;
        void refresh();
        void sendMidi (const juce::File& file);

    public:
        // dla listy wierszy
        int numRows() const;
        juce::String rowText (int row) const;
        juce::File fileForRow (int row);

    private:
        class Rows;
        PadMirrorProcessor& processor;
        pm::ep::ProjectView view;
        int tarVersion = -1;
        int songScenes = 0;

        juce::Label title, status, hint;
        std::array<juce::TextButton, 9> projectButtons;
        std::unique_ptr<Rows> rows;
        juce::Viewport viewport;
        juce::TextButton saveAll { "save all as midi" }, sendClip { "midi file -> new pattern..." },
                         backupProjects { "backup projects" }, backupAll { "backup + samples" };
        std::unique_ptr<juce::FileChooser> chooser;
        bool dropHover = false;
    };
}
