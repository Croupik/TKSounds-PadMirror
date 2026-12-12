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
        resetFaders();
    }

    void MirrorSampler::resetFaders() noexcept
    {
        for (auto& g : faders)
            g.fill (-1);
        lpfHz.fill (20000.0f);
        hpfHz.fill (20.0f);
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

        const auto& fd = faders[(size_t) (groupOfPad (pad) & 3)];
        const double semis = (double) s.pitch.load (std::memory_order_relaxed) + extraSemitones;
        v->baseIncrement = dataRate / sampleRate * std::pow (2.0, semis / 12.0);
        v->increment = v->baseIncrement;

        if (fd[fVel] >= 0)
            velocity = juce::jmax (1, fd[fVel]) / 127.0f;      // fader VEL: stała siła uderzenia
        const float gain = juce::Decibels::decibelsToGain (s.gainDb.load (std::memory_order_relaxed), -60.0f) * velocity;
        const float pan = juce::jlimit (-1.0f, 1.0f, s.pan.load (std::memory_order_relaxed));
        v->baseGain = gain;
        v->basePan = pan;
        v->curL = -1.0f;
        for (auto& z : v->lp) z = 0.0f;
        for (auto& z : v->hp) z = 0.0f;
        const float angle = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;   // stała moc
        v->gainL = gain * std::cos (angle) * juce::MathConstants<float>::sqrt2;
        v->gainR = gain * std::sin (angle) * juce::MathConstants<float>::sqrt2;

        // attack jak w urządzeniu (0..255; krzywa przybliżona: 255 = ok. 2 s)
        const int attack = fd[fAtk] >= 0 ? fd[fAtk] * 255 / 127 : s.attack.load (std::memory_order_relaxed);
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
                const int fr = faders[(size_t) (v.group & 3)][fRel];
                const int release = fr >= 0 ? fr * 254 / 127 : library.settings (v.pad).release.load (std::memory_order_relaxed);
                v.releasing = true;
                v.attackStep = 0.0f;
                v.envStep = release < 255 ? (float) (juce::jmax (v.env, 0.001f) / (juce::jmax (0.005, 3.0 * std::pow (release / 255.0, 2.0)) * sampleRate))
                                          : releaseStep;
            }
        }
    }

    void MirrorSampler::handleEvent (const Event& e, const BlockParams& params, const BusMask& enabledBuses)
    {
        if (e.control)
        {
            faders[(size_t) (e.group & 3)][(size_t) juce::jlimit (0, numFaders - 1, (int) e.note)] = e.velocity;
            return;
        }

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

        // filtry grup: częstotliwość wygładzona (ok. 20 ms), fader nieruszony = filtr wyłączony
        const float nyq = (float) sampleRate * 0.45f;
        const float smooth = 1.0f - std::exp (-(float) count / (0.020f * (float) sampleRate));
        auto ccToHz = [] (int cc) { return 20.0f * std::pow (1000.0f, (float) cc / 127.0f); };
        for (int g = 0; g < 4; ++g)
        {
            const int lc = faders[(size_t) g][fLpf], hc = faders[(size_t) g][fHpf];
            const float lt = lc < 0 ? 20000.0f : ccToHz (lc), ht = hc < 0 ? 20.0f : ccToHz (hc);
            lpfHz[(size_t) g] = std::exp (std::log (lpfHz[(size_t) g]) + (std::log (lt) - std::log (lpfHz[(size_t) g])) * smooth);
            hpfHz[(size_t) g] = std::exp (std::log (hpfHz[(size_t) g]) + (std::log (ht) - std::log (hpfHz[(size_t) g])) * smooth);
        }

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

            const auto& fd = faders[(size_t) (v.group & 3)];
            const float level = fd[fLvl] < 0 ? 1.0f : juce::square ((float) fd[fLvl] / 127.0f);
            const float pan = fd[fPan] < 0 ? v.basePan : juce::jlimit (-1.0f, 1.0f, (float) (fd[fPan] - 64) / 63.0f);
            const float angle = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;   // stała moc
            const float tl = v.baseGain * level * std::cos (angle) * juce::MathConstants<float>::sqrt2 * params.levelGain;
            const float tr = v.baseGain * level * std::sin (angle) * juce::MathConstants<float>::sqrt2 * params.levelGain;
            if (v.curL < 0.0f) { v.curL = tl; v.curR = tr; }
            const float stepL = (tl - v.curL) / (float) count, stepR = (tr - v.curR) / (float) count;
            const double semis = (fd[fPtc] < 0 ? 0.0 : (fd[fPtc] - 64) / 64.0 * 12.0) + (fd[fTune] < 0 ? 0.0 : (fd[fTune] - 64) / 64.0);
            v.increment = semis == 0.0 ? v.baseIncrement : v.baseIncrement * std::pow (2.0, semis / 12.0);

            // SVF (TPT), 12 dB/okt., Q 0.707
            const float lf = lpfHz[(size_t) (v.group & 3)], hf = hpfHz[(size_t) (v.group & 3)];
            const bool useLp = lf < 19000.0f, useHp = hf > 21.0f;
            const float k = juce::MathConstants<float>::sqrt2;
            auto coeffs = [&] (float f, float& a1, float& a2, float& a3)
            {
                const float g = std::tan (juce::MathConstants<float>::pi * juce::jmin (f, nyq) / (float) sampleRate);
                a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
            };
            float la1 = 0, la2 = 0, la3 = 0, ha1 = 0, ha2 = 0, ha3 = 0;
            if (useLp) coeffs (lf, la1, la2, la3);
            if (useHp) coeffs (hf, ha1, ha2, ha3);
            auto svf = [k] (float x, float* s, float a1, float a2, float a3, bool high)
            {
                const float v3 = x - s[1];
                const float v1 = a1 * s[0] + a2 * v3;
                const float v2 = s[1] + a2 * s[0] + a3 * v3;
                s[0] = 2.0f * v1 - s[0];
                s[1] = 2.0f * v2 - s[1];
                return high ? x - k * v1 - v2 : v2;
            };

            const float groupTarget = isGroupAudible (params.mutes, v.group) ? 1.0f : 0.0f;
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

                if (useLp) { l = svf (l, v.lp, la1, la2, la3, false); r = svf (r, v.lp + 2, la1, la2, la3, false); }
                if (useHp) { l = svf (l, v.hp, ha1, ha2, ha3, true); r = svf (r, v.hp + 2, ha1, ha2, ha3, true); }
                v.curL += stepL;
                v.curR += stepR;
                outL[start + i] += l * v.curL * g;
                outR[start + i] += r * v.curR * g;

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
            else if (type == 0xB0 && (d[0] & 0x0F) < 4 && d[1] >= faderFirstCc && d[1] < faderFirstCc + numFaders)
            {
                // fader grupy z patternu: w czasie jak nuty (z kompensacją opóźnienia lustra)
                Event ce;
                ce.time = sampleClock + juce::jlimit (0, numSamples - 1, meta.samplePosition) + params.delaySamples;
                ce.note = (uint8_t) (d[1] - faderFirstCc);
                ce.velocity = (uint8_t) (d[2] & 0x7F);
                ce.control = true;
                ce.group = (uint8_t) (d[0] & 0x0F);
                pushEvent (ce);
            }
            else if (type == 0xB0 && d[1] == 121 && (d[0] & 0x0F) < 4)   // reset all controllers: fadery grupy nieruszone
                faders[(size_t) (d[0] & 0x0F)].fill (-1);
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
