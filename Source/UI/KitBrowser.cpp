#include "KitBrowser.h"
#include "MirrorLookAndFeel.h"
#include "PluginProcessor.h"

namespace pm::ui
{
    // Układ (względem zakładki 1068 x 656): lista 0..232 | podgląd 252..800 | zapis / wczytanie 820..1068.

    /** Lista kitów: klik = podgląd, podwójny klik = wczytanie do grupy. Wiersze 40 px co 50 px, jak w makiecie. */
    class KitBrowser::List : public juce::Component
    {
    public:
        explicit List (KitBrowser& o) : owner (o) {}

        void paint (juce::Graphics& g) override
        {
            const auto& c = themeOf (*this);
            const auto letter = juce::String::charToString ((juce::juce_wchar) pm::groupLetter (owner.group()));
            for (int r = 0; r < owner.visible.size(); ++r)
            {
                const int k = owner.visible[r];
                const juce::Rectangle<float> area (0.0f, (float) (r * rowStep), (float) getWidth(), (float) rowHeight);
                const bool sel = k == owner.selected;
                draw::card (g, area, sel ? c.dark : c.bodyLight, 6.0f);

                // znacznik: "all" = cały zestaw (pomarańczowy), litera = grupa, na którą kit się wczyta
                const bool all = owner.kitAll[k];
                const juce::String tag = all ? juce::String ("all") : letter;
                const float tagW = textWidth (font (10.0f), tag) + 12.0f;
                const juce::Rectangle<float> pill (area.getRight() - 10.0f - tagW, area.getCentreY() - 8.5f, tagW, 17.0f);
                draw::card (g, pill, all ? c.orange : c.groove, 3.0f);
                draw::text (g, tag, pill, 10.0f, 400, all ? c.white : c.ink, juce::Justification::centred);

                draw::text (g, owner.kits[k].getFileName(), area.withTrimmedLeft (10.0f).withRight (pill.getX() - 6.0f), 13.0f, 400,
                            sel ? c.panel : c.ink);
            }
        }

        int rowAt (int y) const
        {
            const int r = y / rowStep;
            return y - r * rowStep < rowHeight && juce::isPositiveAndBelow (r, owner.visible.size()) ? owner.visible[r] : -1;
        }

        void mouseDown (const juce::MouseEvent& e) override        { owner.selectKit (rowAt (e.y)); }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (rowAt (e.y) < 0)
                return;
            owner.selectKit (rowAt (e.y));
            owner.loadButton.triggerClick();
        }

    private:
        KitBrowser& owner;
    };

    //==============================================================================================
    KitBrowser::KitBrowser (PadMirrorProcessor& p, std::function<int()> g, DropFiles d)
        : processor (p), currentGroup (std::move (g)), dropFiles (std::move (d))
    {
        for (auto* e : { &search, &nameEditor })
        {
            e->setFont (font (12.0f));
            e->setIndents (11, 0);
            e->setJustification (juce::Justification::centredLeft);
            e->setColour (juce::TextEditor::textColourId, buildTheme.ink);
            addAndMakeVisible (*e);
        }
        search.setTextToShowWhenEmpty ("search kits", buildTheme.inkSoft);
        search.onTextChange = [this] { applyFilter(); };
        nameEditor.setTextToShowWhenEmpty ("my kit", buildTheme.inkSoft);
        nameEditor.setInputRestrictions (40);
        nameEditor.onReturnKey = [this] { saveButton.triggerClick(); };

        list = std::make_unique<List> (*this);
        viewport.setViewedComponent (list.get(), false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);

        loadButton.onClick = [this]
        {
            if (! juce::isPositiveAndBelow (selected, kits.size()))
                return setStatus ("select a kit first");
            processor.getPreview().stop();
            setStatus (processor.applyKit (kits[selected], group()));
        };

        saveButton.getProperties().set ("kind", "primary");
        saveButton.setTooltip ("copies the group's samples and pad settings into a kit (same name = replaced)");
        saveButton.onClick = [this]
        {
            auto name = nameEditor.getText().trim();
            if (name.isEmpty())
                name = "kit " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H%M");
            const auto text = processor.saveGroupAsKit (wholeSet.getToggleState() ? -1 : group(), name);
            setStatus (text);
            rescan (pm::kit::getKitsFolder().getChildFile (juce::File::createLegalFileName (name)));
        };

        folderButton.setTooltip ("a folder of samples onto the group: kick / snare / clap / hats by name to . 0 enter 1 2, "
                                 "the rest 7 8 9 4 5 6 ... (you can also drop a folder on a pad)");
        folderButton.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> ("folder of samples -> group", juce::File());
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                  [this] (const juce::FileChooser& fc)
                                  {
                                      if (fc.getResult().isDirectory())
                                          setStatus (dropFiles ({ fc.getResult().getFullPathName() }, group()));
                                  });
        };

        openButton.onClick = [] { auto f = pm::kit::getKitsFolder(); f.createDirectory(); f.startAsProcess(); };

        for (auto* b : { &loadButton, &saveButton, &folderButton, &openButton })
            addAndMakeVisible (*b);

        wholeSet.setTooltip ("save every pad of all 4 groups (a-d) as one kit instead of the shown group");
        wholeSet.onClick = [this] { updateButtons(); };
        addAndMakeVisible (wholeSet);
        for (int i = 0; i < pm::numGroups; ++i)
        {
            auto& b = viewButtons[(size_t) i];
            b.setButtonText (juce::String::charToString ((juce::juce_wchar) pm::groupLetter (i)));
            b.getProperties().set ("fontPx", 13.0f);
            b.setClickingTogglesState (false);
            b.onClick = [this, i] { viewGroup = i; previewCell = -1; updateButtons(); repaint(); };
            addChildComponent (b);
        }

        setSize (1068, 656);
        rescan();
        startTimer (200);
    }

    KitBrowser::~KitBrowser()
    {
        processor.getPreview().stop();
    }

    int KitBrowser::group() const
    {
        return juce::jlimit (0, pm::numGroups - 1, currentGroup ? currentGroup() : 0);
    }

    void KitBrowser::setStatus (const juce::String& text)
    {
        statusText = text;
        repaint (820, 520, 248, 136);
    }

    void KitBrowser::rescan (const juce::File& select)
    {
        const auto previous = juce::isPositiveAndBelow (selected, kits.size()) ? kits[selected] : juce::File();
        kits = pm::kit::listKits();
        kitAll.clear();
        kitSamples.clear();
        for (auto& k : kits)
        {
            const auto kit = pm::kit::loadKit (k);
            kitAll.add (kit.allGroups);
            kitSamples.add ((int) kit.pads.size());
        }
        const auto want = select != juce::File() ? select : previous;
        selected = -1;
        shown = {};
        for (int i = 0; i < kits.size(); ++i)
            if (kits[i] == want)
                selectKit (i);
        if (selected < 0 && ! kits.isEmpty() && want == juce::File())
            selectKit (0);
        applyFilter();
        updateButtons();
        repaint();
    }

    void KitBrowser::applyFilter()
    {
        const auto q = search.getText().trim();
        visible.clear();
        for (int i = 0; i < kits.size(); ++i)
            if (q.isEmpty() || kits[i].getFileName().containsIgnoreCase (q))
                visible.add (i);
        list->setSize (juce::jmax (10, viewport.getWidth() - (visible.size() * rowStep > viewport.getHeight() ? viewport.getScrollBarThickness() + 4 : 0)),
                       juce::jmax (1, visible.size() * rowStep));
        list->repaint();
        repaint (0, 0, 232, 60);
    }

    void KitBrowser::selectKit (int index)
    {
        if (! juce::isPositiveAndBelow (index, kits.size()))
            return;
        selected = index;
        shown = pm::kit::loadKit (kits[index]);
        previewCell = -1;
        viewGroup = shown.allGroups ? group() : 0;
        nameEditor.setText (shown.name, false);
        list->repaint();
        updateButtons();
        repaint();
    }

    void KitBrowser::updateButtons()
    {
        const int g = group();
        const auto letter = juce::String::charToString ((juce::juce_wchar) pm::groupLetter (g));
        const bool selectedAll = juce::isPositiveAndBelow (selected, kitAll.size()) && kitAll[selected];
        loadButton.setButtonText (selectedAll ? juce::String ("load kit -> all groups") : "load kit -> group " + letter);
        loadButton.setTooltip (selectedAll ? "replaces all 4 groups with the kit (with sync on: sent to the device pads)"
                                           : "replaces the whole group with the kit (with sync on: sent to the device pads)");
        saveButton.setButtonText (wholeSet.getToggleState() ? juce::String ("save all groups as kit") : "save group " + letter + " as kit");
        folderButton.setButtonText ("folder -> group " + letter + "...");
        for (int i = 0; i < pm::numGroups; ++i)
        {
            auto& b = viewButtons[(size_t) i];
            b.setVisible (shown.allGroups);
            b.setToggleState (i == viewGroup, juce::dontSendNotification);
        }
        list->repaint();
    }

    juce::Rectangle<int> KitBrowser::cellBounds (int index) const
    {
        const float w = ((float) gridArea.getWidth() - 20.0f) / 3.0f, h = ((float) gridArea.getHeight() - 30.0f) / 4.0f;
        return juce::Rectangle<float> ((float) gridArea.getX() + (float) pm::gridColumnOfIndex (index) * (w + 10.0f),
                                       (float) gridArea.getY() + (float) pm::gridRowOfIndex (index) * (h + 10.0f), w, h).toNearestInt();
    }

    void KitBrowser::mouseDown (const juce::MouseEvent& e)
    {
        for (int i = 0; i < pm::padsPerGroup; ++i)
        {
            if (! cellBounds (i).contains (e.getPosition()))
                continue;
            if (i == previewCell)
            {
                processor.getPreview().stop();    // klik w grający pad = stop
                previewCell = -1;
            }
            else if (const auto* entry = shown.find (shownPad (i)))
            {
                if (processor.getPreview().play (entry->file))
                    previewCell = i;
            }
            repaint();
            return;
        }
    }

    void KitBrowser::timerCallback()
    {
        const int g = group();
        if (g != lastGroup)
        {
            lastGroup = g;
            updateButtons();
        }
        if (previewCell >= 0 && ! processor.getPreview().isPlaying())
        {
            previewCell = -1;
            repaint();
        }
    }

    bool KitBrowser::isInterestedInFileDrag (const juce::StringArray& files)
    {
        for (auto& f : files)
            if (juce::File (f).isDirectory() || pm::SampleLibrary::isSupportedFile (f))
                return true;
        return false;
    }

    void KitBrowser::filesDropped (const juce::StringArray& files, int, int)
    {
        dropHover = false;
        setStatus (dropFiles (files, group()));
        repaint();
    }

    void KitBrowser::paint (juce::Graphics& g)
    {
        const auto& c = themeOf (*this);

        // --- lista ---
        draw::card (g, { 0.0f, 0.0f, 232.0f, 656.0f }, c.panel);
        draw::text (g, "saved kits", { 16.0f, 16.0f, 140.0f, 27.0f }, 16.0f, 600, c.ink);
        draw::text (g, juce::String (kits.size()) + (kits.size() == 1 ? " kit" : " kits"), { 140.0f, 25.0f, 76.0f, 14.0f }, 11.0f, 400,
                    c.inkSoft, juce::Justification::centredRight);
        if (kits.isEmpty())
            draw::wrapped (g, "no kits yet. save a group as a kit, or drop a folder of samples on the pads.", { 16.0f, 109.0f, 200.0f, 80.0f },
                           11.0f, 400, c.inkSoft, 16.0f);

        // --- podgląd ---
        const juce::String name = shown.isValid() ? shown.name : juce::String ("no kit selected");
        const auto nameFont = font (18.0f, 600);
        const float nameW = juce::jmin (260.0f, textWidth (nameFont, name));
        draw::text (g, name, { 252.0f, 4.0f, nameW + 2.0f, 30.0f }, 18.0f, 600, c.ink);
        juce::String info;
        if (shown.isValid())
            info << (shown.allGroups ? "all 4 groups" : "1 group") << juce::String::fromUTF8 (" · ") << (int) shown.pads.size()
                 << " samples" << juce::String::fromUTF8 (" · ") << "click a pad to listen";
        const float infoX = 252.0f + nameW + 12.0f;
        const float infoR = shown.allGroups ? (float) viewButtons[0].getX() - 12.0f : (float) gridArea.getRight();
        draw::wrapped (g, info, { infoX, 15.0f, juce::jmax (40.0f, infoR - infoX), 30.0f }, 12.0f, 400, c.inkSoft, 15.0f);

        for (int i = 0; i < pm::padsPerGroup; ++i)
        {
            const auto r = cellBounds (i).toFloat();
            const auto* entry = shown.find (shownPad (i));
            draw::card (g, r, i == previewCell ? c.orange : (entry != nullptr ? c.pad : c.padEmpty));
            const auto groupLetter = juce::String::charToString ((juce::juce_wchar) pm::groupLetter (shown.allGroups ? viewGroup : group()));
            draw::text (g, groupLetter + "." + pm::padLabel (i), { r.getX() + 12.0f, r.getY() + 14.0f, r.getWidth() - 24.0f, 20.0f },
                        14.0f, 600, c.padInk);
            const juce::String sample = entry != nullptr ? pm::kit::withoutKitPrefix (entry->file.getFileNameWithoutExtension()).toLowerCase()
                                                         : juce::String ("empty");
            draw::text (g, sample, { r.getX() + 12.0f, r.getY() + 92.5f, r.getWidth() - 24.0f, 14.0f }, 11.0f, 400,
                        i == previewCell ? c.white : c.padText);
        }

        draw::dashedBox (g, dropArea.toFloat(), dropHover ? c.orange : c.border, 2.0f, 8.0f, 6.0f);
        draw::wrapped (g, "drop a folder of samples here: subfolders become groups, more than " + juce::String (pm::numPads) + " opens the picker",
                       dropArea.toFloat().reduced (8.0f, 4.0f), 12.0f, 400, c.inkSoft, 15.0f,
                       juce::Justification::centredLeft | juce::Justification::verticallyCentred);

        // --- zapis / wczytanie ---
        draw::card (g, { 820.0f, 0.0f, 248.0f, 656.0f }, c.panel);
        draw::text (g, "save / load", { 836.0f, 16.0f, 216.0f, 27.0f }, 16.0f, 600, c.ink);
        draw::text (g, "name", { 836.0f, 55.0f, 216.0f, 15.0f }, 12.0f, 400, c.inkSoft);
        draw::wrapped (g, "with sync on, loading sends the samples to the device pads; pads without a sample in the kit are cleared.",
                       { 836.0f, 536.0f, 216.0f, 64.0f }, 11.0f, 400, c.inkSoft, 16.0f);
        const bool bad = statusText.containsIgnoreCase ("cannot") || statusText.containsIgnoreCase ("error")
                         || statusText.containsIgnoreCase ("first") || statusText.startsWithIgnoreCase ("no ");
        draw::wrapped (g, statusText, { 836.0f, 612.0f, 216.0f, 40.0f }, 11.0f, 400, bad ? c.orangeInk : c.good, 14.0f);
    }

    void KitBrowser::resized()
    {
        search.setBounds (16, 53, 200, 36);
        viewport.setBounds (16, 99, 200, 499);
        openButton.setBounds (16, 608, 200, 32);

        gridArea = { 252, 72, 548, 504 };
        dropArea = { 252, 588, 548, 68 };
        for (int i = 0; i < pm::numGroups; ++i)
            viewButtons[(size_t) i].setBounds (juce::roundToInt (641.4f + (float) i * 42.6f), 14, 31, 32);

        nameEditor.setBounds (836, 74, 216, 34);
        wholeSet.setBounds (836, 120, 216, 22);
        saveButton.setBounds (836, 154, 216, 32);
        loadButton.setBounds (836, 198, 216, 32);
        folderButton.setBounds (836, 242, 216, 32);
        applyFilter();
    }
}
