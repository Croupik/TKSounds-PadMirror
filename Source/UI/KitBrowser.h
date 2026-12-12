#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include "Sampler/Kits.h"

class PadMirrorProcessor;

namespace pm::ui
{
    /** Zakładka "kits" (układ 1:1 z makietą): lista zapisanych kitów z wyszukiwarką, podgląd 12 padów kitu
        (klik = odsłuch, klik w grający = stop), wczytanie kitu do grupy, zapis grupy / całego zestawu jako kit,
        folder sampli -> grupa. Grupa = grupa wybrana na zakładce pads. */
    class KitBrowser : public juce::Component,
                       public juce::FileDragAndDropTarget,
                       private juce::Timer
    {
    public:
        using DropFiles = std::function<juce::String (const juce::StringArray& paths, int group)>;
        KitBrowser (PadMirrorProcessor& processor, std::function<int()> currentGroup, DropFiles dropFiles);
        ~KitBrowser() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;

        bool isInterestedInFileDrag (const juce::StringArray& files) override;
        void fileDragEnter (const juce::StringArray&, int, int) override { dropHover = true; repaint(); }
        void fileDragExit (const juce::StringArray&) override            { dropHover = false; repaint(); }
        void filesDropped (const juce::StringArray& files, int x, int y) override;

        static constexpr int rowHeight = 40, rowStep = 50;

    private:
        class List;
        void timerCallback() override;
        void rescan (const juce::File& select = {});
        void applyFilter();
        void selectKit (int index);
        void setStatus (const juce::String& text);
        int group() const;
        juce::Rectangle<int> cellBounds (int indexInGroup) const;
        void updateButtons();
        int shownPad (int cell) const { return shown.allGroups ? viewGroup * pm::padsPerGroup + cell : cell; }

        PadMirrorProcessor& processor;
        std::function<int()> currentGroup;
        DropFiles dropFiles;          // folder -> grupa przez okno pluginu (za dużo sampli = wybór)

        juce::Array<juce::File> kits;
        juce::Array<bool> kitAll;     // kit całego zestawu (4 grupy)
        juce::Array<int> kitSamples;  // liczba sampli kitu
        juce::Array<int> visible;     // indeksy kitów po filtrze wyszukiwarki
        int viewGroup = 0;            // podgląd kitu całego zestawu: która grupa
        int selected = -1;
        pm::kit::Kit shown;
        int previewCell = -1;
        int lastGroup = -1;
        juce::String statusText;

        juce::TextEditor search, nameEditor;
        std::unique_ptr<List> list;
        juce::Viewport viewport;
        juce::TextButton loadButton, saveButton, folderButton, openButton { "open kits folder" };
        juce::ToggleButton wholeSet { "all 4 groups" };
        std::array<juce::TextButton, 4> viewButtons;
        std::unique_ptr<juce::FileChooser> chooser;
        juce::Rectangle<int> gridArea, dropArea;
        bool dropHover = false;
    };
}
