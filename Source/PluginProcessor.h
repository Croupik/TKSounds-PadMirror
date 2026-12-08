#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include "Parameters.h"
#include "Core/PadMap.h"
#include "Core/OutputRouting.h"
#include "Core/TransportSnapshot.h"
#include "Core/KnobPickup.h"
#include "Midi/MidiBridge.h"
#include "Midi/ClockSender.h"
#include "Sampler/SampleLibrary.h"
#include "Sampler/MirrorSampler.h"
#include "Device/IDeviceSampleUploader.h"

class PadMirrorProcessor : public juce::AudioProcessor,
                           private juce::Timer
{
public:
    PadMirrorProcessor();
    ~PadMirrorProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    pm::MidiBridge& getBridge() noexcept               { return bridge; }
    const pm::ClockSender& getClock() const noexcept   { return clock; }
    pm::SampleLibrary& getLibrary() noexcept           { return library; }
    pm::IDeviceSampleUploader& getUploader() noexcept  { return *uploader; }

    /** Które busy wyjściowe host faktycznie włączył (dla UI). */
    pm::BusMask getEnabledBuses() const;

    /** Dla wyświetlacza (wątek wiadomości). */
    double getHostBpm() const noexcept      { return hostBpm.load (std::memory_order_relaxed); }
    bool isHostPlaying() const noexcept     { return hostPlaying.load (std::memory_order_relaxed); }

    /** Pad kliknięty w oknie: nuta idzie i do urządzenia, i do lustra (wątek wiadomości). */
    void sendUiNote (int note, bool on);

    /** Licznik nut odebranych na każdym padzie - UI porównuje go, żeby błysnąć padem. */
    uint32_t getPadHitCount (int pad) const noexcept { return padHits[(size_t) pad].load (std::memory_order_relaxed); }

    /** Pady zagrane na urządzeniu: licznik i ostatni pad - okno przełącza się na jego grupę. */
    uint32_t getDeviceHitCount() const noexcept { return deviceHits.load (std::memory_order_relaxed); }
    int getLastDevicePad() const noexcept       { return lastDevicePad.load (std::memory_order_relaxed); }

    /** Ostatnie komunikaty z urządzenia (MIDI in) jako tekst do podglądu - tylko wątek wiadomości. */
    juce::String getMidiInText();

    /** Stan gałki X (0) / Y (1) urządzenia: 0 = nie ruszana, 1 = czeka na przejęcie, 2 = steruje. */
    int getKnobState (int knob) const noexcept { return knobState[(size_t) (knob & 1)].load (std::memory_order_relaxed); }

private:
    static BusesProperties createBuses();
    void timerCallback() override;

    // --- MIDI do urządzenia (wątek audio) ----------------------------------------------------------
    void emitToDevice (const uint8_t* bytes, int size, int samplePos, int mode, double blockWallMs, double sampleRate);
    void flushHeldNotes (int mode, int channel, double blockWallMs, double sampleRate);
    void processDeviceMidi (const juce::MidiBuffer& in, int numSamples, const pm::TransportState& ts, bool realtime);

    // --- MIDI z urządzenia (wątek MIDI systemu) ------------------------------------------------------
    void handleDeviceInput (const uint8_t* bytes, int size);
    void applyKnobs();   // wątek wiadomości (timer)

    pm::MidiBridge bridge;
    pm::TransportSnapshot transport;
    pm::ClockSender clock { bridge, transport };

    pm::SampleLibrary library;
    pm::MirrorSampler sampler { library };
    std::unique_ptr<pm::IDeviceSampleUploader> uploader;

    juce::MidiBuffer outMidi, injectedMidi;
    pm::ShortMidiQueue<256> uiNotes;
    std::array<bool, 128> heldNotes {};
    int lastMode = -1, lastChannel = -1, lastFxX = -1, lastFxY = -1;
    uint32_t lastConnectionGeneration = 0;
    bool hostClockPlaying = false;
    bool lastPlaying = false;

    // Gałki X / Y urządzenia: przejęcie (chronione pickupLock), wartość czekająca na timer, stan dla UI.
    juce::SpinLock pickupLock;
    std::array<pm::KnobPickup, 2> pickups;
    std::array<std::atomic<int>, 2> pendingKnob { { -1, -1 } };
    std::array<std::atomic<int>, 2> knobState { { 0, 0 } };
    uint32_t pickupGeneration = 0;
    bool lastPickupEnabled = true;

    pm::ShortMidiQueue<256> midiInQueue;          // pisze wątek MIDI, czyta wątek wiadomości
    pm::ShortMidiQueue<1024> deviceNotes;         // nuty z urządzenia: pisze wątek MIDI, czyta wątek audio
    juce::MidiBuffer deviceMidi, hostFiltered, mirrorMidi;
    std::array<double, 128> deviceNoteMs {};      // wątek audio: kiedy urządzenie zagrało nutę (dla filtra echa)
    std::array<uint8_t, 128> deviceNoteCount {};  // ile nut urządzenia czeka na swoje echo z hosta
    std::array<uint8_t, 128> echoNoteOff {};
    static constexpr double echoWindowMs = 300.0;
    std::atomic<int> lastDevicePad { -1 };
    std::atomic<uint32_t> deviceHits { 0 };
    juce::StringArray midiInLines;                // wątek wiadomości

    std::atomic<float>* pMode = nullptr;
    std::atomic<float>* pChannel = nullptr;
    std::atomic<float>* pClockOn = nullptr;
    std::atomic<float>* pFxX = nullptr;
    std::atomic<float>* pFxY = nullptr;
    std::atomic<float>* pProgramChange = nullptr;
    std::atomic<float>* pDelay = nullptr;
    std::atomic<float>* pMonitor = nullptr;
    std::atomic<float>* pLevel = nullptr;
    std::atomic<float>* pKeysMode = nullptr;
    std::atomic<float>* pKeysPad = nullptr;
    std::atomic<float>* pMultiOut = nullptr;
    std::atomic<float>* pPickup = nullptr;
    std::array<std::atomic<float>*, pm::numGroups> pMute {}, pSolo {};

    std::atomic<double> hostBpm { 120.0 };
    std::atomic<bool> hostPlaying { false };
    std::array<std::atomic<uint32_t>, pm::numPads> padHits {};

    struct PendingDevice { bool valid = false; juce::String identifier, name; bool autoDetect = true; };
    juce::SpinLock pendingDeviceLock;
    PendingDevice pendingDevice;

    int lastModeSeenByTimer = -1;
    int timerTicks = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PadMirrorProcessor)
};
