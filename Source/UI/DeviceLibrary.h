#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Device/DeviceLink.h"
#include <set>

class PadMirrorProcessor;

namespace pm::ui
{
    /** Karta "sample library" w zakładce DEVICE: wszystkie sample w urządzeniu (sloty 1..999) z nazwą, rozmiarem
        i padami, które ich używają w projektach P1..P9, pamięć urządzenia, wyszukiwarka i filtr (używane / nieużywane /
        powtórzone nazwy / sloty pluginu). Klik = wybór, podwójny klik = odsłuch na urządzeniu, "assign" = przypisanie
        wybranego sampla do pada wybranego w zakładce PADS (w aktywnym projekcie, bez wgrywania).
        Dane z DeviceLink (odczyt przy włączonym sync). */
    class DeviceLibrary : public juce::Component,
                          private juce::Timer
    {
    public:
        DeviceLibrary (PadMirrorProcessor& processor, std::function<int()> selectedPad);
        ~DeviceLibrary() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        void visibilityChanged() override;

        static constexpr int rowHeight = 24, rowStep = 28;

    private:
        class Rows;
        enum Filter { all = 1, used, unused, duplicates, pluginSlots };

        void timerCallback() override;
        void rebuild();
        void select (int slot);
        void updateButtons();
        const pm::DeviceLink::LibraryEntry* selectedEntry() const;
        static juce::String padText (int use);

        PadMirrorProcessor& processor;
        std::function<int()> selectedPad;
        pm::DeviceLink::Library library;
        std::vector<int> visible;          // indeksy w library.entries
        std::set<juce::String> duplicateNames;
        int selectedSlot = 0;
        int lastPad = -1;

        juce::TextEditor search;
        juce::ComboBox filter;
        juce::TextButton rescan { "rescan" }, play { "play" }, assign { "assign to pad" }, cleanup { "clean up" };

        void showCleanupMenu();
        /** Okno z potwierdzeniem (usuwanie jest nieodwracalne), potem zadanie w DeviceLink. */
        void confirmCleanup (const juce::String& title, const juce::String& text, std::vector<pm::DeviceLink::CleanupItem> items);
        std::unique_ptr<juce::AlertWindow> confirmWindow;
        std::unique_ptr<Rows> rows;
        juce::Viewport viewport;
    };
}
