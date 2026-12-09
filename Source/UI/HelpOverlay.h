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
                  "pady i nagrany pattern urządzenia (system 2.6+) grają lustro: pad miga, okno przechodzi na grupę\n"
                  "granych padów. linia in: w panelu device pokazuje, co przychodzi z urządzenia." },
                { "lustro (sample) i send to ep-133",
                  "przeciągnij plik na pad - lustro gra go w daw-ie na osobnych wyjściach (a -> out 1 ... d -> out 4).\n"
                  "send to ep-133 (eksperymentalne): ten sam plik idzie do wolnego slotu urządzenia i na ten sam pad.\n"
                  "sync from ep-133: dźwięk ustawiony na padzie urządzenia sam pojawia się w lustrze (co 2 s).\n"
                  "auto send: plik wczytany na pad sam idzie do urządzenia." },
                { "gain / pitch",
                  "duże gałki: gain i pitch wybranego pada w lustrze (to samo co suwaki po prawej). dwuklik = 0.\n"
                  "gałki urządzenia nie wysyłają midi - ustaw tak samo pad w urządzeniu, jeśli ma brzmieć identycznie." },
                { "clock",
                  "tempo i start / stop daw-a idą do urządzenia (urządzenie: shift + erase, 101 = odbiór zegara)." },
                { "nagrywanie przyciskiem urządzenia",
                  "play na urządzeniu może włączyć nagrywanie w fl studio - skrypt z folderu tools/fl (readme)." },
                { "mirror delay / level, monitor device",
                  "delay: przesuń lustro, żeby trafiało razem z nagranym urządzeniem. monitor device: wycisz lustro." },
                { "m / s, multi-out",
                  "m / s: mute / solo grup w lustrze. multi-out wyłączony: wszystkie pady na main." },
            };

            for (auto& it : items)
            {
                g.setColour (colours::orange);
                g.setFont (mono (12.5f, true));
                g.drawText (juce::String::fromUTF8 (it.title), r.removeFromTop (18), juce::Justification::centredLeft);
                g.setColour (colours::ink);
                g.setFont (mono (11.5f));
                g.drawMultiLineText (juce::String::fromUTF8 (it.text), r.getX(), r.getY() + 12, r.getWidth());
                r.removeFromTop (44);
            }

            g.setColour (colours::inkSoft);
            g.setFont (mono (11.0f));
            g.drawText (juce::String::fromUTF8 ("kliknij, żeby zamknąć"), getLocalBounds().reduced (36, 14).removeFromBottom (16),
                        juce::Justification::centredRight);
        }
    };
}
