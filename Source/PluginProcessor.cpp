#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Sampler/SampleChopper.h"
#include "Sampler/Kits.h"
#include "Core/ClockMath.h"
#include "Midi/PreciseTime.h"
#include "Device/EpFileClient.h"
#include "Device/EpPatternIO.h"
#include "Device/EpAudio.h"
#include <set>

namespace
{
    const juce::Identifier deviceTag ("Device"), idAttr ("identifier"), nameAttr ("name"), autoAttr ("autoDetect");
}

PadMirrorProcessor::BusesProperties PadMirrorProcessor::createBuses()
{
    auto props = BusesProperties().withOutput ("main", juce::AudioChannelSet::stereo(), true);

    for (int i = 1; i <= pm::numAuxOutputs; ++i)
        props = props.withOutput ("out " + juce::String (i), juce::AudioChannelSet::stereo(), true);

    return props;
}

PadMirrorProcessor::PadMirrorProcessor()
    : AudioProcessor (createBuses()),
      apvts (*this, nullptr, "PadMirror", pm::param::createLayout())
{
    using namespace pm::param;
    for (auto& g : faderView)
        for (auto& v : g)
            v.store (-1);
    pMode          = apvts.getRawParameterValue (bridgeMode);
    pChannel       = apvts.getRawParameterValue (midiChannel);
    pClockOn       = apvts.getRawParameterValue (clockOn);
    pDelay         = apvts.getRawParameterValue (mirrorDelayMs);
    pMonitor       = apvts.getRawParameterValue (monitorDevice);
    pLevel         = apvts.getRawParameterValue (mirrorLevel);
    pMultiOut      = apvts.getRawParameterValue (multiOut);
    pSync          = apvts.getRawParameterValue (deviceSync);
    pAutoSend      = apvts.getRawParameterValue (autoSend);
    pModel         = apvts.getRawParameterValue (deviceModel);

    for (int g = 0; g < pm::numGroups; ++g)
    {
        pMute[(size_t) g] = apvts.getRawParameterValue (mute (g));
        pSolo[(size_t) g] = apvts.getRawParameterValue (solo (g));
    }

    for (auto* b : { &outMidi, &injectedMidi, &deviceMidi, &hostFiltered, &mirrorMidi })
        b->ensureSize (8192);
    deviceNoteMs.fill (-1.0e9);

    bridge.setInputHandler ([this] (const uint8_t* bytes, int size) { handleDeviceInput (bytes, size); });
    bridge.refresh();
    clock.start();
    startTimer (25);
}

PadMirrorProcessor::~PadMirrorProcessor()
{
    stopTimer();
    bridge.stopInput();    // handler wejścia używa pól procesora niszczonych przed mostem

    // Nuty, które zostały wciśnięte w urządzeniu, wyłączamy bezpośrednio (wątek audio już nie działa).
    if (lastMode == pm::param::bridgeDirect && bridge.isOpen())
        for (int n = 0; n < 128; ++n)
            if (heldNotes[(size_t) n])
            {
                const uint8_t off[3] { (uint8_t) (0x80 | (lastChannel - 1)), (uint8_t) n, 0 };
                bridge.sendNow (off, 3);
            }

    clock.stop();
}

void PadMirrorProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    for (auto* b : { &outMidi, &injectedMidi, &deviceMidi, &hostFiltered, &mirrorMidi })
        b->ensureSize ((size_t) juce::jmax (8192, samplesPerBlock * 16));
    sampler.prepare (sampleRate);
    preview.prepare (sampleRate);
}

void PadMirrorProcessor::sendUiNote (int note, bool on)
{
    pm::ShortMidi m;
    m.bytes[0] = on ? 0x90 : 0x80;
    m.bytes[1] = (uint8_t) juce::jlimit (0, 127, note);
    m.bytes[2] = on ? 100 : 0;
    m.size = 3;
    uiNotes.push (m);
}

pm::BusMask PadMirrorProcessor::getEnabledBuses() const
{
    pm::BusMask mask {};

    for (int i = 0; i < pm::numOutputBuses && i < getBusCount (false); ++i)
        if (auto* bus = getBus (false, i))
            mask[(size_t) i] = bus->isEnabled() && bus->getNumberOfChannels() == 2;

    return mask;
}

void PadMirrorProcessor::releaseResources() {}

bool PadMirrorProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (! layouts.inputBuses.isEmpty() && ! layouts.getMainInputChannelSet().isDisabled())
        return false;

    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    for (int i = 1; i < layouts.outputBuses.size(); ++i)
    {
        const auto& set = layouts.outputBuses.getReference (i);
        if (! set.isDisabled() && set != juce::AudioChannelSet::stereo())
            return false;
    }

    return true;
}

//==================================================================================================
void PadMirrorProcessor::timerCallback()
{
    // Tryb MIDI out: port otwarty tylko w trybie "port" (w trybie "host" zwalniamy go dla DAW-a).
    {
        PendingDevice pd;
        {
            const juce::SpinLock::ScopedLockType sl (pendingDeviceLock);
            std::swap (pd, pendingDevice);
        }
        if (pd.valid)
            bridge.restoreSelection (pd.identifier, pd.name, pd.autoDetect);
    }

    const int mode = (int) pMode->load();
    if (mode != lastModeSeenByTimer)
    {
        lastModeSeenByTimer = mode;
        bridge.setPortWanted (mode == pm::param::bridgeDirect);
        bridge.setInputWanted (mode != pm::param::bridgeOff);
    }

    // Zakończone uploady do urządzenia: slot zapisany przy padzie, lustro w częstotliwości urządzenia.
    for (const auto& r : uploader.takeUploaded())
    {
        auto& s = library.settings (r.pad);
        s.deviceSlot = r.slot;
        s.character = 1;    // 46.9k - urządzenie przelicza wgrany sampel do 46 875 Hz
    }

    // Sync z urządzenia: pady aktywnego projektu -> lustro (sampel z pamięci podręcznej + gain / pitch / pan / gate).
    {
        std::array<int, pm::numPads> mirrorSlots {};
        for (int pad = 0; pad < pm::numPads; ++pad)
            mirrorSlots[(size_t) pad] = library.getPadInfo (pad).state == pm::SampleLibrary::PadState::empty
                                            ? 0 : library.settings (pad).deviceSlot.load();
        // (pierwsza sekunda: host mógł jeszcze nie wczytać stanu sesji)
        uploader.setSysexProduct (pm::modelSysexProduct (getDeviceModel()));
        uploader.setSyncEnabled (pSync->load() > 0.5f && timerTicks > 40, mirrorSlots, bridge.getStatus().deviceName);
    }

    for (const auto& pl : uploader.takePulled())
    {
        auto& s = library.settings (pl.pad);
        if (pl.slot == 0)
        {
            library.clearPad (pl.pad);
            s.deviceSlot = 0;
            autoSendPaths[(size_t) pl.pad].clear();    // pusty pad z urządzenia nie wraca do urządzenia
            continue;
        }

        if (pl.newSample)
            library.loadFile (pl.pad, pl.file);
        s.deviceSlot = pl.slot;
        s.character = 0;     // sampel pochodzi już z urządzenia (46 875 Hz, 16 bit)
        s.gainDb = juce::jlimit (-48.0f, 12.0f, pl.gainDb);
        s.pitch = juce::jlimit (-24.0f, 24.0f, pl.pitch);
        s.pan = pl.pan;
        s.gate = pl.gate ? 1 : 0;
        s.attack = pl.attack;
        s.release = pl.release;
        s.choke = pl.choke ? 1 : 0;
        s.trimStart = pl.trimStart;
        s.trimEnd = pl.trimEnd;
        knobsSent[(size_t) pl.pad] = knobsSeen[(size_t) pl.pad] = knobsOf (pl.pad);   // z urządzenia - nie odsyłamy
        library.sendChangeMessage();
    }

    checkAutoSend();
    checkKnobSend();
    checkTempoSend();

    // Urządzenie prowadzi (samo wysyła zegar): clock pluginu wyłączony na stałe - przy włączonym urządzenie
    // resetowało się przy zapisie nagrywanego patternu (test użytkownika 2026-12-10, mimo wstrzymanego zegara).
    if (deviceLeadsClock.load (std::memory_order_relaxed) && pClockOn->load() > 0.5f)
        if (auto* p = apvts.getParameter (pm::param::clockOn))
            p->setValueNotifyingHost (0.0f);

    // Lista portów / podłączenie / ponowienie otwarcia co 2 s.
    if (++timerTicks % 80 == 0)
        bridge.refresh();
}

//==================================================================================================
void PadMirrorProcessor::handleDeviceInput (const uint8_t* bytes, int size)
{
    if (size >= 1 && (bytes[0] == 0xF8 || bytes[0] == 0xFA || bytes[0] == 0xFB))
        lastDeviceClockMs.store (juce::Time::getMillisecondCounter(), std::memory_order_relaxed);   // urządzenie prowadzi zegar

    if (size >= 1 && (bytes[0] == 0xFA || bytes[0] == 0xFB))
        uploader.setDeviceTransport (true);     // play na urządzeniu: sync nie odpytuje urządzenia do stopu
    else if (size >= 1 && bytes[0] == 0xFC)
        uploader.setDeviceTransport (false);

    if (size < 1 || size > 3 || bytes[0] >= 0xF8)
        return;    // zegar / active sensing z urządzenia i sysex pomijamy

    pm::ShortMidi m;
    m.size = (uint8_t) size;
    for (int i = 0; i < size; ++i)
        m.bytes[i] = bytes[i];
    midiInQueue.push (m);

    const int type = bytes[0] & 0xF0;

    if (size == 3 && (type == 0x90 || type == 0x80))
    {
        m.sendAtMs = pm::hiResNowMs();
        deviceNotes.push (m);    // pady / sekwencer urządzenia -> lustro (wątek audio)
    }
}
bool PadMirrorProcessor::uploadPadToDevice (int pad)
{
    if (! pm::isValidPad (pad))
        return false;

    const auto info = library.getPadInfo (pad);
    const juce::File file (info.path);
    if (info.path.isEmpty() || ! file.existsAsFile())
        return false;

    pm::DeviceLink::Job job;
    job.pad = pad;
    job.file = file;
    job.preferredSlot = library.settings (pad).deviceSlot.load();
    job.deviceName = bridge.getStatus().deviceName;
    job.trimStart = library.settings (pad).trimStart.load();
    job.trimEnd = library.settings (pad).trimEnd.load();
    const auto k = knobsOf (pad);
    job.writeSettings = true;       // gain / pitch / pan z okna idą razem z samplem
    job.gainDb = k.gain;
    job.pitch = k.pitch;
    job.pan = k.pan;
    knobsSent[(size_t) pad] = knobsSeen[(size_t) pad] = k;
    uploader.enqueue (job);
    return true;
}

PadMirrorProcessor::PadKnobs PadMirrorProcessor::knobsOf (int pad) const
{
    const auto& s = library.settings (pad);
    return { s.gainDb.load(), s.pitch.load(), s.pan.load() };
}

void PadMirrorProcessor::checkTempoSend()
{
    // Tylko zmiana tempa w DAW idzie do urządzenia (otwarcie sesji / włączenie sync niczego nie nadpisuje,
    // tempo zmienione na urządzeniu zostaje, dopóki tempo DAW-a się nie zmieni).
    const float host = (float) (std::round (getHostBpm() * 100.0) / 100.0);
    const bool enabled = pSync->load() > 0.5f && timerTicks > 40 && host >= 20.0f && host <= 400.0f;
    if (! enabled)
    {
        tempoSeen = tempoSent = host;
        return;
    }
    if (! (tempoSent >= 20.0f && tempoSent <= 400.0f))
    {
        // DAW dopiero podał tempo (start, otwarcie sesji): to nie zmiana tempa, nic nie wysyłamy
        tempoSeen = tempoSent = host;
        return;
    }
    if (host != tempoSeen)
    {
        tempoSeen = host;
        tempoSeenTick = timerTicks;
        return;
    }
    if (host == tempoSent || timerTicks - tempoSeenTick < 40)
        return;

    tempoSent = host;
    uploader.requestTempo (host);
}

void PadMirrorProcessor::checkKnobSend()
{
    // Gain / pitch / pan zmienione w oknie (gałki, suwaki) -> ten sam pad w urządzeniu. Wysyłamy dopiero, gdy
    // wartość ustoi się ~0,4 s (przeciąganie gałki nie zalewa urządzenia). Przy otwarciu sesji tylko zapamiętujemy.
    const bool enabled = pSync->load() > 0.5f && timerTicks > 40;
    for (int pad = 0; pad < pm::numPads; ++pad)
    {
        const auto k = knobsOf (pad);
        auto& seen = knobsSeen[(size_t) pad];
        auto& sent = knobsSent[(size_t) pad];
        if (! enabled)
        {
            seen = sent = k;
            continue;
        }
        if (! (k == seen))
        {
            seen = k;
            knobsSeenTick[(size_t) pad] = timerTicks;
            continue;
        }
        if (k == sent || timerTicks - knobsSeenTick[(size_t) pad] < 16)
            continue;

        sent = k;
        const auto& s = library.settings (pad);
        if (s.deviceSlot.load() <= 0 || library.getPadInfo (pad).state != pm::SampleLibrary::PadState::loaded)
            continue;

        pm::DeviceLink::Job job;
        job.pad = pad;
        job.trimOnly = true;
        job.writeTrim = false;
        job.writeSettings = true;
        job.preferredSlot = s.deviceSlot.load();
        job.deviceName = bridge.getStatus().deviceName;
        job.gainDb = k.gain;
        job.pitch = k.pitch;
        job.pan = k.pan;
        uploader.enqueue (job);
    }
}

void PadMirrorProcessor::trimEditedOnPad (int pad)
{
    // Trim edited in the window: a pad that is on the device (slot known) gets the same trim there (auto send).
    if (! pm::isValidPad (pad) || pSync->load() < 0.5f)
        return;
    const auto& s = library.settings (pad);
    if (s.deviceSlot.load() <= 0 || library.getPadInfo (pad).state != pm::SampleLibrary::PadState::loaded)
        return;

    pm::DeviceLink::Job job;
    job.pad = pad;
    job.trimOnly = true;
    job.preferredSlot = s.deviceSlot.load();
    job.deviceName = bridge.getStatus().deviceName;
    job.trimStart = s.trimStart.load();
    job.trimEnd = s.trimEnd.load();
    uploader.enqueue (job);
}

void PadMirrorProcessor::checkAutoSend()
{
    // Auto send: plik wczytany na pad w oknie (przeciągnięcie, load, przywrócenie) idzie sam do urządzenia.
    // Nie wysyłamy: przy otwarciu sesji (pierwszy przebieg tylko zapamiętuje ścieżki), sampli pobranych
    // z urządzenia (pamięć podręczna sync) ani plików, których nie udało się wczytać.
    if (timerTicks < 40)
        return;    // host mógł jeszcze nie wczytać stanu sesji

    const auto cache = pm::DeviceLink::getCacheFolder();
    const bool enabled = pSync->load() > 0.5f;    // jeden przełącznik sync = w obie strony

    for (int pad = 0; pad < pm::numPads; ++pad)
    {
        const auto info = library.getPadInfo (pad);
        if (info.state == pm::SampleLibrary::PadState::loading)
            continue;    // poczekaj na wynik wczytania

        const auto path = info.state == pm::SampleLibrary::PadState::loaded ? info.path : juce::String();
        if (path == autoSendPaths[(size_t) pad])
            continue;

        const bool hadSample = autoSendPaths[(size_t) pad].isNotEmpty();
        autoSendPaths[(size_t) pad] = path;
        if (! autoSendReady || ! enabled)
            continue;

        if (path.isNotEmpty() && ! juce::File (path).isAChildOf (cache))
            uploadPadToDevice (pad);
        else if (path.isEmpty() && hadSample && info.state == pm::SampleLibrary::PadState::empty)
        {
            // pad wyczyszczony w lustrze (clear) -> pusty także w urządzeniu
            library.settings (pad).deviceSlot = 0;
            pm::DeviceLink::Job job;
            job.pad = pad;
            job.clearOnly = true;
            job.deviceName = bridge.getStatus().deviceName;
            uploader.enqueue (job);
        }
    }

    autoSendReady = true;
}

juce::String PadMirrorProcessor::getMidiInText()
{
    while (auto* m = midiInQueue.peek())
    {
        const uint8_t st = m->bytes[0];
        const int type = st & 0xF0;
        const auto d1 = juce::String (m->size > 1 ? (int) m->bytes[1] : 0).paddedLeft ('0', 3);
        const auto d2 = juce::String (m->size > 2 ? (int) m->bytes[2] : 0).paddedLeft ('0', 3);
        juce::String line;

        if (type == 0xB0)      line = "cc" + juce::String ((int) m->bytes[1]) + "=" + d2;
        else if (type == 0x90) line = "note " + d1 + " v" + d2;
        else if (type == 0x80) line = "off " + d1;
        else if (type == 0xC0) line = "prog " + d1;
        else                   line = "0x" + juce::String::toHexString ((int) st);

        if (st < 0xF0)
            line << " ch" << juce::String ((st & 0x0F) + 1).paddedLeft ('0', 2);

        midiInLines.add (line);
        midiInQueue.pop();
    }

    while (midiInLines.size() > 3)
        midiInLines.remove (0);

    if (! bridge.isInputOpen())
        return bridge.getInputMessage();

    return midiInLines.isEmpty() ? juce::String ("in: -") : "in: " + midiInLines.joinIntoString (" | ");
}

//==================================================================================================
void PadMirrorProcessor::emitToDevice (const uint8_t* bytes, int size, int samplePos, int mode,
                                       double blockWallMs, double sampleRate)
{
    if (mode == pm::param::bridgeDirect)
    {
        pm::ShortMidi m;
        m.size = (uint8_t) size;
        for (int i = 0; i < size && i < 3; ++i)
            m.bytes[i] = bytes[i];
        m.sendAtMs = blockWallMs + samplePos * 1000.0 / sampleRate;
        bridge.enqueue (m);
    }
    else if (mode == pm::param::bridgeHost)
    {
        outMidi.addEvent (bytes, size, samplePos);
    }
}

void PadMirrorProcessor::flushHeldNotes (int mode, int channel, double blockWallMs, double sampleRate)
{
    if (channel < 1)
        return;

    for (int n = 0; n < 128; ++n)
    {
        if (! heldNotes[(size_t) n])
            continue;

        heldNotes[(size_t) n] = false;
        const uint8_t off[3] { (uint8_t) (0x80 | (channel - 1)), (uint8_t) n, 0 };
        emitToDevice (off, 3, 0, mode, blockWallMs, sampleRate);
    }
}

void PadMirrorProcessor::processDeviceMidi (const juce::MidiBuffer& in, int numSamples,
                                            const pm::TransportState& ts, bool realtime)
{
    using namespace pm::param;

    const double sr = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
    const double wall = ts.blockWallMs;
    int mode = juce::jlimit (0, 2, (int) pMode->load());
    const int channel = juce::jlimit (1, 16, (int) pChannel->load());
    // Urządzenie samo wysyła zegar (prowadzi, np. ustawienie 102): nasz zegar wróciłby do niego jako drugi
    // i urządzenie resetuje się przy zapisie nagrywanego patternu - wtedy nie wysyłamy clocka ani start / stop.
    const auto deviceClock = lastDeviceClockMs.load (std::memory_order_relaxed);
    const bool deviceLeads = deviceClock != 0 && juce::Time::getMillisecondCounter() - deviceClock < 2000;
    deviceLeadsClock.store (deviceLeads, std::memory_order_relaxed);
    const bool clockEnabled = pClockOn->load() > 0.5f && ! deviceLeads;

    // Bezpośredni port tylko w czasie rzeczywistym (eksport offline nie może grać urządzeniem).
    if (mode == bridgeDirect && ! realtime)
        mode = bridgeOff;

    if (mode != lastMode || channel != lastChannel)
    {
        flushHeldNotes (lastMode, lastChannel, wall, sr);   // żadna nuta nie zawiśnie w urządzeniu

        if (lastMode == bridgeHost && hostClockPlaying)
        {
            const uint8_t stopByte = pm::midibytes::stop;
            outMidi.addEvent (&stopByte, 1, 0);
            hostClockPlaying = false;
        }

        lastMode = mode;
        lastChannel = channel;
    }

    clock.setActive (mode == bridgeDirect);
    clock.setClockEnabled (clockEnabled);

    if (mode == bridgeOff)
        return;

    const uint8_t status = (uint8_t) (channel - 1);

    // Nuty i kontrolery z toru DAW-a -> urządzenie, na wybranym kanale (bez program change)
    for (const auto meta : in)
    {
        const auto* raw = meta.data;
        const int size = meta.numBytes;

        if (size < 1 || raw[0] < 0x80 || raw[0] >= 0xF0)
            continue;    // tylko komunikaty kanałowe (sysex / realtime z toru nie idą dalej)

        const uint8_t type = raw[0] & 0xF0;

        if (type == 0xC0)
            continue;

        uint8_t bytes[3] { (uint8_t) (type | status), size > 1 ? raw[1] : (uint8_t) 0, size > 2 ? raw[2] : (uint8_t) 0 };
        const int outSize = (type == 0xC0 || type == 0xD0) ? 2 : 3;
        const int pos = juce::jlimit (0, juce::jmax (0, numSamples - 1), meta.samplePosition);

        if (type == 0x90 && bytes[2] > 0)
            heldNotes[(size_t) (bytes[1] & 0x7F)] = true;
        else if (type == 0x80 || (type == 0x90 && bytes[2] == 0))
            heldNotes[(size_t) (bytes[1] & 0x7F)] = false;

        emitToDevice (bytes, outSize, pos, mode, wall, sr);
    }

    // Zegar w trybie "przez hosta": takty w MidiBuffer z dokładnością do próbki.
    // (VST3 nie przenosi komunikatów systemowych realtime - wtedy zegar działa tylko w trybie "port".)
    if (mode == bridgeHost)
    {
        const bool playing = clockEnabled && ts.playing && ts.ppqValid;

        if (playing && ! hostClockPlaying)
        {
            const uint8_t b = pm::midibytes::start;
            outMidi.addEvent (&b, 1, 0);
        }
        else if (! playing && hostClockPlaying)
        {
            const uint8_t b = pm::midibytes::stop;
            outMidi.addEvent (&b, 1, 0);
        }

        hostClockPlaying = playing;

        if (playing)
            pm::forEachTickInBlock (ts.ppq, ts.bpm, sr, numSamples, [this] (int offset)
            {
                const uint8_t b = pm::midibytes::clock;
                outMidi.addEvent (&b, 1, offset);
            });
    }
}

void PadMirrorProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& hostMidi)
{
    juce::ScopedNoDenormals noDenormals;

    // Nuty z kliknięć w pady okna dokładamy do wejścia (bufor przygotowany wcześniej - bez alokacji).
    juce::MidiBuffer* input = &hostMidi;
    if (uiNotes.peek() != nullptr)
    {
        injectedMidi.clear();
        injectedMidi.addEvents (hostMidi, 0, -1, 0);
        while (auto* m = uiNotes.peek())
        {
            injectedMidi.addEvent (m->bytes, m->size, 0);
            uiNotes.pop();
        }
        input = &injectedMidi;
    }
    const juce::MidiBuffer& midi = *input;

    pm::TransportState ts;
    ts.blockWallMs = pm::hiResNowMs();

    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            ts.playing = pos->getIsPlaying();

            if (auto ppq = pos->getPpqPosition())
            {
                ts.ppq = *ppq;
                ts.ppqValid = true;
            }

            if (auto bpm = pos->getBpm())
                if (*bpm > 1.0)
                    ts.bpm = *bpm;
        }
    }

    const bool realtime = ! isNonRealtime();

    pm::TransportState published = ts;
    if (! realtime)
        published.playing = false;
    transport.write (published);

    hostBpm.store (ts.bpm, std::memory_order_relaxed);
    if (hostPlaying.exchange (ts.playing, std::memory_order_relaxed) != ts.playing || ts.playing)
        uploader.noteDeviceActivity();   // DAW gra (clock do urządzenia): sync stoi do stopu (i chwilę po nim)

    // --- nuty z urządzenia (pady / sekwencer urządzenia) -------------------------------------------------
    // Grają lustro, ale nie wracają do urządzenia. Gdy DAW też podaje wejście urządzenia na ten tor
    // (np. żeby nagrać pattern w piano rollu), ta sama nuta przyjdzie drugi raz z hosta - pomijamy ją,
    // inaczej urządzenie zagrałoby ją podwójnie. Od systemu 2.6 urządzenie wysyła i pady na żywo, i pattern
    // jako nuty z mapy padów (36-83), więc nuta = pad.
    deviceMidi.clear();
    while (auto* m = deviceNotes.peek())
    {
        const uint8_t bytes[3] { m->bytes[0], m->bytes[1], m->bytes[2] };
        const int note = bytes[1] & 0x7F;
        const bool on = (bytes[0] & 0xF0) == 0x90 && bytes[2] > 0;

        if (on)
        {
            deviceNoteMs[(size_t) note] = m->sendAtMs;
            deviceNoteCount[(size_t) note] = (uint8_t) juce::jmin (16, deviceNoteCount[(size_t) note] + 1);
        }

        deviceMidi.addEvent (bytes, 3, 0);
        deviceNotes.pop();
    }

    hostFiltered.clear();
    bool filtered = false;
    for (const auto meta : midi)
    {
        const auto* raw = meta.data;
        const int type = meta.numBytes >= 3 ? (raw[0] & 0xF0) : 0;
        const int note = meta.numBytes >= 2 ? (raw[1] & 0x7F) : 0;

        if (type == 0x90 && raw[2] > 0)
        {
            const double since = ts.blockWallMs - deviceNoteMs[(size_t) note];
            if (since >= echoWindowMs)
                deviceNoteCount[(size_t) note] = 0;     // stare nuty urządzenia bez echa (DAW ich nie podaje)

            if (since >= -50.0 && since < echoWindowMs && deviceNoteCount[(size_t) note] > 0)
            {
                if (--deviceNoteCount[(size_t) note] == 0)
                    deviceNoteMs[(size_t) note] = -1.0e9;
                ++echoNoteOff[(size_t) note];
                filtered = true;
                continue;
            }
        }
        else if ((type == 0x80 || (type == 0x90 && raw[2] == 0)) && echoNoteOff[(size_t) note] > 0)
        {
            --echoNoteOff[(size_t) note];
            filtered = true;
            continue;
        }

        hostFiltered.addEvent (raw, meta.numBytes, meta.samplePosition);
    }

    const juce::MidiBuffer& fromHost = filtered ? hostFiltered : midi;

    // Lustro gra nuty z hosta i z urządzenia.
    const juce::MidiBuffer* mirrorInput = &fromHost;
    if (! deviceMidi.isEmpty())
    {
        mirrorMidi.clear();
        mirrorMidi.addEvents (fromHost, 0, -1, 0);
        mirrorMidi.addEvents (deviceMidi, 0, -1, 0);
        mirrorInput = &mirrorMidi;
    }

    for (const auto meta : *mirrorInput)
    {
        const auto msg = meta.getMessage();
        if (msg.isNoteOn())
        {
            const int pad = pm::padForNote (msg.getNoteNumber());
            if (pad >= 0)
                padHits[(size_t) pad].fetch_add (1, std::memory_order_relaxed);
        }
    }

    for (const auto meta : deviceMidi)
    {
        const auto msg = meta.getMessage();
        if (msg.isNoteOn())
        {
            const int pad = pm::padForNote (msg.getNoteNumber());
            if (pad >= 0)
            {
                lastDevicePad.store (pad, std::memory_order_relaxed);
                deviceHits.fetch_add (1, std::memory_order_relaxed);
                uploader.noteDeviceActivity();   // urządzenie gra / nagrywa: sync odpyta je dopiero, gdy ucichnie
            }
        }
    }

    outMidi.clear();
    processDeviceMidi (fromHost, buffer.getNumSamples(), ts, realtime);

    // --- lustro -------------------------------------------------------------------------------------
    buffer.clear();

    // fadery z okna -> stan lustra (przed nutami tego bloku)
    for (int g = 0; g < 4; ++g)
        for (int p = 0; p < 12; ++p)
            if (const int r = faderRequest[(size_t) g][(size_t) p].exchange (0, std::memory_order_acquire); r != 0)
                sampler.setFader (g, p, r - 1000);

    pm::MirrorSampler::OutputPointers outs {};
    pm::BusMask enabled {};
    const bool multi = pMultiOut->load() > 0.5f;

    for (int bus = 0; bus < pm::numOutputBuses && bus < getBusCount (false); ++bus)
    {
        auto* b = getBus (false, bus);
        if (b == nullptr || ! b->isEnabled() || b->getNumberOfChannels() != 2 || (bus > 0 && ! multi))
            continue;

        const int l = getChannelIndexInProcessBlockBuffer (false, bus, 0);
        const int r = getChannelIndexInProcessBlockBuffer (false, bus, 1);

        if (l < 0 || r < 0 || r >= buffer.getNumChannels())
            continue;

        outs[(size_t) bus * 2] = buffer.getWritePointer (l);
        outs[(size_t) bus * 2 + 1] = buffer.getWritePointer (r);
        enabled[(size_t) bus] = true;
    }

    if (outs[0] != nullptr)
    {
        pm::MirrorSampler::BlockParams bp;
        bp.mutes.monitorDevice = pMonitor->load() > 0.5f;
        for (int g = 0; g < pm::numGroups; ++g)
        {
            bp.mutes.mute[(size_t) g] = pMute[(size_t) g]->load() > 0.5f;
            bp.mutes.solo[(size_t) g] = pSolo[(size_t) g]->load() > 0.5f;
        }
        bp.levelGain = juce::Decibels::decibelsToGain (pLevel->load(), -59.9f);
        bp.delaySamples = juce::roundToInt (pDelay->load() * getSampleRate() / 1000.0);

        sampler.process (*mirrorInput, buffer.getNumSamples(), bp, outs, enabled);
    }

    for (int g = 0; g < 4; ++g)
        for (int p = 0; p < 12; ++p)
            faderView[(size_t) g][(size_t) p].store (sampler.getFader (g, p), std::memory_order_relaxed);
    activeVoices.store (sampler.countActiveVoices(), std::memory_order_relaxed);

    if (outs[0] != nullptr && realtime)
    {
        preview.render (outs[0], outs[1], buffer.getNumSamples());   // odsłuch kitu: tylko główne wyjście
    }

    hostMidi.swapWith (outMidi);
    outMidi.clear();
}

//==================================================================================================
juce::AudioProcessorEditor* PadMirrorProcessor::createEditor()
{
    return new PadMirrorEditor (*this);
}

void PadMirrorProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();

    auto device = state.getOrCreateChildWithName (deviceTag, nullptr);
    device.setProperty (idAttr, bridge.getSelectedIdentifier(), nullptr);
    device.setProperty (nameAttr, bridge.getSelectedName(), nullptr);
    device.setProperty (autoAttr, bridge.getAutoDetect(), nullptr);

    state.removeChild (state.getChildWithName (pm::SampleLibrary::treeType), nullptr);
    state.appendChild (library.toValueTree(), nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PadMirrorProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);

    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml (*xml);

    const auto pads = state.getChildWithName (pm::SampleLibrary::treeType);
    if (pads.isValid())
        library.fromValueTree (pads);

    state.removeChild (pads, nullptr);   // sample nie są częścią drzewa APVTS
    apvts.replaceState (state);

    const auto device = state.getChildWithName (deviceTag);
    if (device.isValid())
    {
        // Otwieranie portu tylko na wątku wiadomości - zastosuje to timer.
        const juce::SpinLock::ScopedLockType sl (pendingDeviceLock);
        pendingDevice = { true, device[idAttr].toString(), device[nameAttr].toString(),
                          (bool) device.getProperty (autoAttr, true) };
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PadMirrorProcessor();
}

juce::File PadMirrorProcessor::getChopFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("TKSounds").getChildFile ("PadMirror").getChildFile ("Chops");
}

juce::String PadMirrorProcessor::chopPad (int pad, bool transients, int count)
{
    // Kawałki zapisujemy jako osobne pliki WAV (pełna jakość źródła) i wczytujemy na kolejne pady jak zwykłe sample:
    // zapis w sesji, auto send do urządzenia i sync działają bez zmian.
    if (! pm::isValidPad (pad))
        return {};
    pm::SampleData::Ptr data (library.getSample (pad));
    if (data == nullptr || data->original.getNumSamples() < 64)
        return "chop: no sample on this pad";

    const auto& src = data->original;
    const auto& s = library.settings (pad);
    const int total = src.getNumSamples();
    const int start = juce::jlimit (0, total - 2, (int) ((double) s.trimStart.load() * total));
    const int end = juce::jlimit (start + 2, total, (int) std::ceil ((double) s.trimEnd.load() * total));

    count = juce::jlimit (1, pm::chop::maxSlices, count);
    auto bounds = transients ? pm::chop::transientSlices (src, data->originalRate, start, end, count)
                             : pm::chop::equalSlices (start, end, count);
    // pierwszy kawałek na tym padzie, reszta na wolne pady (zajęte nie są nadpisywane)
    const auto pads = pm::chop::chopTargets (pad, (int) bounds.size() - 1, [this] (int p)
    {
        return library.getPadInfo (p).state == pm::SampleLibrary::PadState::empty;
    });
    int slices = (int) pads.size();
    if (slices < 1)
        return "chop: nothing to cut";
    const bool shortOfPads = slices < (int) bounds.size() - 1;
    if (shortOfPads)
    {
        // za mało wolnych padów: kawałki liczone od nowa dla tylu padów, ile jest (nic nie ginie)
        bounds = transients ? pm::chop::transientSlices (src, data->originalRate, start, end, slices)
                            : pm::chop::equalSlices (start, end, slices);
        slices = juce::jmin (slices, (int) bounds.size() - 1);
    }

    const auto baseName = library.getPadInfo (pad).name;
    const auto folder = getChopFolder().getChildFile (juce::File::createLegalFileName (baseName) + " "
                                                      + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S"));
    if (! folder.createDirectory())
        return "chop: cannot create " + folder.getFullPathName();

    const float gainDb = s.gainDb.load(), pitch = s.pitch.load();
    const int gate = s.gate.load(), character = s.character.load();
    const int fade = juce::jmax (1, (int) (data->originalRate * 0.003));   // 3 ms wyciszenia na końcu kawałka

    for (int i = 0; i < slices; ++i)
    {
        const int a = bounds[(size_t) i], n = bounds[(size_t) i + 1] - a;
        juce::AudioBuffer<float> piece (src.getNumChannels(), n);
        for (int ch = 0; ch < src.getNumChannels(); ++ch)
            piece.copyFrom (ch, 0, src, ch, a, n);
        if (bounds[(size_t) i + 1] < end || end < total)
            piece.applyGainRamp (juce::jmax (0, n - fade), juce::jmin (fade, n), 1.0f, 0.0f);

        // numer na początku nazwy: urządzenie skraca nazwy do 16 znaków
        const auto file = folder.getChildFile (juce::String (i + 1).paddedLeft ('0', 2) + " "
                                               + juce::File::createLegalFileName (baseName) + ".wav");
        {
            std::unique_ptr<juce::OutputStream> os (new juce::FileOutputStream (file));
            juce::WavAudioFormat wav;
            const auto opts = juce::AudioFormatWriterOptions().withSampleRate (data->originalRate)
                                  .withNumChannels (src.getNumChannels()).withBitsPerSample (24);
            auto writer = wav.createWriterFor (os, opts);
            if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (piece, 0, n))
                return "chop: cannot write " + file.getFileName();
        }

        const int target = pads[(size_t) i];
        auto& t = library.settings (target);
        t.gainDb = gainDb;
        t.pitch = pitch;
        t.pan = 0.0f;
        t.gate = gate;
        t.character = character;
        t.deviceSlot = 0;
        library.loadFile (target, file);
    }

    library.sendChangeMessage();
    auto padName = [] (int p) { return juce::String::charToString ((juce::juce_wchar) pm::groupLetter (pm::groupOfPad (p)))
                                       + " " + pm::padLabel (pm::indexInGroup (p)); };
    juce::StringArray names;
    for (int i = 0; i < slices; ++i)
        names.add (padName (pads[(size_t) i]));
    return "chop: " + juce::String (slices) + " slices -> " + names.joinIntoString (", ")
           + (shortOfPads ? " (no more free pads)" : juce::String());
}
//==================================================================================================
// Narzędzia urządzenia (SysEx). Każde idzie jako zadanie wątku urządzenia - jedna sesja plików naraz.

void PadMirrorProcessor::switchDeviceProject (int number)
{
    if (number < 1 || number > 9)
        return;
    uploader.runTask ("project p" + juce::String (number), [number] (pm::DeviceLink::TaskContext& ctx)
    {
        const int fid = pm::ep::projectFid (number);
        if (ctx.project == fid)
        {
            ctx.doneText = "project p" + juce::String (number) + " is already active";
            return juce::Result::ok();
        }
        auto r = ctx.client.setMetadata (pm::ep::projectsNode, "{\"active\":" + std::to_string (fid) + "}");
        if (r.failed())
            return r;
        int now = 0;
        r = ctx.client.activeProjectFid (now);
        if (r.failed())
            return r;
        if (now != fid)
            return juce::Result::fail ("device stayed on p" + juce::String ((now - 3000) / 1000 + 1));
        ctx.projectChanged = true;
        ctx.doneText = "project p" + juce::String (number) + " active on device";
        return juce::Result::ok();
    });
}

void PadMirrorProcessor::sendMidiToDevicePatterns (const juce::File& midiFile)
{
    uploader.runTask ("midi -> pattern", [midiFile] (pm::DeviceLink::TaskContext& ctx)
    {
        // EKSPERYMENT: plik projektu czytany w całości, nowe patterny dopisane, plik zapisany jak "load project"
        std::vector<uint8_t> tar;
        auto r = ctx.client.readFile (ctx.project, tar);
        if (r.failed())
            return r;
        std::vector<pm::ep::TarMember> members;
        if (! pm::ep::readTar (tar, members))
            return juce::Result::fail ("cannot read the project file");

        juce::String report;
        const auto patterns = pm::ep::midiToPatterns (midiFile, members, report);
        if (patterns.empty())
            return juce::Result::fail (report);
        if (! pm::ep::putPatternsInTar (tar, patterns))
            return juce::Result::fail ("project has no patterns folder - open the project on the device once");

        ctx.progress ("midi -> pattern: writing project...");
        r = ctx.client.writeProject (ctx.project, tar);
        if (r.failed())
            return r;

        // odczyt kontrolny: każdy nowy pattern musi być w urządzeniu
        std::vector<uint8_t> back;
        r = ctx.client.readFile (ctx.project, back);
        if (r.failed())
            return r;
        pm::ep::ProjectView view;
        pm::ep::parseProject (back, (ctx.project - 3000) / 1000 + 1, view);
        for (const auto& p : patterns)
            if (std::none_of (view.patterns.begin(), view.patterns.end(), [&] (const pm::ep::Pattern& x)
                              { return x.group == p.group && x.number == p.number && x.events.size() == p.events.size(); }))
                return juce::Result::fail ("device did not keep pattern " + pm::ep::describePattern (p));

        ctx.projectChanged = true;
        ctx.doneText = "on device: " + report;
        return juce::Result::ok();
    });
}

juce::File PadMirrorProcessor::getBackupFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("TKSounds PadMirror Backups");
}

void PadMirrorProcessor::backupDevice (bool withSamples)
{
    const auto folder = getBackupFolder().getChildFile (juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S"));
    uploader.runTask ("backup", [folder, withSamples] (pm::DeviceLink::TaskContext& ctx)
    {
        if (! folder.createDirectory())
            return juce::Result::fail ("cannot create " + folder.getFullPathName());

        std::vector<pm::ep::Node> projects;
        auto r = ctx.client.listChildren (pm::ep::projectsNode, projects);
        if (r.failed())
            return r;

        int saved = 0;
        for (const auto& n : projects)
        {
            if (n.fid < pm::ep::projectFid (1) || n.fid > pm::ep::projectFid (99) || (n.fid - 3000) % 1000 != 0)
                continue;
            const int number = (n.fid - 3000) / 1000 + 1;
            ctx.progress ("backup: project p" + juce::String (number) + "...");
            std::vector<uint8_t> tar;
            r = ctx.client.readFile (n.fid, tar);
            if (r.failed())
                return r;
            folder.getChildFile ("P" + juce::String (number).paddedLeft ('0', 2) + ".tar").replaceWithData (tar.data(), tar.size());
            ++saved;
        }

        int samples = 0;
        if (withSamples)
        {
            std::vector<pm::ep::Node> sounds;
            r = ctx.client.listSounds (sounds);
            if (r.failed())
                return r;
            const auto dir = folder.getChildFile ("sounds");
            dir.createDirectory();
            for (size_t i = 0; i < sounds.size(); ++i)
            {
                const auto& n = sounds[i];
                ctx.progress ("backup: sample " + juce::String ((int) i + 1) + " / " + juce::String ((int) sounds.size()) + "...");
                std::string meta;
                r = ctx.client.getMetadata (n.fid, {}, meta);
                if (r.failed())
                    return r;
                std::vector<uint8_t> pcm;
                r = ctx.client.readFile (n.fid, pcm);
                if (r.failed())
                    return r;
                auto name = juce::File::createLegalFileName (juce::String (pm::ep::jsonString (meta, "name")));
                const auto file = dir.getChildFile (juce::String (n.fid).paddedLeft ('0', 3) + " " + (name.isEmpty() ? juce::String ("slot") : name) + ".wav");
                pm::ep::writeDeviceWav (file, pcm, (int) pm::ep::jsonNumber (meta, "channels", 1),
                                        (double) pm::ep::jsonNumber (meta, "samplerate", pm::ep::deviceSampleRate));
                file.getSiblingFile (file.getFileNameWithoutExtension() + ".json").replaceWithText (juce::String (meta));
                ++samples;
            }
        }

        ctx.doneText = "backup: " + juce::String (saved) + " projects" + (withSamples ? ", " + juce::String (samples) + " samples" : juce::String())
                       + " -> " + folder.getFileName();
        juce::MessageManager::callAsync ([folder] { folder.revealToUser(); });
        return juce::Result::ok();
    });
}

void PadMirrorProcessor::restoreBackup (const juce::File& folder, std::vector<std::pair<int, int>> projects, bool withSamples)
{
    if (projects.empty())
        return;
    const auto safety = getBackupFolder().getChildFile (juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + " before restore");
    uploader.runTask ("restore", [this, folder, projects, withSamples, safety] (pm::DeviceLink::TaskContext& ctx)
    {
        auto& ep = ctx.client;

        // 1) pliki z kopii (wszystkie muszą dać się odczytać, zanim cokolwiek zmienimy)
        std::vector<std::vector<uint8_t>> tars;
        for (auto [src, dst] : projects)
        {
            juce::MemoryBlock mb;
            const auto f = folder.getChildFile ("P" + juce::String (src).paddedLeft ('0', 2) + ".tar");
            if (dst < 1 || dst > 9 || ! f.loadFileAsData (mb) || mb.getSize() < 512)
                return juce::Result::fail ("cannot read " + f.getFileName());
            tars.emplace_back ((const uint8_t*) mb.getData(), (const uint8_t*) mb.getData() + mb.getSize());
        }

        // 2) bezpiecznik: obecne projekty docelowe
        if (! safety.createDirectory())
            return juce::Result::fail ("cannot create " + safety.getFullPathName());
        for (auto [src, dst] : projects)
        {
            ctx.progress ("restore: saving current P" + juce::String (dst) + "...");
            std::vector<uint8_t> current;
            if (auto r = ep.readFile (pm::ep::projectFid (dst), current); r.failed())
                return r;
            safety.getChildFile ("P" + juce::String (dst).paddedLeft ('0', 2) + ".tar").replaceWithData (current.data(), current.size());
        }

        // 3) zapis projektów i odczyt kontrolny
        int restored = 0;
        for (size_t i = 0; i < projects.size(); ++i)
        {
            const int dst = projects[i].second;
            ctx.progress ("restore: writing P" + juce::String (dst) + "...");
            if (auto r = ep.writeProject (pm::ep::projectFid (dst), tars[i]); r.failed())
                return juce::Result::fail ("P" + juce::String (dst) + ": " + r.getErrorMessage());
            std::vector<uint8_t> back;
            if (auto r = ep.readFile (pm::ep::projectFid (dst), back); r.failed())
                return r;
            if (back.size() < 512)
                return juce::Result::fail ("P" + juce::String (dst) + ": device did not keep the project");
            if (pm::ep::projectFid (dst) == ctx.project)
                ctx.projectChanged = true;
            ++restored;
        }

        // 4) brakujące sample: pady przywróconych projektów -> puste sloty -> wav z kopii na ten sam slot
        int uploaded = 0, otherSample = 0, missing = 0;
        if (withSamples)
        {
            std::vector<pm::ep::Node> sounds;
            if (auto r = ep.listSounds (sounds); r.failed())
                return r;
            std::set<int> present;
            for (auto& n : sounds)
                present.insert (n.fid);

            std::set<int> wanted;
            for (auto [src, dst] : projects)
                for (int pad = 0; pad < pm::numPads; ++pad)
                {
                    int slot = 0;
                    if (auto r = ep.padSlot (pm::ep::projectFid (dst), pad, slot); r.failed())
                        return r;
                    if (slot > 0)
                        wanted.insert (slot);
                }

            const auto dir = folder.getChildFile ("sounds");
            for (int slot : wanted)
            {
                const auto files = dir.findChildFiles (juce::File::findFiles, false, juce::String (slot).paddedLeft ('0', 3) + " *.wav");
                if (present.count (slot) > 0)
                {
                    // slot zajęty: inny sampel niż w kopii?
                    if (! files.isEmpty())
                    {
                        std::string meta;
                        const auto backupMeta = files[0].getSiblingFile (files[0].getFileNameWithoutExtension() + ".json").loadFileAsString();
                        if (ep.getMetadata (slot, "name", meta).wasOk()
                            && juce::String (pm::ep::jsonString (meta, "name")).trim().compareIgnoreCase (
                                   juce::String (pm::ep::jsonString (backupMeta.toStdString(), "name")).trim()) != 0)
                            ++otherSample;
                    }
                    continue;
                }
                if (files.isEmpty())
                {
                    ++missing;
                    continue;
                }
                ctx.progress ("restore: sample " + juce::String (slot) + "...");
                juce::String error;
                const auto pcm = pm::ep::makeDevicePcm (files[0], error);
                if (pcm.empty())
                    return juce::Result::fail (error);
                const auto json = files[0].getSiblingFile (files[0].getFileNameWithoutExtension() + ".json").loadFileAsString();
                auto name = juce::String (pm::ep::jsonString (json.toStdString(), "name"));
                if (name.isEmpty())
                    name = files[0].getFileNameWithoutExtension().fromFirstOccurrenceOf (" ", false, false);
                if (auto r = ep.writeSound (slot, pcm, name.toStdString(), nullptr); r.failed())
                    return juce::Result::fail ("sample " + juce::String (slot) + ": " + r.getErrorMessage());
                ++uploaded;
            }
            if (uploaded > 0 || otherSample > 0)
                ctx.projectChanged = true;
        }

        ctx.doneText = "restored " + juce::String (restored) + (restored == 1 ? " project" : " projects")
                       + (withSamples ? ", " + juce::String (uploaded) + " samples uploaded" : juce::String())
                       + (otherSample > 0 ? ", " + juce::String (otherSample) + " slots hold another sample" : juce::String())
                       + (missing > 0 ? ", " + juce::String (missing) + " samples not in the backup" : juce::String())
                       + " (previous: " + safety.getFileName() + ")";
        uploader.requestLibraryScan();     // biblioteka i stan projektów od nowa
        return juce::Result::ok();
    });
}

void PadMirrorProcessor::syncTempoNow()
{
    const float host = (float) (std::round (getHostBpm() * 100.0) / 100.0);
    if (pSync->load() > 0.5f && host >= 20.0f && host <= 400.0f && wrapperType != juce::AudioProcessor::wrapperType_Standalone)
    {
        tempoSeen = tempoSent = host;    // automatyczne wysyłanie nie powtórzy tego samego
        uploader.requestTempo (host);
    }
    else
    {
        uploader.requestProjectRead();
    }
}

//==================================================================================================
// Kity: folder / pliki -> grupa, zapis grupy jako kit, kit -> grupa. Sample idą przez zwykłe wczytanie pada,
// więc auto send (sync), zapis w sesji i lustro działają bez zmian.

namespace
{
    juce::String groupName (int group) { return juce::String::charToString ((juce::juce_wchar) pm::groupLetter (group)); }
}

juce::String PadMirrorProcessor::loadFilesToGroup (const juce::StringArray& paths, int group)
{
    return loadFileList (pm::kit::collectAudioFiles (paths), group);
}

int PadMirrorProcessor::groupCapacity (int group)
{
    return (pm::numGroups - juce::jlimit (0, pm::numGroups - 1, group)) * pm::padsPerGroup;
}

juce::String PadMirrorProcessor::loadFileList (const juce::Array<juce::File>& files, int group)
{
    group = juce::jlimit (0, pm::numGroups - 1, group);
    if (files.isEmpty())
        return "no audio files found";

    // od grupy upuszczenia do D: każdy podfolder = nowa grupa, ponad 12 = następna grupa
    const auto groups = pm::kit::splitIntoGroups (files, pm::numGroups - group);
    if (groups.empty())
        return "too many samples: " + juce::String (files.size()) + " (room for " + juce::String (groupCapacity (group)) + ")";

    int loaded = 0;
    juce::StringArray notes;
    for (size_t gi = 0; gi < groups.size(); ++gi)
    {
        const int g = group + (int) gi;
        const auto assigned = pm::kit::assignToGroup (groups[gi]);
        for (auto& [index, file] : assigned)
        {
            const int pad = pm::padFromGroupIndex (g, index);
            auto& s = library.settings (pad);
            s.gainDb = 0.0f;
            s.pan = 0.0f;
            s.pitch = 0.0f;
            s.gate = 0;
            s.deviceSlot = 0;
            library.loadFile (pad, file);
        }
        loaded += (int) assigned.size();
        notes.add (groupName (g) + " " + juce::String ((int) assigned.size()) + "/12");
    }
    library.sendChangeMessage();

    juce::String text = juce::String (loaded) + " samples -> " + notes.joinIntoString (", ");
    const int free = (int) groups.size() * pm::padsPerGroup - loaded;
    if (free > 0)
        text << "  - note: " << free << (free == 1 ? " pad" : " pads") << " not filled (unchanged)";
    return text;
}

juce::String PadMirrorProcessor::saveGroupAsKit (int group, const juce::String& name)
{
    juce::String error;
    const auto folder = pm::kit::saveGroup (library, juce::jlimit (-1, pm::numGroups - 1, group), name, error);   // -1 = cały zestaw
    return folder == juce::File() ? "save kit: " + error : "kit saved: " + folder.getFileName();
}

juce::String PadMirrorProcessor::applyKit (const juce::File& kitFolder, int group)
{
    group = juce::jlimit (0, pm::numGroups - 1, group);
    const auto kit = pm::kit::loadKit (kitFolder);
    if (! kit.isValid())
        return "kit not readable: " + kitFolder.getFileName();

    // kit zastępuje całą grupę (cały zestaw: wszystkie 4 grupy): pady bez sampla w kicie są czyszczone (w urządzeniu też, przy sync)
    const int count = kit.allGroups ? pm::numPads : pm::padsPerGroup;
    for (int i = 0; i < count; ++i)
    {
        const int pad = kit.allGroups ? i : pm::padFromGroupIndex (group, i);
        const auto* e = kit.find (i);
        if (e == nullptr)
        {
            if (library.getPadInfo (pad).state != pm::SampleLibrary::PadState::empty)
                library.clearPad (pad);
            continue;
        }

        auto& s = library.settings (pad);
        s.gainDb = e->gainDb;
        s.pan = e->pan;
        s.pitch = e->pitch;
        s.gate = e->gate;
        s.output = e->output;
        s.character = e->character;
        s.trimStart = e->trimStart;
        s.trimEnd = e->trimEnd;
        s.attack = e->attack;
        s.release = e->release;
        s.choke = e->choke;
        s.deviceSlot = 0;
        library.loadFile (pad, e->file, true);
    }
    library.sendChangeMessage();
    return "kit " + kit.name + (kit.allGroups ? juce::String (" -> all groups") : " -> group " + groupName (group))
           + (isSyncOn() ? " (sending to the device...)" : juce::String());
}
