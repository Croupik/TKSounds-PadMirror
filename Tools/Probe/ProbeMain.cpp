// PadMirrorProbe - sprawdzenie urządzenia na sprzęcie (bez DAW-a).
//
//   PadMirrorProbe listen <sekundy>      podgląd MIDI z urządzenia
//   PadMirrorProbe notes                 wysyła nuty (różne kanały / grupy) i mierzy dźwięk z wejścia USB audio urządzenia
//   PadMirrorProbe fx                    gra pad i zmienia CC 12 / 13 - mierzy, czy dźwięk się zmienia
//   PadMirrorProbe clock                 wysyła start + zegar 120 BPM przez 4 s i stop, nasłuchując wejścia
//
// Urządzenie rozpoznawane po nazwie (jak w pluginie).

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_events/juce_events.h>
#include "Midi/MidiBridge.h"

namespace
{
    void log (const juce::String& s) { std::cout << s.toStdString() << std::endl; }

    juce::String describe (const juce::MidiMessage& m)
    {
        if (m.isNoteOn())          return "note on  " + juce::String (m.getNoteNumber()) + " vel " + juce::String (m.getVelocity()) + " ch" + juce::String (m.getChannel());
        if (m.isNoteOff())         return "note off " + juce::String (m.getNoteNumber()) + " ch" + juce::String (m.getChannel());
        if (m.isController())      return "cc " + juce::String (m.getControllerNumber()) + " = " + juce::String (m.getControllerValue()) + " ch" + juce::String (m.getChannel());
        if (m.isProgramChange())   return "program " + juce::String (m.getProgramChangeNumber()) + " ch" + juce::String (m.getChannel());
        if (m.isMidiStart())       return "start";
        if (m.isMidiStop())        return "stop";
        if (m.isMidiContinue())    return "continue";
        if (m.isSongPositionPointer()) return "song position " + juce::String (m.getSongPositionPointerMidiBeat());
        if (m.isSysEx())           return "sysex " + juce::String (m.getSysExDataSize()) + " B";
        return "raw " + juce::String::toHexString (m.getRawData(), m.getRawDataSize());
    }

    struct InputLog : juce::MidiInputCallback
    {
        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m) override
        {
            if (m.isMidiClock()) { ++clocks; return; }
            if (m.isActiveSense()) return;
            const juce::ScopedLock sl (lock);
            lines.add (juce::String (juce::Time::getMillisecondCounterHiRes() * 0.001 - t0, 3) + "  " + describe (m) + "   [" + juce::String::toHexString (m.getRawData(), m.getRawDataSize()) + "]");
        }
        void flush()
        {
            const juce::ScopedLock sl (lock);
            for (auto& l : lines) log ("  in: " + l);
            lines.clear();
        }
        juce::CriticalSection lock;
        juce::StringArray lines;
        std::atomic<int> clocks { 0 };
        double t0 = juce::Time::getMillisecondCounterHiRes() * 0.001;
    };

    struct Meter : juce::AudioIODeviceCallback
    {
        void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut,
                                               int n, const juce::AudioIODeviceCallbackContext&) override
        {
            float p = 0.0f;
            for (int c = 0; c < numIn; ++c)
                if (in[c] != nullptr)
                    for (int i = 0; i < n; ++i)
                        p = juce::jmax (p, std::abs (in[c][i]));
            float prev = peak.load();
            while (p > prev && ! peak.compare_exchange_weak (prev, p)) {}
            for (int c = 0; c < numOut; ++c)
                if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);
        }
        void audioDeviceAboutToStart (juce::AudioIODevice*) override {}
        void audioDeviceStopped() override {}
        float take() { return peak.exchange (0.0f); }
        std::atomic<float> peak { 0.0f };
    };

    juce::String db (float p) { return p <= 1.0e-6f ? juce::String ("  -inf") : juce::String (juce::Decibels::gainToDecibels (p), 1).paddedLeft (' ', 6); }

    void sleepMs (int ms) { juce::Thread::sleep (ms); }
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::String mode = argc > 1 ? juce::String (argv[1]) : "notes";

    // --- MIDI ----------------------------------------------------------------------------------------
    juce::MidiDeviceInfo outInfo, inInfo;
    for (auto& d : juce::MidiOutput::getAvailableDevices())
    {
        log ("midi out: " + d.name);
        if (outInfo.identifier.isEmpty() && pm::MidiBridge::looksLikeTargetDevice (d.name)) outInfo = d;
    }
    for (auto& d : juce::MidiInput::getAvailableDevices())
    {
        log ("midi in:  " + d.name);
        if (inInfo.identifier.isEmpty() && pm::MidiBridge::looksLikeTargetDevice (d.name)) inInfo = d;
    }

    InputLog inLog;
    std::unique_ptr<juce::MidiInput> in;
    if (inInfo.identifier.isNotEmpty())
    {
        in = juce::MidiInput::openDevice (inInfo.identifier, &inLog);
        log (in != nullptr ? "otwarte wejście: " + inInfo.name : "NIE DA SIĘ otworzyć wejścia: " + inInfo.name);
        if (in) in->start();
    }

    std::unique_ptr<juce::MidiOutput> out;
    if (outInfo.identifier.isNotEmpty())
    {
        out = juce::MidiOutput::openDevice (outInfo.identifier);
        log (out != nullptr ? "otwarte wyjście: " + outInfo.name : "NIE DA SIĘ otworzyć wyjścia: " + outInfo.name);
    }

    if (mode == "listen")
    {
        const int seconds = argc > 2 ? juce::String (argv[2]).getIntValue() : 60;
        for (int s = 0; s < seconds * 5; ++s)
        {
            sleepMs (200);
            inLog.flush();
        }
        log ("clock ticks: " + juce::String (inLog.clocks.load()));
        return 0;
    }

    if (out == nullptr)
        return 1;

    // --- audio z urządzenia ----------------------------------------------------------------------------
    juce::AudioDeviceManager adm;
    Meter meter;
    juce::String audioName;
    for (auto* type : adm.getAvailableDeviceTypes())
    {
        if (type->getTypeName() != "Windows Audio")
            continue;
        type->scanForDevices();
        for (auto& name : type->getDeviceNames (true))
        {
            log ("audio in: " + name);
            if (audioName.isEmpty() && pm::MidiBridge::looksLikeTargetDevice (name)) audioName = name;
        }
        adm.setCurrentAudioDeviceType (type->getTypeName(), true);
    }

    if (audioName.isNotEmpty())
    {
        juce::AudioDeviceManager::AudioDeviceSetup setup;
        adm.initialise (2, 2, nullptr, false);
        setup = adm.getAudioDeviceSetup();
        setup.inputDeviceName = audioName;
        setup.useDefaultInputChannels = true;
        const auto err = adm.setAudioDeviceSetup (setup, true);
        log (err.isEmpty() ? "nagrywam z: " + audioName : "audio błąd: " + err);
        adm.addAudioCallback (&meter);
    }
    else
        log ("brak wejścia audio urządzenia - pomiar dźwięku niemożliwy");

    sleepMs (800);

    auto hit = [&] (int channel, int note, int holdMs = 400) -> float
    {
        meter.take();
        sleepMs (400);
        const float floor = meter.take();
        out->sendMessageNow (juce::MidiMessage::noteOn (channel, note, (juce::uint8) 110));
        sleepMs (holdMs);
        out->sendMessageNow (juce::MidiMessage::noteOff (channel, note));
        sleepMs (300);
        const float p = meter.take();
        inLog.flush();
        log ("  ch" + juce::String (channel).paddedLeft ('0', 2) + " note " + juce::String (note) + ":  cisza " + db (floor) + " dB  ->  " + db (p) + " dB");
        return p;
    };

    if (mode == "notes")
    {
        log ("--- nuty: pad '.' każdej grupy na kanale 1 ---");
        for (int note : { 36, 48, 60, 72 })
            hit (1, note);

        log ("--- nuta 36 na kanałach 1..16 ---");
        for (int ch = 1; ch <= 16; ++ch)
            hit (ch, 36, 250);
    }
    else if (mode == "note")
    {
        const int note = argc > 2 ? juce::String (argv[2]).getIntValue() : 36;
        log ("--- nuta " + juce::String (note) + " na kanałach 1..16 ---");
        for (int ch = 1; ch <= 16; ++ch)
            hit (ch, note, 250);
    }
    else if (mode == "fx")
    {
        log ("--- FX: CC12/13 w trakcie dźwięku (porównaj poziomy) ---");
        for (int v : { 0, 64, 127 })
        {
            out->sendMessageNow (juce::MidiMessage::controllerEvent (1, 12, v));
            out->sendMessageNow (juce::MidiMessage::controllerEvent (1, 13, v));
            sleepMs (100);
            log ("cc12/13 = " + juce::String (v));
            hit (1, 36, 600);
        }
        out->sendMessageNow (juce::MidiMessage::controllerEvent (1, 12, 64));
        out->sendMessageNow (juce::MidiMessage::controllerEvent (1, 13, 64));
    }
    else if (mode == "clock")
    {
        log ("--- start + zegar 120 BPM przez 4 s, potem stop ---");
        out->sendMessageNow (juce::MidiMessage::midiStart());
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 4 * 48; ++i)
        {
            while (juce::Time::getMillisecondCounterHiRes() < t0 + i * (500.0 / 24.0)) juce::Thread::yield();
            out->sendMessageNow (juce::MidiMessage::midiClock());
        }
        out->sendMessageNow (juce::MidiMessage::midiStop());
        sleepMs (300);
        log ("szczyt audio w czasie zegara: " + db (meter.take()) + " dB");
        inLog.flush();
    }

    adm.removeAudioCallback (&meter);
    adm.closeAudioDevice();
    return 0;
}
