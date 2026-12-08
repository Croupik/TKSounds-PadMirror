#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Core/ClockMath.h"
#include "Midi/PreciseTime.h"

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
    pMode          = apvts.getRawParameterValue (bridgeMode);
    pChannel       = apvts.getRawParameterValue (midiChannel);
    pClockOn       = apvts.getRawParameterValue (clockOn);
    pFxX           = apvts.getRawParameterValue (fxX);
    pFxY           = apvts.getRawParameterValue (fxY);
    pProgramChange = apvts.getRawParameterValue (programChange);
    pDelay         = apvts.getRawParameterValue (mirrorDelayMs);
    pMonitor       = apvts.getRawParameterValue (monitorDevice);
    pLevel         = apvts.getRawParameterValue (mirrorLevel);
    pKeysMode      = apvts.getRawParameterValue (keysMode);
    pKeysPad       = apvts.getRawParameterValue (keysPad);
    pMultiOut      = apvts.getRawParameterValue (multiOut);
    pPickup        = apvts.getRawParameterValue (knobPickup);

    for (int g = 0; g < pm::numGroups; ++g)
    {
        pMute[(size_t) g] = apvts.getRawParameterValue (mute (g));
        pSolo[(size_t) g] = apvts.getRawParameterValue (solo (g));
    }

    uploader = std::make_unique<pm::NullSampleUploader>();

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

    applyKnobs();

    // Lista portów / podłączenie / ponowienie otwarcia co 2 s.
    if (++timerTicks % 80 == 0)
        bridge.refresh();
}

//==================================================================================================
void PadMirrorProcessor::handleDeviceInput (const uint8_t* bytes, int size)
{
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
        return;
    }

    if (size < 3 || type != 0xB0)
        return;

    const int knobIndex = bytes[1] == pm::param::cc::fxX ? 0 : (bytes[1] == pm::param::cc::fxY ? 1 : -1);
    if (knobIndex < 0)
        return;

    auto* target = knobIndex == 0 ? pFxX : pFxY;
    const int value = bytes[2] & 0x7F;
    const int stored = juce::jlimit (0, 127, juce::roundToInt (target->load()));
    const bool enabled = pPickup->load() > 0.5f;

    pm::KnobPickup::Action action;
    {
        const juce::SpinLock::ScopedLockType sl (pickupLock);
        action = pickups[(size_t) knobIndex].onKnob (value, stored, enabled);
    }

    if (action == pm::KnobPickup::Action::follow)
    {
        pendingKnob[(size_t) knobIndex].store (value);
        knobState[(size_t) knobIndex].store (2);
        return;
    }

    // Gałka jeszcze nie złapała zapisanej wartości: przywróć ją w urządzeniu od razu.
    knobState[(size_t) knobIndex].store (1);

    if ((int) pMode->load() == pm::param::bridgeDirect)
    {
        const int channel = juce::jlimit (1, 16, (int) pChannel->load());
        const uint8_t cc[3] { (uint8_t) (0xB0 | (channel - 1)), bytes[1], (uint8_t) stored };
        bridge.sendNow (cc, 3);
    }
}

void PadMirrorProcessor::applyKnobs()
{
    const bool enabled = pPickup->load() > 0.5f;
    const auto generation = bridge.getConnectionGeneration();
    const bool resetAll = generation != pickupGeneration || enabled != lastPickupEnabled;
    pickupGeneration = generation;
    lastPickupEnabled = enabled;

    for (int k = 0; k < 2; ++k)
    {
        auto* param = apvts.getParameter (k == 0 ? pm::param::fxX : pm::param::fxY);
        auto* raw = k == 0 ? pFxX : pFxY;

        const int v = pendingKnob[(size_t) k].exchange (-1);
        if (v >= 0 && param != nullptr)
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 ((float) v));
            param->endChangeGesture();
        }

        const juce::SpinLock::ScopedLockType sl (pickupLock);
        auto& p = pickups[(size_t) k];

        if (resetAll)
        {
            p.reset();
            knobState[(size_t) k].store (0);
        }
        else if (pendingKnob[(size_t) k].load() < 0)
        {
            // Zmiana z automatyki albo z okna pluginu: gałka musi ją znów "złapać".
            p.parameterChanged (juce::jlimit (0, 127, juce::roundToInt (raw->load())));
            if (! p.isPickedUp() && knobState[(size_t) k].load() == 2)
                knobState[(size_t) k].store (1);
        }
    }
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

    while (midiInLines.size() > 2)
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
    const bool clockEnabled = pClockOn->load() > 0.5f;

    // Bezpośredni port tylko w czasie rzeczywistym (eksport offline nie może grać urządzeniem).
    if (mode == bridgeDirect && ! realtime)
        mode = bridgeOff;

    bool forceFx = false;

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
        forceFx = true;
    }

    const auto generation = bridge.getConnectionGeneration();
    if (generation != lastConnectionGeneration)
    {
        lastConnectionGeneration = generation;
        forceFx = true;    // świeżo otwarty port: wyślij aktualne FX X / Y
    }

    // Każdy start transportu przywraca w urządzeniu zapisane FX X / Y (gałki mogły być przekręcone).
    if (ts.playing && ! lastPlaying)
        forceFx = true;
    lastPlaying = ts.playing;

    clock.setActive (mode == bridgeDirect);
    clock.setClockEnabled (clockEnabled);

    if (mode == bridgeOff)
        return;

    const uint8_t status = (uint8_t) (channel - 1);

    // FX X / Y -> CC 12 / 13 (tylko przy zmianie)
    const int x = juce::jlimit (0, 127, juce::roundToInt (pFxX->load()));
    const int y = juce::jlimit (0, 127, juce::roundToInt (pFxY->load()));

    if (x != lastFxX || forceFx)
    {
        const uint8_t cc[3] { (uint8_t) (0xB0 | status), (uint8_t) cc::fxX, (uint8_t) x };
        emitToDevice (cc, 3, 0, mode, wall, sr);
        lastFxX = x;
    }

    if (y != lastFxY || forceFx)
    {
        const uint8_t cc[3] { (uint8_t) (0xB0 | status), (uint8_t) cc::fxY, (uint8_t) y };
        emitToDevice (cc, 3, 0, mode, wall, sr);
        lastFxY = y;
    }

    // Nuty i kontrolery z toru DAW-a -> urządzenie, na wybranym kanale
    const bool allowProgram = pProgramChange->load() > 0.5f;

    for (const auto meta : in)
    {
        const auto* raw = meta.data;
        const int size = meta.numBytes;

        if (size < 1 || raw[0] < 0x80 || raw[0] >= 0xF0)
            continue;    // tylko komunikaty kanałowe (sysex / realtime z toru nie idą dalej)

        const uint8_t type = raw[0] & 0xF0;

        if (type == 0xC0 && ! allowProgram)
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
    hostPlaying.store (ts.playing, std::memory_order_relaxed);

    // --- nuty z urządzenia (pady / sekwencer urządzenia) -------------------------------------------------
    // Grają lustro, ale nie wracają do urządzenia. Gdy DAW też podaje wejście urządzenia na ten tor
    // (np. żeby nagrać pattern w piano rollu), ta sama nuta przyjdzie drugi raz z hosta - pomijamy ją,
    // inaczej urządzenie zagrałoby ją podwójnie.
    //
    // Pattern urządzenia wysyła każdy krok jako nutę 60 na kanale MIDI pada (ustawienie pada w urządzeniu),
    // więc pad rozpoznajemy po kanale: kanał 2..16 przypisany padowi w oknie -> nuta tego pada.
    std::array<int, 17> padForChannel;
    padForChannel.fill (-1);
    for (int pad = pm::numPads - 1; pad >= 0; --pad)
    {
        const int ch = library.settings (pad).patternChannel.load (std::memory_order_relaxed);
        if (ch >= 2 && ch <= 16)
            padForChannel[(size_t) ch] = pad;
    }

    deviceMidi.clear();
    while (auto* m = deviceNotes.peek())
    {
        uint8_t bytes[3] { m->bytes[0], m->bytes[1], m->bytes[2] };
        const int note = bytes[1] & 0x7F;
        const int channel = (bytes[0] & 0x0F) + 1;
        const bool on = (bytes[0] & 0xF0) == 0x90 && bytes[2] > 0;

        if (on)
        {
            deviceNoteMs[(size_t) note] = m->sendAtMs;
            deviceNoteCount[(size_t) note] = (uint8_t) juce::jmin (16, deviceNoteCount[(size_t) note] + 1);
        }

        if (const int mapped = padForChannel[(size_t) channel]; mapped >= 0)
        {
            bytes[0] = (uint8_t) (bytes[0] & 0xF0);           // kanał 1
            bytes[1] = (uint8_t) pm::noteForPad (mapped);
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

        // Nuty patternu nagrane w DAW-ie z kanałem pada (np. FL zapisuje kanał): ta sama zamiana na nutę pada.
        if ((type == 0x90 || type == 0x80) && meta.numBytes >= 3)
        {
            if (const int mapped = padForChannel[(size_t) ((raw[0] & 0x0F) + 1)]; mapped >= 0)
            {
                const uint8_t remapped[3] { (uint8_t) type, (uint8_t) pm::noteForPad (mapped), raw[2] };
                hostFiltered.addEvent (remapped, 3, meta.samplePosition);
                filtered = true;
                continue;
            }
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

    const bool keys = pKeysMode->load() > 0.5f;
    const int keysPadIndex = juce::jlimit (0, pm::numPads - 1, juce::roundToInt (pKeysPad->load()));

    for (const auto meta : *mirrorInput)
    {
        const auto msg = meta.getMessage();
        if (msg.isNoteOn())
        {
            const int pad = keys ? keysPadIndex : pm::padForNote (msg.getNoteNumber());
            if (pad >= 0)
                padHits[(size_t) pad].fetch_add (1, std::memory_order_relaxed);
        }
    }

    for (const auto meta : deviceMidi)
    {
        const auto msg = meta.getMessage();
        if (msg.isNoteOn())
        {
            const int pad = keys ? keysPadIndex : pm::padForNote (msg.getNoteNumber());
            if (pad >= 0)
            {
                lastDevicePad.store (pad, std::memory_order_relaxed);
                deviceHits.fetch_add (1, std::memory_order_relaxed);
            }
        }
    }

    outMidi.clear();
    processDeviceMidi (fromHost, buffer.getNumSamples(), ts, realtime);

    // --- lustro -------------------------------------------------------------------------------------
    buffer.clear();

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
        bp.keysMode = pKeysMode->load() > 0.5f;
        bp.keysPad = juce::roundToInt (pKeysPad->load());

        sampler.process (*mirrorInput, buffer.getNumSamples(), bp, outs, enabled);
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
