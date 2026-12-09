// PadMirrorProbe - sprawdzenie urządzenia na sprzęcie (bez DAW-a).
//
//   PadMirrorProbe listen <sekundy>      podgląd MIDI z urządzenia
//   PadMirrorProbe notes                 wysyła nuty (różne kanały / grupy) i mierzy dźwięk z wejścia USB audio urządzenia
//   PadMirrorProbe fx                    gra pad i zmienia CC 12 / 13 - mierzy, czy dźwięk się zmienia
//   PadMirrorProbe ep-info               SysEx: aktywny projekt, zajęte sloty sampli (tylko odczyt)
//   PadMirrorProbe ep-meta <fid> [klucz] SysEx: metadane węzła
//   PadMirrorProbe ep-upload <wav|tone> <slot> [--overwrite]   wgrywa sampel do slotu (domyślnie tylko do wolnego)
//   PadMirrorProbe ep-assign <pad 0-47> <slot>   przypisuje slot do pada w aktywnym projekcie
//   PadMirrorProbe ep-play <slot>        odsłuch slotu + pomiar USB audio;  pad <nuta> = uderzenie pada + pomiar
//   PadMirrorProbe clock                 wysyła start + zegar 120 BPM przez 4 s i stop, nasłuchując wejścia
//
// Urządzenie rozpoznawane po nazwie (jak w pluginie).

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_events/juce_events.h>
#include "Midi/MidiBridge.h"
#include "Device/EpFileClient.h"
#include "Device/EpAudio.h"
#include "Device/DeviceLink.h"
#include <set>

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

namespace
{
    // --- system plików urządzenia przez SysEx (wgrywanie sampli) -------------------------------------
    int runEp (const juce::String& mode, int argc, char* argv[])
    {
        auto arg = [&] (int i) { return argc > i ? juce::String::fromUTF8 (argv[i]) : juce::String(); };
        auto check = [] (const juce::Result& r, const juce::String& what)
        {
            log ((r.wasOk() ? "ok    " : "BŁĄD  ") + what + (r.wasOk() ? juce::String() : ": " + r.getErrorMessage()));
            return r.wasOk();
        };

        pm::ep::EpFileClient ep;
        if (! check (ep.open(), "otwarcie portów"))
            return 1;
        log ("urządzenie: " + ep.getDeviceName());

        if (! check (ep.preflight (1200), "brak pętli błędu"))
            return 1;

        int chunk = 0;
        if (! check (ep.init (false, &chunk), "file init (porcja " + juce::String (chunk) + ")"))
            return 1;

        if (mode == "ep-info")
        {
            int fid = 0;
            if (check (ep.activeProjectFid (fid), "aktywny projekt"))
                log ("  aktywny projekt: fid " + juce::String (fid) + " = P" + juce::String ((fid - 3000) / 1000 + 1));

            std::vector<pm::ep::Node> sounds;
            if (check (ep.listSounds (sounds), "lista sampli"))
            {
                log ("  zajęte sloty: " + juce::String ((int) sounds.size()));
                std::set<int> used;
                for (auto& n : sounds)
                    used.insert (n.fid);
                for (size_t i = 0; i < sounds.size(); ++i)
                    if (i < 8 || i + 4 >= sounds.size())
                        log ("    " + juce::String (sounds[i].fid).paddedLeft ('0', 3) + "  " + juce::String (sounds[i].size) + " B  flags "
                             + juce::String::toHexString (sounds[i].flags) + "  " + juce::String (sounds[i].name));
                for (int s = 1; s <= 999; ++s)
                    if (used.count (s) == 0) { log ("  pierwszy wolny slot: " + juce::String (s)); break; }
                if (! sounds.empty())
                {
                    std::string json;
                    if (check (ep.getMetadata (sounds.front().fid, {}, json), "metadane slotu " + juce::String (sounds.front().fid)))
                        log ("    " + juce::String (json));
                }
            }
            return 0;
        }

        if (mode == "ep-meta")
        {
            std::string json;
            if (check (ep.getMetadata (arg (2).getIntValue(), arg (3).toStdString(), json), "metadane " + arg (2)))
                log ("  " + juce::String (json));
            return 0;
        }

        if (mode == "ep-upload")
        {
            // ep-upload <plik.wav | tone> <slot> [--overwrite]
            const int slot = arg (3).getIntValue();
            std::vector<pm::ep::Node> sounds;
            if (! check (ep.listSounds (sounds), "lista sampli"))
                return 1;
            for (auto& n : sounds)
                if (n.fid == slot && arg (4) != "--overwrite")
                {
                    log ("slot " + juce::String (slot) + " jest zajęty (" + juce::String (n.name) + ") - przerwano");
                    return 1;
                }

            std::vector<uint8_t> pcm;
            std::string name;
            if (arg (2) == "tone")
            {
                juce::AudioBuffer<float> b (1, 48000);
                for (int i = 0; i < b.getNumSamples(); ++i)
                    b.setSample (0, i, 0.7f * std::sin (juce::MathConstants<float>::twoPi * 440.0f * (float) i / 48000.0f)
                                         * std::exp (-3.0f * (float) i / 48000.0f));
                pcm = pm::ep::makeDevicePcm (b, 48000.0);
                name = "pm test tone";
            }
            else
            {
                juce::String err;
                const juce::File f (juce::File::getCurrentWorkingDirectory().getChildFile (arg (2)));
                pcm = pm::ep::makeDevicePcm (f, err);
                if (pcm.empty()) { log (err); return 1; }
                name = f.getFileNameWithoutExtension().toStdString();
            }

            const double t0 = juce::Time::getMillisecondCounterHiRes();
            int lastPct = -1;
            const auto r = ep.writeSound (slot, pcm, name, [&] (float f)
            {
                const int pct = (int) (f * 10.0f) * 10;
                if (pct != lastPct) { lastPct = pct; log ("  " + juce::String (pct) + " %"); }
            });
            check (r, "upload " + juce::String ((int) pcm.size()) + " B do slotu " + juce::String (slot) + " w "
                          + juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) * 0.001, 2) + " s");

            std::string json;
            if (check (ep.getMetadata (slot, {}, json), "metadane slotu"))
                log ("  " + juce::String (json));
            return r.wasOk() ? 0 : 1;
        }

        if (mode == "ep-assign")
        {
            // ep-assign <pad 0..47> <slot>
            int fid = 0;
            if (! check (ep.activeProjectFid (fid), "aktywny projekt"))
                return 1;
            const int pad = arg (2).getIntValue(), slot = arg (3).getIntValue();
            const int padFileId = pm::ep::padFid (fid, pad);
            std::string before, after;
            ep.getMetadata (padFileId, {}, before);
            log ("  pad fid " + juce::String (padFileId) + " przed: " + juce::String (before));
            const auto r = ep.assignPad (fid, pad, slot);
            check (r, "przypisanie pada " + juce::String (pad) + " -> slot " + juce::String (slot));
            ep.getMetadata (padFileId, {}, after);
            log ("  po: " + juce::String (after));
            return r.wasOk() ? 0 : 1;
        }

        if (mode == "ep-name")
        {
            // ep-name <slot> <json>: zapis metadanych slotu (diagnostyka długości)
            const juce::String json = arg (3);
            check (ep.init (true), "init zapis");
            check (ep.setMetadata (arg (2).getIntValue(), json.toStdString()), "metadane (" + juce::String (json.length()) + " B)");
            std::string out;
            ep.getMetadata (arg (2).getIntValue(), "name", out);
            log ("  " + juce::String (out));
            return 0;
        }

        if (mode == "ep-unnamed")
        {
            // sloty bez nazwy (nazwa = nazwa węzła "NNN.pcm") - np. po nieudanym zapisie metadanych
            std::vector<pm::ep::Node> sounds;
            if (! check (ep.listSounds (sounds), "lista sampli"))
                return 1;
            for (auto& n : sounds)
            {
                std::string json;
                ep.getMetadata (n.fid, {}, json);
                const auto name = pm::ep::jsonString (json, "name");
                if (name.empty() || name == n.name)
                    log ("  " + juce::String (n.fid) + "  " + juce::String ((int) n.size) + " B  " + juce::String (json).substring (0, 160));
            }
            return 0;
        }

        if (mode == "ep-pads")
        {
            int fid = 0;
            if (! check (ep.activeProjectFid (fid), "aktywny projekt"))
                return 1;
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            juce::String line;
            for (int pad = 0; pad < pm::numPads; ++pad)
            {
                int slot = 0;
                ep.padSlot (fid, pad, slot);
                line << juce::String::charToString ((juce::juce_wchar) pm::groupLetter (pm::groupOfPad (pad))) << pm::padLabel (pm::indexInGroup (pad))
                     << "=" << slot << "  ";
                if (pm::indexInGroup (pad) == pm::padsPerGroup - 1) { log ("  " + line); line.clear(); }
            }
            log ("  48 padów w " + juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) * 0.001, 2) + " s");
            return 0;
        }

        if (mode == "ep-get")
        {
            // ep-get <slot> <plik.wav>: pobiera sampel ze slotu
            const int slot = arg (2).getIntValue();
            std::string json;
            if (! check (ep.getMetadata (slot, {}, json), "metadane slotu"))
                return 1;
            log ("  " + juce::String (json));
            std::vector<uint8_t> pcm;
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            if (! check (ep.readFile (slot, pcm), "odczyt " + juce::String ((int) pcm.size()) + " B"))
                return 1;
            log ("  " + juce::String ((int) pcm.size()) + " B w " + juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) * 0.001, 2) + " s");
            const juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (arg (3)));
            const int ch = (int) pm::ep::jsonNumber (json, "channels", 1);
            const int sr = (int) pm::ep::jsonNumber (json, "samplerate", pm::ep::deviceSampleRate);
            check (pm::ep::writeDeviceWav (out, pcm, ch, sr) ? juce::Result::ok() : juce::Result::fail ("zapis"), "wav " + out.getFullPathName());
            return 0;
        }

        if (mode == "ep-events")
        {
            // ep-events <s>: nasłuch zdarzeń systemu plików (zmień coś na urządzeniu)
            juce::CriticalSection cs;
            juce::StringArray lines;
            ep.onUnsolicited = [&] (const uint8_t* d, size_t n)
            {
                juce::String t = juce::String::toHexString (d, (int) juce::jmin<size_t> (n, 12));
                if (n > 9)
                {
                    const auto raw = pm::ep::unpack7 (d + 9, n - 9);
                    juce::String txt;
                    for (auto b : raw) txt << (b >= 0x20 && b < 0x7F ? juce::String::charToString ((juce::juce_wchar) b) : juce::String ("."));
                    t << "  | " << txt;
                }
                const juce::ScopedLock sl (cs);
                lines.add (t);
            };
            for (int i = 0; i < arg (2).getIntValue() * 5; ++i)
            {
                juce::Thread::sleep (200);
                const juce::ScopedLock sl (cs);
                for (auto& l : lines) log ("  ev: " + l);
                lines.clear();
            }
            return 0;
        }

        if (mode == "ep-delete-test")
        {
            // ep-delete-test <slot> [nazwa]: usuwa slot tylko, jeśli to ton testowy albo sampel o podanej nazwie (własny test)
            const int slot = arg (2).getIntValue();
            std::string json;
            if (! check (ep.getMetadata (slot, "name", json), "nazwa slotu") || (json.find ("pm test tone") == std::string::npos && json.find ("pm_test_pad") == std::string::npos
                    && (arg (3).isEmpty() || json.find ("\"" + arg (3).toStdString() + "\"") == std::string::npos)))
            {
                log ("slot " + juce::String (slot) + " to nie ton testowy (" + juce::String (json) + ") - nie usuwam");
                return 1;
            }
            std::vector<uint8_t> p;
            return check (ep.request ({ 0x06, (uint8_t) (slot >> 8), (uint8_t) (slot & 0xFF) }, p), "usunięcie slotu " + juce::String (slot)) ? 0 : 1;
        }

        log ("nieznany tryb: " + mode);
        return 1;
    }
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::String mode = argc > 1 ? juce::String (argv[1]) : "notes";

    if (mode == "ep-pad")
    {
        // ep-pad <tone.wav do utworzenia> <pad 0-47>: cała ścieżka pluginu (DeviceLink) - plik -> wolny slot -> pad
        const juce::File wav (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[2])));
        {
            juce::AudioBuffer<float> b (2, 44100);
            for (int i = 0; i < b.getNumSamples(); ++i)
                for (int c = 0; c < 2; ++c)
                    b.setSample (c, i, 0.6f * std::sin (juce::MathConstants<float>::twoPi * 220.0f * (float) i / 44100.0f)
                                         * std::exp (-2.0f * (float) i / 44100.0f));
            wav.deleteFile();
            juce::WavAudioFormat fmt;
            std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (new juce::FileOutputStream (wav), 44100.0, 2, 24, {}, 0));
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }

        pm::DeviceLink up;
        pm::DeviceLink::Job job;
        job.pad = juce::String (argv[3]).getIntValue();
        job.file = wav;
        up.enqueue (job);
        juce::String last;
        for (int i = 0; i < 600; ++i)
        {
            juce::Thread::sleep (100);
            const auto st = up.getStatus();
            const auto line = st.text + (st.busy ? "  " + juce::String (juce::roundToInt (st.progress * 100.0f)) + " %" : juce::String());
            if (line != last) { log ("  " + line); last = line; }
            if (! st.busy && i > 5 && st.queued == 0 && (st.error || ! up.takeUploaded().empty() || st.text.startsWith ("pad")))
                break;
        }
        return 0;
    }

    if (mode.startsWith ("ep-") && mode != "ep-play")
        return runEp (mode, argc, argv);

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
    else if (mode == "ep-play")
    {
        // ep-play <slot>: odsłuch slotu przez SysEx (bez nut) + pomiar USB audio
        pm::ep::EpFileClient ep;
        auto r = ep.open();
        if (r.wasOk()) r = ep.init (false);
        meter.take();
        sleepMs (400);
        const float floor = meter.take();
        if (r.wasOk()) r = ep.play (juce::String (argv[2]).getIntValue());
        sleepMs (1200);
        log ("play slot " + juce::String (argv[2]) + ": " + (r.wasOk() ? juce::String ("ok") : r.getErrorMessage())
             + "  cisza " + db (floor) + " dB -> " + db (meter.take()) + " dB");
    }
    else if (mode == "pad")
    {
        // pad <nuta>: jedno uderzenie na kanale 1 + pomiar
        hit (1, juce::String (argv[2]).getIntValue(), 600);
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
