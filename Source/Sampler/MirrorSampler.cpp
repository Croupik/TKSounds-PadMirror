#include "MirrorSampler.h"

namespace pm
{
    MirrorSampler::MirrorSampler (SampleLibrary& lib) : library (lib) {}

    void MirrorSampler::prepare (double newSampleRate)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        chokeStep = (float) (1.0 / (0.003 * sampleRate));     // 3 ms - ponowne uderzenie pada
        releaseStep = (float) (1.0 / (0.030 * sampleRate));   // 30 ms - puszczenie w trybie gate
        groupFadeCoeff = (float) (1.0 - std::exp (-1.0 / (0.010 * sampleRate))); // mute / solo bez trzasków
        reset();
    }

    void MirrorSampler::reset()
    {
        for (auto& v : voices)
        {
            v.active = false;
            v.data = nullptr;
        }

        numEvents = 0;
        sampleClock = 0;
    }

    int MirrorSampler::getNumActiveVoices() const noexcept
    {
        int n = 0;
        for (auto& v : voices)
            n += v.active ? 1 : 0;
        return n;
    }

    void MirrorSampler::pushEvent (const Event& e) noexcept
    {
        if (numEvents >= maxPendingEvents)
            return;     // przepełnienie (setki nut w 0,5 s) - zdarzenie odrzucone

        // wstawienie z zachowaniem kolejności czasu (zwykle na koniec)
        int i = numEvents++;
        while (i > 0 && events[(size_t) i - 1].time > e.time)
        {
            events[(size_t) i] = events[(size_t) i - 1];
            --i;
        }
        events[(size_t) i] = e;
    }

    MirrorSampler::Voice* MirrorSampler::allocateVoice()
    {
        Voice* oldest = nullptr;

        for (auto& v : voices)
        {
            if (! v.active)
                return &v;

            if (oldest == nullptr || v.age < oldest->age)
                oldest = &v;
        }

        return oldest;   // kradzież najstarszego głosu
    }

    void MirrorSampler::startVoice (int pad, int note, float velocity, float extraSemitones, const BusMask& enabledBuses, bool audible)
    {
        auto* data = library.getSample (pad);
        if (data == nullptr)
            return;

        const auto& s = library.settings (pad);
        double dataRate = 48000.0;
        const int characterMode = s.character.load (std::memory_order_relaxed);
        const auto& buffer = data->bufferFor (characterMode, dataRate);

        if (buffer.getNumSamples() < 2)
            return;

        auto* v = allocateVoice();

        v->data = data;   // inkrementacja licznika referencji (bez alokacji)
        v->left = buffer.getReadPointer (0);
        v->right = buffer.getReadPointer (buffer.getNumChannels() > 1 ? 1 : 0);
        // przycięcie: początek / koniec jako ułamek długości (ten sam dla każdej wersji charakteru)
        const int total = buffer.getNumSamples();
        const float t0 = juce::jlimit (0.0f, 1.0f, s.trimStart.load (std::memory_order_relaxed));
        const float t1 = juce::jlimit (t0, 1.0f, s.trimEnd.load (std::memory_order_relaxed));
        const int startSample = juce::jlimit (0, total - 2, (int) ((double) t0 * total));
        v->length = juce::jlimit (startSample + 2, total, (int) std::ceil ((double) t1 * total));
        v->linear = characterMode != 0;
        v->position = (double) startSample;

        const double semis = (double) s.pitch.load (std::memory_order_relaxed) + extraSemitones;
        v->increment = dataRate / sampleRate * std::pow (2.0, semis / 12.0);

        const float gain = juce::Decibels::decibelsToGain (s.gainDb.load (std::memory_order_relaxed), -60.0f) * velocity;
        const float pan = juce::jlimit (-1.0f, 1.0f, s.pan.load (std::memory_order_relaxed));
        const float angle = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;   // stała moc
        v->gainL = gain * std::cos (angle) * juce::MathConstants<float>::sqrt2;
        v->gainR = gain * std::sin (angle) * juce::MathConstants<float>::sqrt2;

        // attack jak w urządzeniu (0..255; krzywa przybliżona: 255 = ok. 2 s)
        const int attack = s.attack.load (std::memory_order_relaxed);
        v->attackStep = attack > 0 ? (float) (1.0 / (juce::jmax (0.001, 2.0 * std::pow (attack / 255.0, 2.0)) * sampleRate)) : 0.0f;
        v->env = attack > 0 ? v->attackStep : 1.0f;
        v->envStep = 0.0f;
        v->releasing = false;
        v->groupGain = audible ? 1.0f : 0.0f;
        v->pad = pad;
        v->note = note;
        v->group = groupOfPad (pad);
        v->bus = resolveOutputBus (s.output.load (std::memory_order_relaxed), enabledBuses);
        v->age = ++voiceCounter;
        v->active = true;
    }

    void MirrorSampler::releaseVoices (int note)
    {
        for (auto& v : voices)
        {
            if (v.active && v.note == note && ! v.releasing
                && library.settings (v.pad).gate.load (std::memory_order_relaxed) != 0)
            {
                // release z urządzenia (0..254; krzywa przybliżona: 254 = ok. 3 s), 255 = jak dotąd 30 ms
                const int release = library.settings (v.pad).release.load (std::memory_order_relaxed);
                v.releasing = true;
                v.attackStep = 0.0f;
                v.envStep = release < 255 ? (float) (juce::jmax (v.env, 0.001f) / (juce::jmax (0.005, 3.0 * std::pow (release / 255.0, 2.0)) * sampleRate))
                                          : releaseStep;
            }
        }
    }

    void MirrorSampler::handleEvent (const Event& e, const BlockParams& params, const BusMask& enabledBuses)
    {
        if (! e.noteOn)
        {
            releaseVoices (e.note);
            return;
        }

        const int pad = padForNote (e.note);
        if (pad < 0)
            return;

        // Ponowne uderzenie pada dławi poprzedni głos tego pada (jak w urządzeniu), a pad w grupie dławienia
        // (sound.mutegroup) dławi też inne takie pady tej samej grupy.
        const bool choke = library.settings (pad).choke.load (std::memory_order_relaxed) != 0;
        for (auto& v : voices)
            if (v.active && ! v.releasing
                && (v.pad == pad || (choke && groupOfPad (v.pad) == groupOfPad (pad)
                                     && library.settings (v.pad).choke.load (std::memory_order_relaxed) != 0)))
            {
                v.releasing = true;
                v.envStep = chokeStep;
            }

        startVoice (pad, e.note, e.velocity / 127.0f, 0.0f, enabledBuses, isGroupAudible (params.mutes, groupOfPad (pad)));
    }

    void MirrorSampler::render (int start, int count, const BlockParams& params, const OutputPointers& outputs)
    {
        if (count <= 0)
            return;

        for (auto& v : voices)
        {
            if (! v.active)
                continue;

            float* outL = outputs[(size_t) v.bus * 2];
            float* outR = outputs[(size_t) v.bus * 2 + 1];

            if (outL == nullptr || outR == nullptr)
            {
                outL = outputs[0];
                outR = outputs[1];
            }

            const float groupTarget = isGroupAudible (params.mutes, v.group) ? 1.0f : 0.0f;
            const float gl = v.gainL * params.levelGain;
            const float gr = v.gainR * params.levelGain;
            const int last = v.length - 1;

            for (int i = 0; i < count; ++i)
            {
                const int idx = (int) v.position;

                if (idx >= last || v.env <= 0.0f)
                {
                    v.active = false;
                    break;
                }

                const float frac = (float) (v.position - idx);
                float l, r;

                if (v.linear || idx < 1 || idx + 2 > last)
                {
                    l = v.left[idx] + frac * (v.left[idx + 1] - v.left[idx]);
                    r = v.right[idx] + frac * (v.right[idx + 1] - v.right[idx]);
                }
                else
                {
                    // Hermite 4-punktowy dla oryginału
                    auto hermite = [frac] (const float* d, int n)
                    {
                        const float xm1 = d[n - 1], x0 = d[n], x1 = d[n + 1], x2 = d[n + 2];
                        const float c1 = 0.5f * (x1 - xm1);
                        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
                        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
                        return ((c3 * frac + c2) * frac + c1) * frac + x0;
                    };
                    l = hermite (v.left, idx);
                    r = hermite (v.right, idx);
                }

                v.groupGain += (groupTarget - v.groupGain) * groupFadeCoeff;
                const float g = v.env * v.groupGain;

                outL[start + i] += l * gl * g;
                outR[start + i] += r * gr * g;

                v.position += v.increment;

                if (v.releasing)
                    v.env -= v.envStep;
                else if (v.attackStep > 0.0f)
                {
                    v.env += v.attackStep;
                    if (v.env >= 1.0f) { v.env = 1.0f; v.attackStep = 0.0f; }
                }
            }

            if (! v.active)
                v.data = nullptr;   // dekrementacja; pula biblioteki trzyma referencję, więc tu nic się nie zwalnia
        }
    }

    void MirrorSampler::process (const juce::MidiBuffer& midi, int numSamples, const BlockParams& params,
                                 const OutputPointers& outputs, const BusMask& enabledBuses)
    {
        for (const auto meta : midi)
        {
            const auto* d = meta.data;
            if (meta.numBytes < 3)
                continue;

            const uint8_t type = d[0] & 0xF0;
            const bool on = type == 0x90 && d[2] > 0;
            const bool off = type == 0x80 || (type == 0x90 && d[2] == 0);

            if (on || off)
                pushEvent ({ sampleClock + juce::jlimit (0, numSamples - 1, meta.samplePosition) + params.delaySamples,
                             (uint8_t) (d[1] & 0x7F), (uint8_t) (d[2] & 0x7F), on });
            else if (type == 0xB0 && (d[1] == 120 || d[1] == 123))   // all sound / notes off
                for (auto& v : voices)
                    if (v.active) { v.releasing = true; v.envStep = chokeStep; }
        }

        const int64_t blockEnd = sampleClock + numSamples;
        int position = 0;
        int consumed = 0;

        while (consumed < numEvents && events[(size_t) consumed].time < blockEnd)
        {
            const auto& e = events[(size_t) consumed];
            const int at = (int) juce::jlimit<int64_t> (0, numSamples, e.time - sampleClock);

            render (position, at - position, params, outputs);
            position = juce::jmax (position, at);
            handleEvent (e, params, enabledBuses);
            ++consumed;
        }

        render (position, numSamples - position, params, outputs);

        if (consumed > 0)
        {
            for (int i = consumed; i < numEvents; ++i)
                events[(size_t) (i - consumed)] = events[(size_t) i];
            numEvents -= consumed;
        }

        sampleClock = blockEnd;
    }
}
