#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include "Core/PadMap.h"

namespace pm::ui
{
    /** Jeden pad: duży kwadrat, błyska pomarańczowo przy nucie, konturem przy przeciąganiu pliku. */
    class PadComponent : public juce::Component,
                         public juce::FileDragAndDropTarget
    {
    public:
        enum class Content { empty, loading, loaded, missing, error };

        std::function<void (int pad)> onSelect;
        std::function<void (int pad, bool down)> onPress;
        std::function<void (int pad, const juce::File&)> onFileDropped;
        std::function<void (int pad)> onMenu;
        std::function<void (int pad)> onDoubleClick;

        void setPad (int newPad);
        int getPad() const noexcept { return pad; }

        void setContent (Content c, const juce::String& sampleName, int outputBus, int deviceSlot, bool keysPad);
        void setSelected (bool shouldBeSelected);
        void trigger();                    // błysk
        bool advanceFlash (float amount);  // zwraca true, jeśli trzeba przerysować

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;

        bool isInterestedInFileDrag (const juce::StringArray& files) override;
        void fileDragEnter (const juce::StringArray&, int, int) override;
        void fileDragExit (const juce::StringArray&) override;
        void filesDropped (const juce::StringArray& files, int, int) override;

    private:
        int pad = 0;
        Content content = Content::empty;
        juce::String name;
        int bus = 0, slot = 0;
        bool keys = false, selected = false, dragOver = false, pressed = false;
        float flash = 0.0f;
    };

    /** Siatka 3 x 4 jednej grupy (układ klawiatury numerycznej). */
    class PadGrid : public juce::Component
    {
    public:
        PadGrid();

        void setGroup (int group);
        int getGroup() const noexcept { return group; }

        PadComponent* findPad (int pad);
        std::array<PadComponent, padsPerGroup>& getPads() noexcept { return pads; }

        void resized() override;

    private:
        std::array<PadComponent, padsPerGroup> pads;   // indeks = indeks w grupie
        int group = 0;
    };
}
