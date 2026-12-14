#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include "Parameters.h"
#include "Core/PadMap.h"
#include "Core/DeviceModel.h"
#include "Core/OutputRouting.h"
#include "Core/TransportSnapshot.h"
#include "Midi/MidiBridge.h"
#include "Midi/ClockSender.h"
#include "Sampler/SampleLibrary.h"
#include "Sampler/MirrorSampler.h"
#include "Sampler/PreviewPlayer.h"
#include "Device/DeviceLink.h"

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
    pm::DeviceLink& getUploader() noexcept         { return uploader; }

    /** Wgrywa sampel pada do urządzenia (eksperymentalne) - wątek wiadomości. False = pad bez pliku. */
    bool uploadPadToDevice (int pad);
    void trimEditedOnPad (int pad);

    /** Chop: the pad's sample (its trimmed part) cut into slices on this and the following pads
        (transients = cut at hits, otherwise equal parts). Returns a short result text for the window. */
    juce::String chopPad (int pad, bool transients, int count);
    static juce::File getChopFolder();

    // --- kity (wątek wiadomości) ---------------------------------------------------------------------
    /** Pliki / foldery -> pady grupy (perkusja rozpoznana z nazw na stałe miejsca, reszta jak chop). Tekst wyniku. */
    juce::String loadFilesToGroup (const juce::StringArray& paths, int group);
    /** Gotowa lista plików od grupy group w górę (podfolder = nowa grupa, ponad 12 = następna; najwyżej do D). */
    juce::String loadFileList (const juce::Array<juce::File>& files, int group);
    /** Ile sampli zmieści się od grupy group do D (12 na grupę). */
    static int groupCapacity (int group);
    /** Grupa -> kit w folderze kitów (kopie sampli + ustawienia padów). */
    juce::String saveGroupAsKit (int group, const juce::String& name);
    /** Kit -> grupa (zastępuje całą grupę; przy sync sample idą do urządzenia). */
    juce::String applyKit (const juce::File& kitFolder, int group);
    pm::PreviewPlayer& getPreview() noexcept { return preview; }

    /** Fadery grupy w oknie (jak fader urządzenia, działają na dźwięk lustra): wartość 0..127, -1 = wyłączony.
        Okno ustawia, wątek audio stosuje; stan widoczny dla okna (także z CC patternu) w getFader. */
    void setFader (int group, int param, int value) noexcept
    {
        faderRequest[(size_t) (group & 3)][(size_t) juce::jlimit (0, 11, param)].store (juce::jlimit (-1, 127, value) + 1000, std::memory_order_release);
    }
    int getActiveVoices() const noexcept { return activeVoices.load (std::memory_order_relaxed); }
    static constexpr int maxVoices = 64;
    /** Ostatnie komunikaty z urządzenia (MIDI in), najnowszy na końcu (do 3). */
    juce::StringArray getMidiInLines() { getMidiInText(); return midiInLines; }
    int getFader (int group, int param) const noexcept { return faderView[(size_t) (group & 3)][(size_t) juce::jlimit (0, 11, param)].load (std::memory_order_relaxed); }

    // --- narzędzia urządzenia (SysEx, przy włączonym sync; wątek wiadomości, praca w tle) ---------------
    /** Przełącza aktywny projekt urządzenia (1..9). */
    void switchDeviceProject (int number);
    /** Plik MIDI -> nowe patterny w aktywnym projekcie urządzenia (EKSPERYMENT: zapis pliku projektu). */
    void sendMidiToDevicePatterns (const juce::File& midiFile);
    /** Kopia zapasowa: pliki projektów P1..P9 (.tar) i opcjonalnie wszystkie sample (WAV) do folderu z datą. */
    void backupDevice (bool withSamples);
    static juce::File getBackupFolder();
    /** Przywraca projekty z kopii (folder z Pxx.tar): pary {projekt w kopii, projekt docelowy} (1..9). Przed zapisem
        bieżące pliki docelowe idą do folderu "... before restore". withSamples: brakujące sample (pusty slot, do którego
        odwołuje się pad przywróconego projektu) wgrywane z kopii (sounds\NNN nazwa.wav) na ten sam slot. */
    void restoreBackup (const juce::File& folder, std::vector<std::pair<int, int>> projects, bool withSamples);
    bool isSyncOn() const noexcept { return pSync->load() > 0.5f; }
    /** Przycisk "sync tempo": tempo DAW-a -> urządzenie (z odczytem kontrolnym, który pokazuje tempo urządzenia);
        bez tempa DAW-a (standalone) tylko odczyt tempa urządzenia. */
    void syncTempoNow();

    /** Które busy wyjściowe host faktycznie włączył (dla UI). */
    pm::BusMask getEnabledBuses() const;

    /** Dla wyświetlacza (wątek wiadomości). */
    double getHostBpm() const noexcept      { return hostBpm.load (std::memory_order_relaxed); }
    bool isHostPlaying() const noexcept     { return hostPlaying.load (std::memory_order_relaxed); }
    /** Urządzenie samo wysyła zegar - nasz clock jest wtedy wstrzymany. */
    bool doesDeviceLeadClock() const noexcept { return deviceLeadsClock.load (std::memory_order_relaxed); }

    /** Pad kliknięty w oknie: nuta idzie i do urządzenia, i do lustra (wątek wiadomości). */
    void sendUiNote (int note, bool on);

    /** Licznik nut odebranych na każdym padzie - UI porównuje go, żeby błysnąć padem. */
    uint32_t getPadHitCount (int pad) const noexcept { return padHits[(size_t) pad].load (std::memory_order_relaxed); }

    /** Pady zagrane na urządzeniu: licznik i ostatni pad - okno przełącza się na jego grupę. */
    uint32_t getDeviceHitCount() const noexcept { return deviceHits.load (std::memory_order_relaxed); }
    int getLastDevicePad() const noexcept       { return lastDevicePad.load (std::memory_order_relaxed); }

    /** Ostatnie komunikaty z urządzenia (MIDI in) jako tekst do podglądu - tylko wątek wiadomości. */
    juce::String getMidiInText();

private:
    static BusesProperties createBuses();
    void timerCallback() override;

    // --- MIDI do urządzenia (wątek audio) ----------------------------------------------------------
    void emitToDevice (const uint8_t* bytes, int size, int samplePos, int mode, double blockWallMs, double sampleRate);
    void flushHeldNotes (int mode, int channel, double blockWallMs, double sampleRate);
    void processDeviceMidi (const juce::MidiBuffer& in, int numSamples, const pm::TransportState& ts, bool realtime);

    // --- MIDI z urządzenia (wątek MIDI systemu) ------------------------------------------------------
    void handleDeviceInput (const uint8_t* bytes, int size);

    pm::MidiBridge bridge;
    pm::TransportSnapshot transport;
    pm::ClockSender clock { bridge, transport };

    pm::SampleLibrary library;
    pm::MirrorSampler sampler { library };
    pm::PreviewPlayer preview;
    pm::DeviceLink uploader;

    juce::MidiBuffer outMidi, injectedMidi;
    pm::ShortMidiQueue<256> uiNotes;
    std::array<bool, 128> heldNotes {};
    int lastMode = -1, lastChannel = -1;
    bool hostClockPlaying = false;

    pm::ShortMidiQueue<256> midiInQueue;          // pisze wątek MIDI, czyta wątek wiadomości
    pm::ShortMidiQueue<1024> deviceNotes;         // nuty z urządzenia: pisze wątek MIDI, czyta wątek audio
    juce::MidiBuffer deviceMidi, hostFiltered, mirrorMidi;
    std::array<double, 128> deviceNoteMs {};      // wątek audio: kiedy urządzenie zagrało nutę (dla filtra echa)
    std::array<uint8_t, 128> deviceNoteCount {};  // ile nut urządzenia czeka na swoje echo z hosta
    std::array<uint8_t, 128> echoNoteOff {};
    static constexpr double echoWindowMs = 300.0;
    std::atomic<int> lastDevicePad { -1 };
    std::atomic<juce::uint32> lastDeviceClockMs { 0 };   // ostatni clock / start z urządzenia
    std::atomic<bool> deviceLeadsClock { false };
    std::atomic<uint32_t> deviceHits { 0 };
    juce::StringArray midiInLines;                // wątek wiadomości

    std::atomic<float>* pMode = nullptr;
    std::atomic<float>* pChannel = nullptr;
    std::atomic<float>* pClockOn = nullptr;
    std::atomic<float>* pDelay = nullptr;
    std::atomic<float>* pMonitor = nullptr;
    std::atomic<float>* pLevel = nullptr;
    std::atomic<float>* pMultiOut = nullptr;
    std::atomic<float>* pSync = nullptr;
    std::atomic<float>* pAutoSend = nullptr;
    std::atomic<float>* pModel = nullptr;

public:
    int getDeviceModel() const noexcept { return juce::jlimit (0, 2, juce::roundToInt (pModel->load())); }

private:

    // auto send: ostatnio widziana ścieżka pliku każdego pada (wątek wiadomości)
    std::array<juce::String, pm::numPads> autoSendPaths;
    bool autoSendReady = false;

    // gain / pitch / pan pada -> urządzenie (sync w obie strony): wysyłane, gdy zmiana w oknie ustoi się ~0,4 s
    struct PadKnobs
    {
        float gain = 0.0f, pitch = 0.0f, pan = 0.0f;
        bool operator== (const PadKnobs& o) const noexcept { return gain == o.gain && pitch == o.pitch && pan == o.pan; }
    };
    std::array<PadKnobs, pm::numPads> knobsSent, knobsSeen;
    std::array<int, pm::numPads> knobsSeenTick {};
    PadKnobs knobsOf (int pad) const;
    void checkKnobSend();

    // tempo DAW-a -> projekt w urządzeniu: wysyłane po zmianie tempa w DAW, gdy ustoi się ~1 s
    float tempoSeen = 0.0f, tempoSent = 0.0f;
    int tempoSeenTick = 0;
    void checkTempoSend();
    void checkAutoSend();
    std::array<std::atomic<float>*, pm::numGroups> pMute {}, pSolo {};

    std::atomic<double> hostBpm { 120.0 };
    std::atomic<bool> hostPlaying { false };
    std::array<std::atomic<uint32_t>, pm::numPads> padHits {};
    std::array<std::array<std::atomic<int>, 12>, 4> faderRequest {};   // 0 = brak, 1000 + wartość = żądanie z okna
    std::array<std::array<std::atomic<int>, 12>, 4> faderView {};
    std::atomic<int> activeVoices { 0 };

    struct PendingDevice { bool valid = false; juce::String identifier, name; bool autoDetect = true; };
    juce::SpinLock pendingDeviceLock;
    PendingDevice pendingDevice;

    int lastModeSeenByTimer = -1;
    int timerTicks = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PadMirrorProcessor)
};
