#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Sampler/SampleLibrary.h"
#include "Device/DeviceLink.h"
#include "TrimView.h"

namespace pm::ui
{
    /** Ustawienia wybranego pada: sampel, gain, pan, pitch, one-shot / gate, wyjście, charakter urządzenia,
        wgranie sampla do urządzenia (eksperymentalne). */
    class PadInspector : public juce::Component
    {
    public:
        PadInspector (SampleLibrary& library, DeviceLink& uploader);

        /** Kliknięcie "send to ep-133" (procesor kolejkuje upload). */
        std::function<void (int pad)> onUploadRequest;

        /** Stan uploadu (wołane z timera okna). */
        void refreshUpload();

        std::function<void (int pad)> onLoadRequest;

        /** Trim changed by the user (drag / double-click on the waveform). */
        std::function<void (int pad)> onTrimEdited;

        /** Chop menu choice: slices of the pad's sample onto this and the following pads. Returns a result text. */
        std::function<juce::String (int pad, bool transients, int count)> onChopRequest;

        /** Wyjście, na które pad faktycznie trafi (fallback na main, gdy DAW wyłączył bus / multi-out off). */
        std::function<int (int assignedBus)> effectiveBus;

        void setPad (int pad);
        void setDeviceModelName (const juce::String& name) { uploadButton.setButtonText ("send to " + name); }
        int getPad() const noexcept { return pad; }

        /** Odświeża kontrolki z ustawień (np. po wczytaniu stanu). */
        void refresh();

        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        void resized() override;

    private:
        void setupSlider (juce::Slider& s, double min, double max, double step, bool bipolar);
        void setCharacter (int c);
        void setGate (bool gate);

        SampleLibrary& library;
        DeviceLink& uploader;
        int pad = 0;

        juce::String sampleText, statusText;
        bool sampleProblem = false, outFallback = false;
        int statusTone = 0;
        juce::TextButton loadButton { "load" }, clearButton { "clear" };
        juce::Slider gain, pan, pitch;
        juce::TextButton oneShot { "one-shot" }, gate { "gate" };
        juce::ComboBox output;
        std::array<juce::TextButton, 4> character;
        juce::TextButton uploadButton { "send to ep-133" };
        TrimView trim { library };
        juce::TextButton chopButton { "chop" };
        juce::String chopText;
        juce::uint32 chopTime = 0;

        void showChopMenu();
    };
}
