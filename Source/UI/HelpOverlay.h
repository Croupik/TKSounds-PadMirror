#pragma once

#include "MirrorLookAndFeel.h"

// Krótka instrukcja w oknie pluginu (przycisk "?"). Kliknięcie gdziekolwiek zamyka.

namespace pm::ui
{
    class HelpOverlay : public juce::Component
    {
    public:
        HelpOverlay() { setInterceptsMouseClicks (true, false); }

        void mouseUp (const juce::MouseEvent&) override { setVisible (false); }

        void paint (juce::Graphics& g) override
        {
            const auto& colours = themeOf (*this);
            g.fillAll (colours.body.withAlpha (0.97f));
            auto r = getLocalBounds().reduced (36, 18);

            g.setColour (colours.ink);
            g.setFont (mono (17.0f, true));
            g.drawText (juce::String::fromUTF8 ("how it works"), r.removeFromTop (28), juce::Justification::centredLeft);
            r.removeFromTop (8);

            struct Item { const char* title; const char* text; };
            static const Item items[] =
            {
                { "daw -> device",
                  "notes on the plugin track (piano roll, keyboard, clicking a pad in the window) play the device pads.\n"
                  "a = 36-47, b = 48-59, c = 60-71, d = 72-83. the ch field = channel the device listens on (usually 01)." },
                { "device -> plugin",
                  "the device pads and recorded pattern (os 2.6+) play the mirror: the pad flashes, the window jumps to\n"
                  "the group being played. the in: line in the device panel shows what comes from the device." },
                { "mirror (samples) and send to the device",
                  "drop a file on a pad - the mirror plays it in the daw on separate outputs (a -> out 1 ... d -> out 4).\n"
                  "send to device (experimental): the same file goes to a free slot and the same pad on the device.\n"
                  "sync with device (both ways): a sound set on a device pad shows up in the mirror (every 2 s), a file,\n"
                  "chop or trim on a pad goes to the device, a cleared pad becomes empty on the device too." },
                { "gain / pitch",
                  "big knobs: gain and pitch of the selected pad in the mirror (same as the sliders on the right). double-click = 0.\n"
                  "the device knobs send no midi - set the device pad the same way if it should sound identical." },
                { "clock",
                  "daw tempo and start / stop go to the device (device: shift + erase, 101 = receive clock)." },
                { "recording with the device button",
                  "play on the device can start recording in fl studio - script in the tools/fl folder (readme)." },
                { "mirror delay / level, monitor device",
                  "delay: shift the mirror so it lines up with the recorded device. monitor device: mute the mirror." },
                { "m / s, multi-out",
                  "m / s: mute / solo groups in the mirror. multi-out off: all pads on main." },
            };

            for (auto& it : items)
            {
                g.setColour (colours.orange);
                g.setFont (mono (12.5f, true));
                g.drawText (juce::String::fromUTF8 (it.title), r.removeFromTop (18), juce::Justification::centredLeft);
                g.setColour (colours.ink);
                g.setFont (mono (11.5f));
                g.drawMultiLineText (juce::String::fromUTF8 (it.text), r.getX(), r.getY() + 12, r.getWidth());
                const int lines = juce::StringArray::fromLines (juce::String::fromUTF8 (it.text)).size();
                r.removeFromTop (16 + 14 * lines);
            }

            g.setColour (colours.inkSoft);
            g.setFont (mono (11.0f));
            g.drawText (juce::String::fromUTF8 ("click to close"), getLocalBounds().reduced (36, 14).removeFromBottom (16),
                        juce::Justification::centredRight);
        }
    };
}
