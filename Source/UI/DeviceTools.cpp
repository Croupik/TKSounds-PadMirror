#include "DeviceTools.h"
#include "MirrorLookAndFeel.h"
#include "PluginProcessor.h"

namespace pm::ui
{
    /** Wiersze: utwór + patterny. Przeciągnięcie wiersza = plik .mid do DAW-a. */
    class DeviceTools::Rows : public juce::Component
    {
    public:
        explicit Rows (DeviceTools& o) : owner (o) {}

        void paint (juce::Graphics& g) override
        {
            const auto& c = themeOf (*this);
            g.setFont (mono (12.0f));
            for (int r = 0; r < owner.numRows(); ++r)
            {
                const juce::Rectangle<int> area (0, r * rowHeight, getWidth(), rowHeight);
                if (r == selected)
                {
                    g.setColour (c.bodyDark.withAlpha (0.35f));
                    g.fillRect (area);
                }
                g.setColour (c.ink);
                g.drawText (owner.rowText (r), area.reduced (8, 0), juce::Justification::centredLeft);
                g.setColour (c.inkSoft);
                g.drawText ("drag >", area.reduced (8, 0), juce::Justification::centredRight);
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            selected = e.y / rowHeight;
            dragged = false;
            repaint();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragged || e.getDistanceFromDragStart() < 6 || selected < 0 || selected >= owner.numRows())
                return;
            dragged = true;
            const auto file = owner.fileForRow (selected);
            if (file.existsAsFile())
                juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const auto file = owner.fileForRow (e.y / rowHeight);
            if (file.existsAsFile())
                file.revealToUser();
        }

        int selected = -1;

    private:
        DeviceTools& owner;
        bool dragged = false;
    };

    //==============================================================================================
    DeviceTools::DeviceTools (PadMirrorProcessor& p) : processor (p)
    {
        auto setup = [this] (juce::Label& l, float size, bool soft)
        {
            l.setFont (mono (size));
            l.setColour (juce::Label::textColourId, soft ? buildTheme.inkSoft : buildTheme.ink);
            l.setMinimumHorizontalScale (0.7f);
            addAndMakeVisible (l);
        };
        setup (title, 14.0f, false);
        setup (status, 11.5f, true);
        setup (hint, 11.0f, true);
        hint.setJustificationType (juce::Justification::topLeft);
        hint.setText ("drag a pattern or the song into the daw (midi, notes 36-83 = pads). "
                      "drop a .mid here to add it as new patterns on the device (experimental: "
                      "rewrites the device project - back it up first).", juce::dontSendNotification);

        for (int i = 0; i < 9; ++i)
        {
            auto& b = projectButtons[(size_t) i];
            b.setButtonText ("p" + juce::String (i + 1));
            b.setClickingTogglesState (false);
            b.setTooltip ("make project " + juce::String (i + 1) + " active on the device");
            b.onClick = [this, i] { processor.switchDeviceProject (i + 1); };
            addAndMakeVisible (b);
        }

        rows = std::make_unique<Rows> (*this);
        viewport.setViewedComponent (rows.get(), false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);

        saveAll.onClick = [this]
        {
            juce::File last;
            for (int r = 0; r < numRows(); ++r)
                if (auto f = fileForRow (r); f.existsAsFile())
                    last = f;
            if (last.existsAsFile())
                last.revealToUser();
        };
        sendClip.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> ("midi file -> new patterns on the device", juce::File(), "*.mid;*.midi");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc)
                                  {
                                      if (fc.getResult().existsAsFile())
                                          sendMidi (fc.getResult());
                                  });
        };
        backupProjects.onClick = [this] { processor.backupDevice (false); };
        backupAll.onClick = [this] { processor.backupDevice (true); };
        backupProjects.setTooltip ("saves the 9 project files (.tar) to Documents\\TKSounds PadMirror Backups");
        backupAll.setTooltip ("projects + every sample on the device as wav (can take several minutes)");
        for (auto* b : { &saveAll, &sendClip, &backupProjects, &backupAll })
            addAndMakeVisible (*b);

        processor.getUploader().requestProjectRead();   // świeże patterny przy otwarciu okna
        setSize (440, 470);
        refresh();
        startTimer (300);
    }

    DeviceTools::~DeviceTools() = default;

    int DeviceTools::numRows() const
    {
        return (songScenes > 0 ? 1 : 0) + (int) view.patterns.size();
    }

    juce::String DeviceTools::rowText (int row) const
    {
        if (songScenes > 0)
        {
            if (row == 0)
                return "song  " + juce::String (songScenes) + (songScenes == 1 ? " scene" : " scenes");
            --row;
        }
        return juce::isPositiveAndBelow (row, (int) view.patterns.size()) ? pm::ep::describePattern (view.patterns[(size_t) row]) : juce::String();
    }

    juce::File DeviceTools::fileForRow (int row)
    {
        if (songScenes > 0)
        {
            if (row == 0)
            {
                int scenes = 0;
                return pm::ep::writeSongMidi (view, scenes);
            }
            --row;
        }
        if (! juce::isPositiveAndBelow (row, (int) view.patterns.size()))
            return {};
        return pm::ep::writePatternMidi (view, view.patterns[(size_t) row]);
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
                // tyle scen, ile zagra utwór (kolejka song albo wybrana scena), bez pustych
                std::vector<uint8_t> unused = pm::ep::songToMidi (view.song, view.patterns, view.bpm, songScenes);
                juce::ignoreUnused (unused);
            }
            rows->selected = -1;
        }

        title.setText (number > 0 ? "device project p" + juce::String (number)
                                        + (view.bpm > 0.0f ? "   " + juce::String (view.bpm, 1) + " bpm" : juce::String())
                                  : juce::String ("device project: -"), juce::dontSendNotification);

        const auto st = processor.getUploader().getStatus();
        status.setText (! sync ? juce::String ("turn on \"sync\" in the plugin to use the device tools")
                               : st.syncText, juce::dontSendNotification);
        status.setColour (juce::Label::textColourId, st.syncError || ! sync ? themeOf (*this).orange : themeOf (*this).inkSoft);

        for (int i = 0; i < 9; ++i)
        {
            auto& b = projectButtons[(size_t) i];
            b.setEnabled (sync);
            b.setToggleState (i + 1 == number, juce::dontSendNotification);
        }
        for (auto* b : { &sendClip, &backupProjects, &backupAll })
            b->setEnabled (sync);
        saveAll.setEnabled (numRows() > 0);

        rows->setSize (juce::jmax (10, viewport.getWidth() - viewport.getScrollBarThickness()), juce::jmax (1, numRows()) * rowHeight);
        rows->repaint();
    }

    void DeviceTools::timerCallback()
    {
        refresh();
    }

    void DeviceTools::sendMidi (const juce::File& file)
    {
        if (! processor.isSyncOn())
            return;
        processor.sendMidiToDevicePatterns (file);
    }

    bool DeviceTools::isInterestedInFileDrag (const juce::StringArray& files)
    {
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
        const auto& c = themeOf (*this);
        g.fillAll (c.body);
        g.setColour (dropHover ? c.orange : c.bodyDark);
        g.drawRect (viewport.getBounds().expanded (1), dropHover ? 2 : 1);
        g.setColour (c.inkSoft);
        g.setFont (mono (11.0f));
        g.drawText ("projects", 12, 40, 100, 14, juce::Justification::centredLeft);
        g.drawText ("patterns -> midi", 12, 96, 200, 14, juce::Justification::centredLeft);
        if (numRows() == 0)
            g.drawText ("no patterns read yet (sync on, project with patterns)", viewport.getBounds().reduced (8),
                        juce::Justification::centred);
    }

    void DeviceTools::resized()
    {
        title.setBounds (12, 8, getWidth() - 24, 24);
        for (int i = 0; i < 9; ++i)
            projectButtons[(size_t) i].setBounds (12 + i * 46, 58, 42, 26);
        viewport.setBounds (12, 114, getWidth() - 24, 200);
        saveAll.setBounds (12, 322, 150, 26);
        sendClip.setBounds (170, 322, getWidth() - 182, 26);
        hint.setBounds (12, 354, getWidth() - 24, 46);
        backupProjects.setBounds (12, 404, 150, 26);
        backupAll.setBounds (170, 404, getWidth() - 182, 26);
        status.setBounds (12, 436, getWidth() - 24, 24);
        refresh();
    }
}
