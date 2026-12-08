#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Sampler/SampleLibrary.h"
#include "Device/IDeviceSampleUploader.h"

namespace pm::ui
{
    /** Ustawienia wybranego pada: sampel, gain, pan, pitch, one-shot / gate, wyjście, charakter urządzenia,
        slot w urządzeniu (etap 2 - upload jeszcze nieaktywny). */
    class PadInspector : public juce::Component
    {
    public:
        PadInspector (SampleLibrary& library, IDeviceSampleUploader& uploader);

        std::function<void (int pad)> onLoadRequest;

        /** Wyjście, na które pad faktycznie trafi (fallback na main, gdy DAW wyłączył bus / multi-out off). */
        std::function<int (int assignedBus)> effectiveBus;

        void setPad (int pad);
        int getPad() const noexcept { return pad; }

        /** Odświeża kontrolki z ustawień (np. po wczytaniu stanu). */
        void refresh();

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        void setupSlider (juce::Slider& s, double min, double max, double step, bool bipolar);
        void setCharacter (int c);
        void setGate (bool gate);

        SampleLibrary& library;
        IDeviceSampleUploader& uploader;
        int pad = 0;

        juce::Label title, sampleName;
        juce::TextButton loadButton { "load" }, clearButton { "clear" };
        juce::Slider gain, pan, pitch, slot;
        juce::Label outHint, gainLabel, panLabel, pitchLabel, slotLabel, modeLabel, outLabel, charLabel;
        juce::TextButton oneShot { "one-shot" }, gate { "gate" };
        juce::ComboBox output, patternChannel;
        std::array<juce::TextButton, 4> character;
        juce::TextButton uploadButton { "upload" };
    };
}
