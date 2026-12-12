#include "DevicePanel.h"
#include "MirrorLookAndFeel.h"
#include "Parameters.h"

namespace pm::ui
{
    namespace
    {
        constexpr int autoId = 1, noneId = 2, firstPortId = 10;
    }

    DevicePanel::DevicePanel (MidiBridge& b, juce::AudioProcessorValueTreeState& s) : bridge (b), apvts (s)
    {

        mode.addItemList ({ "off", "port", "host (daw)" }, 1);
        mode.setTooltip (juce::String::fromUTF8 ("port: the plugin opens the device port itself (with clock)\n"
                                                 "host: midi goes from the plugin to the DAW (VST3, no clock)"));
        mode.onChange = [this] { setParam (param::bridgeMode, (float) (mode.getSelectedId() - 1)); };
        addAndMakeVisible (mode);

        for (int ch = 1; ch <= 16; ++ch)
            channel.addItem (juce::String (ch).paddedLeft ('0', 2), ch);
        channel.setTooltip (juce::String::fromUTF8 ("midi channel - must match the device setting"));
        channel.onChange = [this] { setParam (param::midiChannel, (float) channel.getSelectedId()); };
        addAndMakeVisible (channel);

        port.onChange = [this]
        {
            const int id = port.getSelectedId();
            if (id == autoId)
                bridge.restoreSelection ({}, {}, true);
            else if (id == noneId)
                bridge.selectDevice ({});
            else if (id >= firstPortId && id - firstPortId < shownIds.size())
                bridge.selectDevice (shownIds[id - firstPortId]);
            update();
        };
        addAndMakeVisible (port);


        update();
    }

    void DevicePanel::setParam (const juce::String& id, float plainValue)
    {
        if (auto* p = apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
            p->endChangeGesture();
        }
    }

    void DevicePanel::rebuildDevices()
    {
        const auto list = bridge.getDevices();
        juce::StringArray ids;
        for (auto& d : list)
            ids.add (d.identifier);

        const auto selected = bridge.getSelectedIdentifier();
        const bool autoMode = bridge.getAutoDetect();
        const auto selection = selected + (autoMode ? "*" : "");

        if (ids == shownIds && selection == shownSelection && port.getNumItems() > 0)
            return;

        shownIds = ids;
        shownSelection = selection;

        port.clear (juce::dontSendNotification);
        port.addItem ("auto", autoId);
        port.addItem ("none", noneId);
        port.addSeparator();
        for (int i = 0; i < list.size(); ++i)
            port.addItem (list[i].name.toLowerCase() + (MidiBridge::looksLikeTargetDevice (list[i].name) ? "  *" : ""),
                          firstPortId + i);

        const int idx = ids.indexOf (selected);
        if (idx >= 0)
            port.setSelectedId (firstPortId + idx, juce::dontSendNotification);
        else
            port.setSelectedId (autoMode ? autoId : noneId, juce::dontSendNotification);
    }

    void DevicePanel::update()
    {
        rebuildDevices();

        mode.setSelectedId ((int) apvts.getRawParameterValue (param::bridgeMode)->load() + 1, juce::dontSendNotification);
        channel.setSelectedId ((int) apvts.getRawParameterValue (param::midiChannel)->load(), juce::dontSendNotification);
        port.setEnabled ((int) apvts.getRawParameterValue (param::bridgeMode)->load() == param::bridgeDirect);

        const auto st = bridge.getStatus();
        const bool problem = st.state == MidiBridge::State::busy || st.state == MidiBridge::State::missing;
        const auto& colours = themeOf (*this);
        status.setColour (juce::Label::textColourId, problem ? colours.orange : colours.inkSoft);

        if (status.getText() != st.message)
        {
            status.setText (st.message, juce::dontSendNotification);
            status.setTooltip (st.message);
        }

        if (midiInText != nullptr)
        {
            const auto text = midiInText();
            if (midiIn.getText() != text)
                midiIn.setText (text, juce::dontSendNotification);
        }
    }

    void DevicePanel::paint (juce::Graphics& g)
    {
        // wiersze ustawień jak w makiecie: etykieta 12 px (110 px), pole od 120 px, co 44 px
        const auto& c = themeOf (*this);
        const char* labels[] = { "midi out", "channel", "port" };
        for (int i = 0; i < 3; ++i)
            draw::text (g, labels[i], { 0.0f, (float) i * 44.0f, 110.0f, 32.0f }, 12.0f, 400, c.inkSoft);
    }

    void DevicePanel::resized()
    {
        const int x = 120, w = getWidth() - 120;
        mode.setBounds (x, 0, w, 32);
        channel.setBounds (x, 44, w, 32);
        port.setBounds (x, 88, w, 32);
    }
}
