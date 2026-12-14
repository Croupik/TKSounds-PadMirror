#include "DeviceTools.h"
#include "MirrorLookAndFeel.h"
#include "PluginProcessor.h"
#include "Parameters.h"
#include "DeviceLibrary.h"
#include <set>

namespace pm::ui
{
    // Układ względem zakładki (1068 x 656). patterns: lista 0..748 | midi -> pattern 768..1068.
    // device: projekty / kopia / sloty 0..784 | urządzenie 804..1068.

    namespace
    {
        juce::String patternName (const pm::ep::Pattern& p)
        {
            return juce::String::charToString ((juce::juce_wchar) pm::groupLetter (p.group)) + juce::String (p.number).paddedLeft ('0', 2);
        }

        const juce::String dragMark = juce::String::fromUTF8 (" ⠿");
    }

    /** Wiersze patternów (44 px co 54 px). Przeciągnięcie wiersza = plik .mid do DAW-a, dwuklik = pokaż plik. */
    class DeviceTools::Rows : public juce::Component
    {
    public:
        explicit Rows (DeviceTools& o) : owner (o) {}

        void paint (juce::Graphics& g) override
        {
            const auto& c = themeOf (*this);
            for (int r = 0; r < owner.numRows(); ++r)
            {
                const auto& p = owner.view.patterns[(size_t) r];
                const juce::Rectangle<float> area (0.0f, (float) (r * rowStep), (float) getWidth(), (float) rowHeight);
                draw::card (g, area, r == selected ? c.groove : c.bodyLight, 6.0f);

                int notes = 0, steps = 0;
                std::array<bool, 12> params {};
                std::array<bool, pm::numPads> pads {};
                for (auto& e : p.events)
                {
                    if (e.type == 0)
                    {
                        ++notes;
                        if (juce::isPositiveAndBelow (e.pad, pm::numPads))
                            pads[(size_t) e.pad] = true;
                    }
                    else
                    {
                        ++steps;
                        if (juce::isPositiveAndBelow (e.note, 12))
                            params[(size_t) e.note] = true;
                    }
                }
                juce::StringArray used;
                for (int i = 0; i < 12; ++i)
                    if (params[(size_t) i])
                        used.add (juce::String (pm::ep::faderParamName (i)).toLowerCase());
                juce::String fader (steps);
                if (! used.isEmpty())
                    fader << " (" << (used.size() > 2 ? used[0] + ", " + used[1] + "..." : used.joinIntoString (", ")) << ")";
                juce::StringArray padNames;
                for (int pad = 0; pad < pm::numPads; ++pad)
                    if (pads[(size_t) pad])
                        padNames.add (juce::String::charToString ((juce::juce_wchar) pm::groupLetter (pm::groupOfPad (pad))) + "."
                                      + pm::padLabel (pm::indexInGroup (pad)));
                juce::String padText = padNames.isEmpty() ? juce::String::fromUTF8 ("—") : padNames.joinIntoString (" ");
                if (padNames.size() > 6)
                    padText = juce::StringArray (padNames.strings.getRawDataPointer(), 6).joinIntoString (" ") + " +" + juce::String (padNames.size() - 6);

                const float y = area.getY();
                draw::text (g, patternName (p), { 10.0f, y, 70.0f, rowHeight }, 13.0f, 600, c.ink);
                draw::text (g, juce::String (p.bars), { 88.0f, y, 70.0f, rowHeight }, 13.0f, 400, c.ink);
                draw::text (g, juce::String (notes), { 166.0f, y, 90.0f, rowHeight }, 13.0f, 400, c.ink);
                draw::wrapped (g, fader, { 264.0f, y, 130.0f, rowHeight }, 13.0f, 400, c.ink, 17.0f,
                               juce::Justification::centredLeft | juce::Justification::verticallyCentred);
                draw::text (g, padText, { 402.0f, y, 176.0f, rowHeight }, 11.0f, 400, c.inkSoft);
                draw::text (g, "drag to daw" + dragMark, { 586.0f, y, 120.0f, rowHeight }, 11.0f, 400, c.orangeInk);
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            selected = e.y / rowStep;
            dragged = false;
            repaint();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragged || e.getDistanceFromDragStart() < 6 || ! juce::isPositiveAndBelow (selected, owner.numRows()))
                return;
            dragged = true;
            const auto file = owner.fileForRow (selected);
            if (file.existsAsFile())
                juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const auto file = owner.fileForRow (e.y / rowStep);
            if (file.existsAsFile())
                file.revealToUser();
        }

        int selected = -1;

    private:
        DeviceTools& owner;
        bool dragged = false;
    };

    //==============================================================================================
    DeviceTools::DeviceTools (PadMirrorProcessor& p, Page pg, std::function<int()> selectedPad) : processor (p), page (pg)
    {
        const bool dev = page == Page::device;
        if (dev)
        {
            sampleLibrary = std::make_unique<DeviceLibrary> (processor, std::move (selectedPad));
            addAndMakeVisible (*sampleLibrary);
        }

        for (int i = 0; i < 9; ++i)
        {
            auto& b = projectButtons[(size_t) i];
            b.setButtonText ("P" + juce::String (i + 1).paddedLeft ('0', 2));
            b.getProperties().set ("radius", 6.0f);
            b.getProperties().set ("fontPx", 16.0f);
            b.getProperties().set ("hint", "open");
            b.setClickingTogglesState (false);
            b.setTooltip ("make project " + juce::String (i + 1) + " active on the device");
            b.onClick = [this, i] { processor.switchDeviceProject (i + 1); };
            addChildComponent (b);
            b.setVisible (dev);
        }

        rows = std::make_unique<Rows> (*this);
        viewport.setViewedComponent (rows.get(), false);
        viewport.setScrollBarsShown (true, false);
        addChildComponent (viewport);
        viewport.setVisible (! dev);

        readButton.setTooltip ("reads the active project from the device again (needs sync)");
        readButton.onClick = [this] { processor.getUploader().requestProjectRead(); };
        addChildComponent (readButton);
        readButton.setVisible (! dev);

        backupProjects.getProperties().set ("kind", "primary");
        backupProjects.onClick = [this] { processor.backupDevice (false); };
        backupAll.onClick = [this] { processor.backupDevice (true); };
        backupProjects.setTooltip ("saves the 9 project files (.tar) to Documents\\TKSounds PadMirror Backups");
        backupAll.setTooltip ("projects + every sample on the device as wav (can take several minutes)");
        openBackups.onClick = [] { auto f = PadMirrorProcessor::getBackupFolder(); f.createDirectory(); f.startAsProcess(); };
        syncTempo.getProperties().set ("kind", "primary");
        syncTempo.setTooltip ("sends the daw tempo to the device and reads the device tempo back (reads and writes the whole project file, so only on click)");
        syncTempo.onClick = [this] { processor.syncTempoNow(); };
        leadState.setInterceptsMouseClicks (false, false);
        restoreButton.setTooltip ("writes a project from a backup back to the device (the current project is saved first);\n"
                                  "backups with samples can also put back missing samples");
        restoreButton.onClick = [this] { showRestoreMenu(); };
        for (auto* b : { &backupProjects, &backupAll, &openBackups, &syncTempo, &leadState, &restoreButton })
        {
            addChildComponent (*b);
            b->setVisible (dev);
        }

        setSize (1068, 656);
        updateBackupInfo();
        refresh();
        startTimer (300);
    }

    DeviceTools::~DeviceTools() = default;

    juce::File DeviceTools::fileForRow (int row)
    {
        if (! juce::isPositiveAndBelow (row, (int) view.patterns.size()))
            return {};
        return pm::ep::writePatternMidi (view, view.patterns[(size_t) row]);
    }

    juce::File DeviceTools::songFile()
    {
        int scenes = 0;
        return pm::ep::writeSongMidi (view, scenes);
    }

    juce::String DeviceTools::songText() const
    {
        if (! view.hasSong)
            return {};
        std::vector<int> order = view.song.order;
        if (order.empty())
            order.push_back (view.song.cursor);
        juce::StringArray parts;
        for (int n : order)
        {
            if (n < 1 || n > (int) view.song.scenes.size())
                continue;
            juce::StringArray names;
            const auto& s = view.song.scenes[(size_t) n - 1];
            for (int grp = 0; grp < 4; ++grp)
                if (s.patterns[(size_t) grp] > 0)
                    names.add (juce::String::charToString ((juce::juce_wchar) pm::groupLetter (grp)) + juce::String (s.patterns[(size_t) grp]).paddedLeft ('0', 2));
            if (! names.isEmpty())
                parts.add (juce::String (n) + ": " + names.joinIntoString (" "));
        }
        return parts.joinIntoString (juce::String::fromUTF8 (" · "));
    }

    void DeviceTools::showRestoreMenu()
    {
        auto folders = PadMirrorProcessor::getBackupFolder().findChildFiles (juce::File::findDirectories, false);
        std::sort (folders.begin(), folders.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName() > b.getFileName(); });

        juce::PopupMenu m;
        m.addSectionHeader ("restore from a backup (newest first)");
        std::vector<juce::File> used;
        for (auto& f : folders)
        {
            juce::Array<int> numbers;
            for (int n = 1; n <= 9; ++n)
                if (f.getChildFile ("P" + juce::String (n).paddedLeft ('0', 2) + ".tar").existsAsFile())
                    numbers.add (n);
            if (numbers.isEmpty())
                continue;
            const int idx = (int) used.size();
            used.push_back (f);
            const bool samples = f.getChildFile ("sounds").isDirectory();
            juce::PopupMenu sub;
            sub.addItem (idx * 100 + 99, "all " + juce::String (numbers.size()) + " projects");
            sub.addSeparator();
            for (int n : numbers)
                sub.addItem (idx * 100 + n, "P" + juce::String (n).paddedLeft ('0', 2) + "...");
            m.addSubMenu (f.getFileName() + (samples ? "  + samples" : ""), sub);
            if (used.size() >= 20)
                break;
        }
        if (used.empty())
            m.addItem (-1, "no backups yet (back up all projects first)", false);

        auto safe = juce::Component::SafePointer<DeviceTools> (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (restoreButton), [safe, used] (int id)
        {
            if (safe == nullptr || id <= 0 || id / 100 >= (int) used.size())
                return;
            safe->confirmRestore (used[(size_t) (id / 100)], id % 100 == 99 ? 0 : id % 100);
        });
    }

    void DeviceTools::confirmRestore (const juce::File& folder, int project)
    {
        const bool samples = folder.getChildFile ("sounds").isDirectory();
        juce::String text;
        if (project == 0)
            text = "overwrites every project on the device with the projects from backup " + folder.getFileName() + ".";
        else
            text = "writes P" + juce::String (project).paddedLeft ('0', 2) + " from backup " + folder.getFileName() + " into the project chosen below.";
        text << "\nthe current projects are saved first (backup folder, \"before restore\"), so this can be undone with another restore."
             << "\nexperimental: uses the same project write as midi -> pattern.";

        restoreWindow = std::make_unique<juce::AlertWindow> ("restore from backup", text, juce::MessageBoxIconType::WarningIcon, this);
        if (project > 0)
        {
            juce::StringArray targets;
            for (int n = 1; n <= 9; ++n)
                targets.add ("into P" + juce::String (n).paddedLeft ('0', 2) + (n == project ? " (same number)" : ""));
            restoreWindow->addComboBox ("target", targets);
            restoreWindow->getComboBoxComponent ("target")->setSelectedItemIndex (project - 1);
        }
        if (samples)
        {
            restoreWindow->addComboBox ("samples", { "also put back missing samples from the backup", "projects only" });
            restoreWindow->getComboBoxComponent ("samples")->setSelectedItemIndex (0);
        }
        restoreWindow->addButton ("restore", 1, juce::KeyPress (juce::KeyPress::returnKey));
        restoreWindow->addButton ("cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

        auto safe = juce::Component::SafePointer<DeviceTools> (this);
        restoreWindow->enterModalState (true, juce::ModalCallbackFunction::create ([safe, folder, project, samples] (int result)
        {
            if (safe == nullptr)
                return;
            auto* w = safe->restoreWindow.get();
            if (result == 1 && w != nullptr)
            {
                std::vector<std::pair<int, int>> list;
                if (project == 0)
                {
                    for (int n = 1; n <= 9; ++n)
                        if (folder.getChildFile ("P" + juce::String (n).paddedLeft ('0', 2) + ".tar").existsAsFile())
                            list.push_back ({ n, n });
                }
                else
                    list.push_back ({ project, w->getComboBoxComponent ("target")->getSelectedItemIndex() + 1 });
                const bool withSamples = samples && w->getComboBoxComponent ("samples")->getSelectedItemIndex() == 0;
                safe->processor.restoreBackup (folder, std::move (list), withSamples);
            }
            safe->restoreWindow.reset();
        }), false);
    }

    void DeviceTools::updateBackupInfo()
    {
        // ostatnia kopia: najnowszy folder z datą w folderze kopii
        const auto folders = PadMirrorProcessor::getBackupFolder().findChildFiles (juce::File::findDirectories, false);
        juce::File latest;
        for (auto& f : folders)
            if (latest == juce::File() || f.getFileName() > latest.getFileName())
                latest = f;
        if (latest == juce::File())
        {
            backupInfo = "no backup yet";
            return;
        }
        const int projects = latest.getNumberOfChildFiles (juce::File::findFiles, "P*.tar");
        const auto sounds = latest.getChildFile ("sounds");
        backupInfo = "last backup: " + latest.getFileName().replaceCharacter ('-', ':').replaceFirstOccurrenceOf (":", "-").replaceFirstOccurrenceOf (":", "-")
                     + juce::String::fromUTF8 (" · ") + juce::String (projects) + (projects == 1 ? " project" : " projects")
                     + (sounds.isDirectory() ? juce::String::fromUTF8 (" · ") + juce::String (sounds.getNumberOfChildFiles (juce::File::findFiles, "*.wav")) + " samples"
                                             : juce::String());
    }

    void DeviceTools::refresh()
    {
        std::vector<uint8_t> tar;
        int number = 0;
        const int version = processor.getUploader().getProjectTar (tar, number);
        const bool sync = processor.isSyncOn();

        if (version != tarVersion)
        {
            tarVersion = version;
            pm::ep::parseProject (tar, number, view);
            songScenes = 0;
            if (view.hasSong)
            {
                std::vector<uint8_t> unused = pm::ep::songToMidi (view.song, view.patterns, view.bpm, songScenes);
                juce::ignoreUnused (unused);
            }
            rows->selected = -1;
            if (number > 0)
                readTime = juce::Time::getCurrentTime().formatted ("%H:%M");
            if (page == Page::device)
                updateBackupInfo();
            repaint();
        }
        projectNumber = number;

        // zajęty / pusty projekt: pady z samplem i patterny (ze skanu biblioteki sampli)
        const auto lib = processor.getUploader().getLibrary();
        for (int i = 0; i < 9; ++i)
        {
            auto& b = projectButtons[(size_t) i];
            b.setEnabled (sync);
            b.setToggleState (i + 1 == number, juce::dontSendNotification);
            const int pads = lib.padsUsed[(size_t) i], pats = lib.patterns[(size_t) i];
            const bool known = sync && pads >= 0 && pats >= 0;
            const bool empty = known && pads == 0 && pats == 0 && ! lib.hasSong[(size_t) i];
            juce::String hint = i + 1 == number ? "active" : ! known ? "open" : empty ? "empty" : "used";
            b.getProperties().set ("hint", hint);
            b.getProperties().set ("faint", empty && i + 1 != number);
            b.setTooltip (! known ? "click: open on the device"
                                  : "P" + juce::String (i + 1) + ": " + juce::String (pads) + " pads with a sample, " + juce::String (pats)
                                    + (pats == 1 ? " pattern" : " patterns") + (lib.hasSong[(size_t) i] ? ", song" : "")
                                    + (empty ? " - empty" : "") + "\nclick: open on the device");
        }
        for (auto* b : { &backupProjects, &backupAll, &syncTempo, &readButton, &restoreButton })
            b->setEnabled (sync);
        leadState.setButtonText (processor.doesDeviceLeadClock() ? "ep leads" : "daw leads");

        rows->setSize (juce::jmax (10, viewport.getWidth() - (numRows() * rowStep > viewport.getHeight() ? viewport.getScrollBarThickness() + 4 : 0)),
                       juce::jmax (1, numRows() * rowStep));
        rows->repaint();
        if (page == Page::device)
            repaint (804, 0, 264, 656);
    }

    void DeviceTools::visibilityChanged()
    {
        if (isVisible() && page == Page::device)
            processor.getUploader().requestSoundList();    // aktualna pamięć sampli po otwarciu zakładki
    }

    void DeviceTools::timerCallback()
    {
        refresh();
        repaint (0, 230, 784, 200);
    }

    void DeviceTools::sendMidi (const juce::File& file)
    {
        if (! processor.isSyncOn())
            return;
        lastMidi = file.getFileName();
        processor.sendMidiToDevicePatterns (file);
        repaint();
    }

    void DeviceTools::mouseDown (const juce::MouseEvent& e)
    {
        songDragged = false;
        if (page == Page::patterns && dropArea.contains (e.getPosition()))
        {
            chooser = std::make_unique<juce::FileChooser> ("midi file -> new patterns on the device", juce::File(), "*.mid;*.midi");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc)
                                  {
                                      if (fc.getResult().existsAsFile())
                                          sendMidi (fc.getResult());
                                  });
        }
    }

    void DeviceTools::mouseDrag (const juce::MouseEvent& e)
    {
        // pasek utworu: przeciągnięcie = cały utwór jako plik .mid
        if (page != Page::patterns || songDragged || songScenes <= 0 || ! songArea.contains (e.getMouseDownPosition())
            || e.getDistanceFromDragStart() < 6)
            return;
        songDragged = true;
        const auto file = songFile();
        if (file.existsAsFile())
            juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
    }

    bool DeviceTools::isInterestedInFileDrag (const juce::StringArray& files)
    {
        if (page != Page::patterns)
            return false;
        for (auto& f : files)
            if (f.endsWithIgnoreCase (".mid") || f.endsWithIgnoreCase (".midi"))
                return true;
        return false;
    }

    void DeviceTools::filesDropped (const juce::StringArray& files, int, int)
    {
        dropHover = false;
        repaint();
        for (auto& f : files)
            if (f.endsWithIgnoreCase (".mid") || f.endsWithIgnoreCase (".midi"))
            {
                sendMidi (juce::File (f));
                break;
            }
    }

    void DeviceTools::paint (juce::Graphics& g)
    {
        if (page == Page::patterns)
            paintPatterns (g);
        else
            paintDevice (g);
    }

    void DeviceTools::paintPatterns (juce::Graphics& g)
    {
        const auto& c = themeOf (*this);
        const bool sync = processor.isSyncOn();

        draw::card (g, { 0.0f, 0.0f, 748.0f, 656.0f }, c.panel);
        const juce::String title = "patterns" + (projectNumber > 0 ? juce::String::fromUTF8 (" · project P") + juce::String (projectNumber).paddedLeft ('0', 2)
                                                                    : juce::String());
        draw::text (g, title, { 16.0f, 18.5f, 400.0f, 27.0f }, 16.0f, 600, c.ink);
        const float infoX = 16.0f + textWidth (font (16.0f, 600), title) + 12.0f;
        const auto st = processor.getUploader().getStatus();
        juce::String info;
        if (! sync)
            info = "turn on sync (settings) to read the device";
        else if (st.syncError)
            info = st.syncText;
        else if (projectNumber > 0)
        {
            info << "read " << readTime << juce::String::fromUTF8 (" · ") << numRows() << (numRows() == 1 ? " pattern" : " patterns");
            if (songScenes > 0)
                info << juce::String::fromUTF8 (" · song: ") << songScenes << (songScenes == 1 ? " scene" : " scenes");
        }
        else
            info = "reading the device...";
        draw::text (g, info, { infoX, 24.5f, 578.0f - infoX, 15.0f }, 12.0f, 400, sync && ! st.syncError ? c.inkSoft : c.orangeInk);

        const struct { const char* name; float x, w; } cols[] = { { "pattern", 26, 70 }, { "bars", 104, 70 }, { "notes", 182, 90 },
                                                                   { "fader steps", 280, 130 }, { "pads", 418, 176 } };
        for (auto& col : cols)
            draw::text (g, col.name, { col.x, 58.0f, col.w, 14.0f }, 11.0f, 400, c.inkSoft);

        if (numRows() == 0)
            draw::wrapped (g, sync ? "no patterns in the active project yet (or not read: click read from device)"
                                   : "the pattern list comes from the device project file - turn on sync in settings",
                           { 26.0f, 96.0f, 680.0f, 40.0f }, 12.0f, 400, c.inkSoft, 17.0f);

        // utwór
        draw::card (g, songArea.toFloat(), c.dark, 6.0f);
        const auto song = songScenes > 0 ? songText() : juce::String ("no song in this project");
        draw::text (g, "song", songArea.toFloat().withTrimmedLeft (12.0f).withWidth (40.0f), 12.0f, 600, c.panel);
        draw::text (g, song, songArea.toFloat().withTrimmedLeft (50.0f).withWidth (520.0f), 12.0f, 400, c.panel);
        if (songScenes > 0)
            draw::text (g, "drag whole song" + dragMark, songArea.toFloat().withTrimmedRight (12.0f), 12.0f, 400, c.orangeLight,
                        juce::Justification::centredRight);

        // midi -> nowy pattern
        draw::card (g, { 768.0f, 0.0f, 300.0f, 656.0f }, c.panel);
        draw::text (g, "midi -> new pattern", { 784.0f, 16.0f, 268.0f, 27.0f }, 16.0f, 600, c.ink);
        draw::dashedBox (g, dropArea.toFloat(), dropHover ? c.orange : c.border, 2.0f, 8.0f, 6.0f);
        draw::wrapped (g, "drop a .mid here\nnotes 36-83 = pads\ncc 102-113 = fader moves", dropArea.toFloat(), 12.0f, 400,
                       c.inkSoft, 18.0f, juce::Justification::centred);
        if (lastMidi.isNotEmpty())
        {
            draw::text (g, "last: " + lastMidi, { 784.0f, 231.0f, 268.0f, 18.0f }, 12.0f, 400, c.ink);
            draw::wrapped (g, st.text, { 784.0f, 249.0f, 268.0f, 36.0f }, 12.0f, 400, st.error ? c.orangeInk : c.ink, 18.0f);
        }
        draw::wrapped (g, "experimental: adds patterns by rewriting the device project - back it up first (device tab).",
                       { 784.0f, 298.0f, 268.0f, 48.0f }, 11.0f, 400, c.orangeInk, 16.0f);
        juce::StringArray cc;
        for (int i = 0; i < 12; ++i)
            cc.add (juce::String (pm::ep::faderParamName (i)).toLowerCase() + " " + juce::String (102 + i));
        draw::wrapped (g, "fader cc: " + cc.joinIntoString (juce::String::fromUTF8 (" · ")), { 784.0f, 560.0f, 268.0f, 80.0f }, 11.0f, 400,
                       c.inkSoft, 16.0f);
    }

    void DeviceTools::paintDevice (juce::Graphics& g)
    {
        const auto& c = themeOf (*this);
        const bool sync = processor.isSyncOn();
        const auto st = processor.getUploader().getStatus();

        // projekty
        draw::card (g, { 0.0f, 0.0f, 784.0f, 135.0f }, c.panel);
        draw::text (g, "projects", { 16.0f, 16.0f, 90.0f, 27.0f }, 16.0f, 600, c.ink);
        const juce::String active = ! sync ? juce::String ("turn on sync (settings) to use the projects")
                                           : (projectNumber > 0 ? "active: P" + juce::String (projectNumber).paddedLeft ('0', 2) : juce::String ("active: -"))
                                             + juce::String::fromUTF8 (" · click to open on the device");
        draw::text (g, active, { 108.0f, 24.0f, 660.0f, 15.0f }, 12.0f, 400, sync ? c.inkSoft : c.orangeInk);

        // kopia zapasowa
        draw::card (g, { 0.0f, 155.0f, 784.0f, 130.0f }, c.panel);
        draw::text (g, "backup", { 16.0f, 171.0f, 200.0f, 27.0f }, 16.0f, 600, c.ink);
        const bool backupBusy = st.busy && st.text.containsIgnoreCase ("backup");
        const bool restoreText = st.syncText.startsWith ("restore");
        draw::text (g, backupBusy ? st.text : restoreText ? st.syncText : backupInfo, { 16.0f, 254.0f, 752.0f, 15.0f }, 12.0f, 400,
                    restoreText && st.syncError ? c.orangeInk : c.inkSoft);


        // urządzenie
        const juce::Rectangle<float> card (804.0f, 0.0f, 264.0f, 656.0f);
        draw::card (g, card, c.panel);
        const float x = 820.0f, w = 232.0f;
        draw::text (g, juce::String (pm::modelLongName (processor.getDeviceModel())).toLowerCase(), { x, 16.0f, w, 27.0f }, 16.0f, 600, c.ink);

        const auto info = processor.getUploader().getDeviceInfo().toLowerCase();
        const auto os = info.contains ("os ") ? info.fromLastOccurrenceOf ("os ", false, false).trim() : juce::String ("-");
        auto& bridge = processor.getBridge();
        const auto port = bridge.getSelectedName().isNotEmpty() ? bridge.getSelectedName() : juce::String ("-");
        const bool clockOn = processor.apvts.getRawParameterValue (pm::param::clockOn)->load() > 0.5f;
        const juce::String clock = processor.doesDeviceLeadClock() ? "ep sends" : clockOn ? "plugin sends" : "off";
        const juce::String syncText = ! sync ? juce::String ("off") : st.syncText.fromFirstOccurrenceOf ("sync: ", false, false);
        const std::pair<const char*, juce::String> items[] = {
            { "os", os }, { "midi in", bridge.isInputOpen() ? port : juce::String ("closed") }, { "midi out", bridge.isOpen() ? port : juce::String ("closed") },
            { "clock", clock }, { "sync", syncText.isNotEmpty() ? syncText : juce::String ("on") }, { "plugin", "padmirror " JucePlugin_VersionString } };
        float y = 55.0f;
        for (auto& [label, value] : items)
        {
            const auto lw = textWidth (font (12.0f), label) + 12.0f;
            draw::text (g, label, { x, y, lw, 15.0f }, 12.0f, 400, c.inkSoft);
            draw::text (g, value, { x + lw, y, w - lw, 15.0f }, 12.0f, 400, c.ink, juce::Justification::centredRight);
            y += 27.0f;
        }
        g.setColour (c.bodyDark);
        g.fillRect (x, 217.0f, w, 1.0f);
        draw::text (g, "tempo", { x, 230.0f, w, 20.0f }, 12.0f, 600, c.ink);
        draw::wrapped (g, processor.doesDeviceLeadClock()
                              ? "the device sends its own clock: the plugin clock is off, the device plays its own tempo."
                              : "sync tempo sends the daw tempo to the device project and reads the device tempo back.",
                       { x, 306.0f, w, 64.0f }, 11.0f, 400, c.inkSoft, 16.0f);

        // podgląd MIDI z urządzenia
        const juce::Rectangle<float> box (x, 572.0f, w, 68.0f);
        draw::card (g, box, c.dark, 6.0f);
        auto lines = processor.getMidiInLines();
        if (lines.isEmpty())
            lines.add ("in: - (play a pad on the device)");
        draw::wrapped (g, lines.joinIntoString ("\n"), box.reduced (10.0f, 2.0f), 11.0f, 400, c.panel, 16.0f,
                       juce::Justification::centredLeft | juce::Justification::verticallyCentred);
    }

    void DeviceTools::resized()
    {
        if (page == Page::patterns)
        {
            readButton.setBounds (590, 16, 142, 32);
            viewport.setBounds (16, 82, 716, 504);
            songArea = { 16, 596, 716, 44 };
            dropArea = { 784, 55, 268, 164 };
        }
        else
        {
            for (int i = 0; i < 9; ++i)
                projectButtons[(size_t) i].setBounds (juce::roundToInt (16.0f + (float) i * 84.4f), 55, 76, 64);
            backupProjects.setBounds (16, 210, 168, 32);
            backupAll.setBounds (194, 210, 150, 32);
            restoreButton.setBounds (354, 210, 120, 32);
            openBackups.setBounds (612, 210, 156, 32);
            syncTempo.setBounds (820, 262, 97, 32);
            leadState.setBounds (925, 262, 127, 32);
            sampleLibrary->setBounds (0, 305, 784, 351);
        }
        refresh();
    }
}
