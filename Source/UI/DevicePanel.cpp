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
        for (auto* l : { &modeLabel, &portLabel, &channelLabel })
        {
            l->setFont (mono (11.5f));
            l->setColour (juce::Label::textColourId, colours::inkSoft);
            addAndMakeVisible (*l);
        }
        modeLabel.setText ("midi out", juce::dontSendNotification);
        portLabel.setText ("port", juce::dontSendNotification);
        channelLabel.setText ("ch", juce::dontSendNotification);

        mode.addItemList ({ "off", "port", "host" }, 1);
        mode.setTooltip (juce::String::fromUTF8 ("port: plugin sam otwiera port urządzenia (z zegarem)\n"
                                                 "host: midi wychodzi z pluginu do DAW-a (VST3 bez zegara)"));
        mode.onChange = [this] { setParam (param::bridgeMode, (float) (mode.getSelectedId() - 1)); };
        addAndMakeVisible (mode);

        for (int ch = 1; ch <= 16; ++ch)
            channel.addItem (juce::String (ch).paddedLeft ('0', 2), ch);
        channel.setTooltip (juce::String::fromUTF8 ("kanał midi - musi się zgadzać z ustawieniem w urządzeniu"));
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

        status.setFont (mono (11.5f));
        status.setJustificationType (juce::Justification::topLeft);
        status.setMinimumHorizontalScale (1.0f);
        addAndMakeVisible (status);

        midiIn.setFont (mono (11.0f));
        midiIn.setColour (juce::Label::textColourId, colours::inkSoft);
        midiIn.setMinimumHorizontalScale (0.7f);
        midiIn.setTooltip (juce::String::fromUTF8 ("ostatnie komunikaty z urządzenia (midi in) - przekręć gałkę x / y,\n"
                                                   "żeby sprawdzić, czy urządzenie wysyła cc12 / cc13"));
        addAndMakeVisible (midiIn);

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
        status.setColour (juce::Label::textColourId, problem ? colours::orange : colours::inkSoft);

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

    void DevicePanel::resized()
    {
        auto r = getLocalBounds();

        auto line1 = r.removeFromTop (24);
        modeLabel.setBounds (line1.removeFromLeft (62));
        mode.setBounds (line1.removeFromLeft (76));
        line1.removeFromLeft (10);
        channelLabel.setBounds (line1.removeFromLeft (24));
        channel.setBounds (line1.removeFromLeft (56));
        r.removeFromTop (6);

        auto line2 = r.removeFromTop (24);
        portLabel.setBounds (line2.removeFromLeft (62));
        port.setBounds (line2);
        r.removeFromTop (4);

        midiIn.setBounds (r.removeFromBottom (16));
        status.setBounds (r);
    }
}
