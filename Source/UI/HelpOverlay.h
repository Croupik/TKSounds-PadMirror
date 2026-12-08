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
            g.fillAll (colours::body.withAlpha (0.97f));
            auto r = getLocalBounds().reduced (36, 18);

            g.setColour (colours::ink);
            g.setFont (mono (17.0f, true));
            g.drawText (juce::String::fromUTF8 ("jak to działa"), r.removeFromTop (28), juce::Justification::centredLeft);
            r.removeFromTop (8);

            struct Item { const char* title; const char* text; };
            static const Item items[] =
            {
                { "daw -> urządzenie",
                  "nuty z toru pluginu (piano roll, klawiatura, kliknięcie pada w oknie) grają pady urządzenia.\n"
                  "a = 36-47, b = 48-59, c = 60-71, d = 72-83. pole ch = kanał, na którym słucha urządzenie (zwykle 01)." },
                { "urządzenie -> plugin",
                  "pady i nagrany pattern urządzenia grają lustro (pad miga, okno przechodzi na grupę granych padów).\n"
                  "pattern: każdy krok to nuta 60 na kanale pada - daj padom kanały 2-16 w urządzeniu i ten sam ch przy out." },
                { "lustro (sample)",
                  "przeciągnij na pad ten sam plik wav, który masz w urządzeniu. plugin gra go w daw-ie co do próbki,\n"
                  "na osobnych wyjściach (a -> out 1 ... d -> out 4). pusty pad = cisza w lustrze." },
                { "fx x / y",
                  "cc 12 / 13 = x / y efektu punch-in urządzenia (system 2.5+). słychać tylko, gdy efekt jest włączony.\n"
                  "wysyłane przy zmianie i przy każdym play." },
                { "knob pickup / midi in",
                  "jeśli urządzenie wysyła cc 12 / 13, gałka przejmuje parametr dopiero po minięciu zapisanej wartości.\n"
                  "linia in: w panelu device pokazuje, co przychodzi z urządzenia." },
                { "clock",
                  "tempo i start / stop daw-a idą do urządzenia (urządzenie: shift + erase, 101 = odbiór zegara)." },
                { "nagrywanie przyciskiem urządzenia",
                  "plugin nie może włączyć nagrywania w daw-ie. w fl studio zrób to skryptem z folderu tools/fl (readme)." },
                { "mirror delay / level, monitor device",
                  "delay: przesuń lustro, żeby trafiało razem z nagranym urządzeniem. monitor device: wycisz lustro." },
                { "keys mode, m / s",
                  "keys: lustro gra wybrany pad chromatycznie (60 = oryginał). m / s: mute / solo grup w lustrze." },
            };

            for (auto& it : items)
            {
                g.setColour (colours::orange);
                g.setFont (mono (12.5f, true));
                g.drawText (juce::String::fromUTF8 (it.title), r.removeFromTop (18), juce::Justification::centredLeft);
                g.setColour (colours::ink);
                g.setFont (mono (11.5f));
                g.drawMultiLineText (juce::String::fromUTF8 (it.text), r.getX(), r.getY() + 12, r.getWidth());
                r.removeFromTop (40);
            }

            g.setColour (colours::inkSoft);
            g.setFont (mono (11.0f));
            g.drawText (juce::String::fromUTF8 ("kliknij, żeby zamknąć"), getLocalBounds().reduced (36, 14).removeFromBottom (16),
                        juce::Justification::centredRight);
        }
    };
}
