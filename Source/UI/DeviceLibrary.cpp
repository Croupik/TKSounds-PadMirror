#include "DeviceLibrary.h"
#include "MirrorLookAndFeel.h"
#include "PluginProcessor.h"

namespace pm::ui
{
    // Układ (względem karty 784 x 351 w zakładce DEVICE, od y 305): tytuł i pamięć 16..60 | wyszukiwarka, filtr,
    // przyciski 70..102 | nagłówki kolumn 112 | lista 130..335.

    namespace
    {
        constexpr float colSlot = 10.0f, colName = 56.0f, colSize = 330.0f, colUses = 410.0f;

        juce::String sizeText (juce::int64 bytes)
        {
            return bytes >= 1024 * 1024 ? juce::String ((double) bytes / (1024.0 * 1024.0), 1) + " MB"
                                        : juce::String (juce::jmax ((juce::int64) 1, bytes / 1024)) + " KB";
        }
    }

    class DeviceLibrary::Rows : public juce::Component
    {
    public:
        explicit Rows (DeviceLibrary& o) : owner (o) {}

        void paint (juce::Graphics& g) override
        {
            const auto& c = themeOf (*this);
            const auto clip = g.getClipBounds();
            const int first = juce::jmax (0, clip.getY() / rowStep), last = juce::jmin ((int) owner.visible.size(), clip.getBottom() / rowStep + 1);
            for (int r = first; r < last; ++r)
            {
                const auto& e = owner.library.entries[(size_t) owner.visible[(size_t) r]];
                const juce::Rectangle<float> area (0.0f, (float) (r * rowStep), (float) getWidth(), (float) rowHeight);
                const bool sel = e.slot == owner.selectedSlot;
                draw::card (g, area, sel ? c.dark : c.bodyLight, 5.0f);
                const auto ink = sel ? c.panel : c.ink;
                const auto soft = sel ? c.panel.withAlpha (0.7f) : c.inkSoft;

                draw::text (g, juce::String (e.slot).paddedLeft ('0', 3), { colSlot, area.getY(), 40.0f, area.getHeight() }, 12.0f, 500, soft);
                draw::text (g, e.name.isNotEmpty() ? e.name : juce::String ("(no name)"),
                            { colName, area.getY(), colSize - colName - 10.0f, area.getHeight() }, 12.0f, 500, ink);
                draw::text (g, sizeText (e.bytes), { colSize, area.getY(), 70.0f, area.getHeight() }, 11.0f, 400, soft);

                juce::String uses;
                bool none = false;
                if (! e.uses.isEmpty())
                {
                    juce::StringArray parts;
                    for (int u : e.uses)
                        parts.add (padText (u));
                    uses = parts.joinIntoString (", ");
                }
                else
                {
                    none = true;
                    uses = owner.library.projectsScanned >= 9 ? juce::String ("not used") : juce::String::fromUTF8 ("…");
                }
                if (owner.duplicateNames.count (e.name.trim().toLowerCase()) > 0)
                    uses = "dup  " + uses;
                draw::text (g, uses, { colUses, area.getY(), area.getWidth() - colUses - 10.0f, area.getHeight() }, 11.0f, 400,
                            none ? (sel ? soft : c.faint) : soft);
            }
        }

        int slotAt (int y) const
        {
            const int r = y / rowStep;
            return y - r * rowStep < rowHeight && juce::isPositiveAndBelow (r, (int) owner.visible.size())
                       ? owner.library.entries[(size_t) owner.visible[(size_t) r]].slot : 0;
        }

        void mouseDown (const juce::MouseEvent& e) override        { owner.select (slotAt (e.y)); }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (slotAt (e.y) > 0)
                owner.play.triggerClick();
        }

    private:
        DeviceLibrary& owner;
    };

    //==============================================================================================
    DeviceLibrary::DeviceLibrary (PadMirrorProcessor& p, std::function<int()> pad)
        : processor (p), selectedPad (std::move (pad))
    {
        search.setFont (font (12.0f));
        search.setIndents (11, 0);
        search.setJustification (juce::Justification::centredLeft);
        search.setColour (juce::TextEditor::textColourId, buildTheme.ink);
        search.setTextToShowWhenEmpty ("search samples", buildTheme.inkSoft);
        search.onTextChange = [this] { rebuild(); viewport.setViewPosition (0, 0); };
        addAndMakeVisible (search);

        filter.addItem ("all samples", all);
        filter.addItem ("used on pads", used);
        filter.addItem ("not used", unused);
        filter.addItem ("duplicate names", duplicates);
        filter.addItem ("plugin slots 700-899", pluginSlots);
        filter.setSelectedId (all, juce::dontSendNotification);
        filter.onChange = [this] { rebuild(); viewport.setViewPosition (0, 0); };
        addAndMakeVisible (filter);

        assign.getProperties().set ("kind", "primary");
        rescan.setTooltip ("read all sample names and the pads of projects P1-P9 again");
        play.setTooltip ("play the selected sample on the device (double-click a row)");
        assign.setTooltip ("assign the selected sample to the pad selected in the pads tab (active project, no upload)");
        rescan.onClick = [this] { processor.getUploader().requestLibraryScan(); };
        play.onClick = [this] { if (selectedSlot > 0) processor.getUploader().playSlot (selectedSlot); };
        assign.onClick = [this]
        {
            if (selectedSlot > 0 && selectedPad != nullptr)
                processor.getUploader().assignSlotToPad (selectedSlot, selectedPad());
        };
        cleanup.setTooltip ("merge duplicate samples (pads move to one copy) or delete samples - asks before deleting");
        cleanup.onClick = [this] { showCleanupMenu(); };
        for (auto* b : { &rescan, &play, &assign, &cleanup })
            addAndMakeVisible (*b);

        rows = std::make_unique<Rows> (*this);
        viewport.setViewedComponent (rows.get(), false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (8);
        addAndMakeVisible (viewport);

        startTimerHz (4);
    }

    DeviceLibrary::~DeviceLibrary() = default;

    void DeviceLibrary::visibilityChanged()
    {
        if (! isShowing())
            return;
        auto& link = processor.getUploader();
        link.requestSoundList();
        if (link.getLibrary().projectsScanned == 0)
            link.requestLibraryScan();     // pierwszy raz: nazwy i pady wszystkich projektów
    }

    void DeviceLibrary::showCleanupMenu()
    {
        const bool complete = library.namesKnown && library.projectsScanned >= 9;
        const auto key = [] (const pm::DeviceLink::LibraryEntry& e) { return e.name.trim().toLowerCase(); };

        // kopie: ta sama nazwa i ten sam rozmiar; zostaje kopia z największą liczbą padów, przy remisie niższy slot
        std::map<std::pair<juce::String, juce::int64>, std::vector<const pm::DeviceLink::LibraryEntry*>> groups;
        for (auto& e : library.entries)
            if (e.name.isNotEmpty())
                groups[{ key (e), e.bytes }].push_back (&e);
        std::vector<pm::DeviceLink::CleanupItem> merge;
        int movedPads = 0, sameNameOther = 0;
        juce::int64 mergeBytes = 0;
        for (auto& [k, list] : groups)
        {
            if (list.size() < 2)
                continue;
            auto keep = *std::max_element (list.begin(), list.end(), [] (auto* a, auto* b)
            {
                return a->uses.size() != b->uses.size() ? a->uses.size() < b->uses.size() : a->slot > b->slot;
            });
            for (auto* e : list)
                if (e != keep)
                {
                    merge.push_back ({ e->slot, keep->slot, false });
                    movedPads += e->uses.size();
                    mergeBytes += e->bytes;
                }
        }
        for (auto& name : duplicateNames)
        {
            int sizes = 0;
            for (auto& [k, list] : groups)
                sizes += k.first == name ? 1 : 0;
            sameNameOther += sizes > 1 ? 1 : 0;
        }

        std::vector<pm::DeviceLink::CleanupItem> unusedShown;
        juce::int64 unusedBytes = 0;
        for (int i : visible)
        {
            const auto& e = library.entries[(size_t) i];
            if (e.uses.isEmpty())
            {
                unusedShown.push_back ({ e.slot, 0, false });
                unusedBytes += e.bytes;
            }
        }

        const auto mb = [] (juce::int64 b) { return juce::String ((double) b / 1.0e6, 1) + " MB"; };
        juce::PopupMenu m;
        if (! complete)
            m.addSectionHeader (juce::String::fromUTF8 ("reading names / pads… (wait for the full scan)"));
        m.addItem (1, merge.empty() ? juce::String ("merge duplicates: none found")
                                    : "merge duplicates: delete " + juce::String ((int) merge.size()) + " copies (" + mb (mergeBytes) + ")"
                                      + (movedPads > 0 ? ", move " + juce::String (movedPads) + " pads to the kept copy" : juce::String()),
                   complete && ! merge.empty());
        m.addItem (2, unusedShown.empty() ? juce::String ("delete unused samples in the list: none")
                                          : "delete unused samples in the list: " + juce::String ((int) unusedShown.size()) + " (" + mb (unusedBytes) + ")",
                   complete && ! unusedShown.empty());
        const auto* sel = selectedEntry();
        m.addItem (3, sel != nullptr ? "delete selected sample: slot " + juce::String (sel->slot) + " " + sel->name
                                       + (sel->uses.isEmpty() ? juce::String() : " (used on " + juce::String (sel->uses.size()) + " pads)")
                                     : juce::String ("delete selected sample (select a row)"),
                   complete && sel != nullptr);
        if (sameNameOther > 0)
        {
            m.addSeparator();
            m.addItem (4, juce::String (sameNameOther) + " names have copies of different sizes - kept (check them in 'duplicate names')", false, false);
        }

        auto safe = juce::Component::SafePointer<DeviceLibrary> (this);
        const int selSlot = sel != nullptr ? sel->slot : 0;
        const juce::String selName = sel != nullptr ? sel->name : juce::String();
        const int selUses = sel != nullptr ? sel->uses.size() : 0;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (cleanup),
                         [safe, merge, movedPads, mergeBytes, unusedShown, unusedBytes, selSlot, selName, selUses, mb] (int id)
        {
            if (safe == nullptr)
                return;
            if (id == 1)
                safe->confirmCleanup ("merge duplicates",
                                      "deletes " + juce::String ((int) merge.size()) + " duplicate copies (" + mb (mergeBytes) + ").\n"
                                      "one copy of each sample stays" + (movedPads > 0 ? "; " + juce::String (movedPads) + " pads in P1-P9 are moved to it first." : juce::String (".")),
                                      merge);
            else if (id == 2)
                safe->confirmCleanup ("delete unused samples",
                                      "deletes " + juce::String ((int) unusedShown.size()) + " samples (" + mb (unusedBytes) + ") that no pad in P1-P9 uses.\n"
                                      "this includes factory samples if they are in the list - narrow it with search / filter first.",
                                      unusedShown);
            else if (id == 3)
                safe->confirmCleanup ("delete sample",
                                      "deletes slot " + juce::String (selSlot) + " " + selName + "."
                                      + (selUses > 0 ? "\n" + juce::String (selUses) + " pads that use it become empty." : juce::String()),
                                      { { selSlot, 0, true } });
        });
    }

    void DeviceLibrary::confirmCleanup (const juce::String& title, const juce::String& text, std::vector<pm::DeviceLink::CleanupItem> items)
    {
        confirmWindow = std::make_unique<juce::AlertWindow> (title, text + "\n\nthis cannot be undone (no copy is made).", juce::MessageBoxIconType::WarningIcon, this);
        confirmWindow->addButton ("delete", 1, juce::KeyPress (juce::KeyPress::returnKey));
        confirmWindow->addButton ("cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        auto safe = juce::Component::SafePointer<DeviceLibrary> (this);
        confirmWindow->enterModalState (true, juce::ModalCallbackFunction::create ([safe, items = std::move (items)] (int result)
        {
            if (safe == nullptr)
                return;
            if (result == 1)
            {
                safe->processor.getUploader().cleanupSamples (items);
                safe->selectedSlot = 0;
            }
            safe->confirmWindow.reset();
        }), false);
    }

    juce::String DeviceLibrary::padText (int use)
    {
        const int pad = use % 100;
        return "P" + juce::String (use / 100) + " " + juce::String::charToString ((juce::juce_wchar) pm::groupLetter (pm::groupOfPad (pad)))
               + "." + pm::padLabel (pm::indexInGroup (pad));
    }

    const pm::DeviceLink::LibraryEntry* DeviceLibrary::selectedEntry() const
    {
        for (auto& e : library.entries)
            if (e.slot == selectedSlot)
                return &e;
        return nullptr;
    }

    void DeviceLibrary::rebuild()
    {
        duplicateNames.clear();
        std::map<juce::String, int> count;
        for (auto& e : library.entries)
            if (e.name.isNotEmpty())
                ++count[e.name.trim().toLowerCase()];
        for (auto& [name, n] : count)
            if (n > 1)
                duplicateNames.insert (name);

        const auto q = search.getText().trim();
        const int f = filter.getSelectedId();
        visible.clear();
        for (size_t i = 0; i < library.entries.size(); ++i)
        {
            const auto& e = library.entries[i];
            if (q.isNotEmpty() && ! e.name.containsIgnoreCase (q) && juce::String (e.slot) != q)
                continue;
            if ((f == used && e.uses.isEmpty()) || (f == unused && ! e.uses.isEmpty())
                || (f == duplicates && duplicateNames.count (e.name.trim().toLowerCase()) == 0)
                || (f == pluginSlots && (e.slot < pm::firstUploadSlot || e.slot > pm::lastUploadSlot)))
                continue;
            visible.push_back ((int) i);
        }
        if (f == duplicates)    // powtórzone nazwy obok siebie
            std::stable_sort (visible.begin(), visible.end(), [this] (int a, int b)
            {
                return library.entries[(size_t) a].name.trim().toLowerCase() < library.entries[(size_t) b].name.trim().toLowerCase();
            });

        rows->setSize (juce::jmax (10, viewport.getWidth() - ((int) visible.size() * rowStep > viewport.getHeight() ? 12 : 0)),
                       juce::jmax (1, (int) visible.size() * rowStep));
        rows->repaint();
        updateButtons();
        repaint (0, 0, getWidth(), 62);
    }

    void DeviceLibrary::select (int slot)
    {
        selectedSlot = slot;
        rows->repaint();
        updateButtons();
    }

    void DeviceLibrary::updateButtons()
    {
        const bool sync = processor.isSyncOn();
        const int pad = selectedPad != nullptr ? selectedPad() : -1;
        assign.setButtonText (pm::isValidPad (pad) ? "assign to pad " + padText (pad).fromFirstOccurrenceOf (" ", false, false) : juce::String ("assign to pad"));
        lastPad = pad;
        const bool has = selectedEntry() != nullptr;
        play.setEnabled (sync && has);
        assign.setEnabled (sync && has && pm::isValidPad (pad));
        rescan.setEnabled (sync);
        cleanup.setEnabled (sync && ! library.entries.empty());
    }

    void DeviceLibrary::timerCallback()
    {
        auto& link = processor.getUploader();
        if (link.getLibraryVersion() != library.version)
        {
            library = link.getLibrary();
            rebuild();
        }
        else if ((selectedPad != nullptr ? selectedPad() : -1) != lastPad)
            updateButtons();
        repaint (0, 0, getWidth(), 62);
    }

    void DeviceLibrary::paint (juce::Graphics& g)
    {
        const auto& c = themeOf (*this);
        draw::card (g, getLocalBounds().toFloat(), c.panel);
        draw::text (g, "sample library", { 16.0f, 16.0f, 300.0f, 27.0f }, 16.0f, 600, c.ink);

        // pamięć wg urządzenia (EP-133: 64 MB albo 128 MB); bez niej suma plików i 64 MB
        const auto mem = processor.getUploader().getSoundStats();
        const bool sync = processor.isSyncOn();
        const double capacity = mem.capacity > 0 ? (double) mem.capacity : 64.0e6;
        const double usedBytes = mem.capacity > 0 ? (double) juce::jmax ((juce::int64) 0, mem.capacity - mem.freeBytes) : (double) mem.bytes;
        juce::String info;
        if (! sync)
            info = "turn on sync (settings) to read the device";
        else if (! mem.known)
            info = "reading the device...";
        else
        {
            info = juce::String (usedBytes / 1.0e6, 1) + " MB of " + juce::String (juce::roundToInt (capacity / 1.0e6)) + " MB used"
                   + juce::String::fromUTF8 (" · ") + juce::String (mem.count) + (mem.count == 1 ? " sample" : " samples");
            if (! library.namesKnown || library.projectsScanned < 9)
                info << juce::String::fromUTF8 (" · reading names / pads…");
        }
        // przebieg / wynik sprzątania zamiast informacji o pamięci
        const auto st = processor.getUploader().getStatus();
        bool cleanupError = false;
        if (sync && (st.syncText.startsWith ("clean up") || st.syncText.startsWith ("deleted ")))
        {
            info = st.syncText;
            cleanupError = st.syncError;
        }
        draw::text (g, info, { 150.0f, 22.0f, 438.0f, 15.0f }, 12.0f, 400, sync && ! cleanupError ? c.inkSoft : c.orangeInk,
                    juce::Justification::centredRight);

        const juce::Rectangle<float> bar (16.0f, 50.0f, 752.0f, 8.0f);
        draw::card (g, bar, c.groove, 4.0f);
        if (sync && mem.known && usedBytes > 0.0)
        {
            g.saveState();
            juce::Path clip;
            clip.addRoundedRectangle (bar, 4.0f);
            g.reduceClipRegion (clip);
            g.setColour (c.orange);
            g.fillRect (bar.withWidth (juce::jmax (4.0f, bar.getWidth() * (float) juce::jmin (1.0, usedBytes / capacity))));
            g.restoreState();
        }

        const float hy = 110.0f;
        draw::text (g, "slot", { 16.0f + colSlot, hy, 40.0f, 15.0f }, 11.0f, 400, c.inkSoft);
        draw::text (g, "name", { 16.0f + colName, hy, 200.0f, 15.0f }, 11.0f, 400, c.inkSoft);
        draw::text (g, "size", { 16.0f + colSize, hy, 70.0f, 15.0f }, 11.0f, 400, c.inkSoft);
        draw::text (g, "used on pads (project pad)", { 16.0f + colUses, hy, 340.0f, 15.0f }, 11.0f, 400, c.inkSoft);

        if (visible.empty())
        {
            const auto text = ! sync ? juce::String()
                            : library.entries.empty() ? juce::String ("no samples read yet")
                                                      : juce::String ("no samples match");
            draw::text (g, text, { 26.0f, 140.0f, 700.0f, 20.0f }, 12.0f, 400, c.inkSoft);
        }
    }

    void DeviceLibrary::resized()
    {
        cleanup.setBounds (596, 12, 84, 30);
        rescan.setBounds (686, 12, 82, 30);
        search.setBounds (16, 70, 260, 32);
        filter.setBounds (284, 70, 190, 32);
        play.setBounds (482, 70, 90, 32);
        assign.setBounds (580, 70, 188, 32);
        viewport.setBounds (16, 130, 752, getHeight() - 146);
        rebuild();
    }
}
