#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include "Core/OutputRouting.h"
#include "SampleLibrary.h"

namespace pm
{
    /** Silnik lustra: gra sample padów na wybranych wyjściach. Działa wyłącznie w wątku audio,
        bez alokacji i blokad (stała pula głosów, stała kolejka zdarzeń opóźnionych). */
    class MirrorSampler
    {
    public:
        static constexpr int maxVoices = 64;
        static constexpr int maxPendingEvents = 1024;

        struct BlockParams
        {
            GroupMuteState mutes;
            float levelGain = 1.0f;
            int delaySamples = 0;       // kompensacja opóźnienia lustra względem urządzenia
            bool keysMode = false;      // tryb keys: jeden pad jako chromatyczna klawiatura
            int keysPad = 0;
        };

        /** Wskaźniki kanałów wyjściowych: [bus * 2 + 0/1], nullptr = bus nieaktywny. */
        using OutputPointers = std::array<float*, numOutputBuses * 2>;

        explicit MirrorSampler (SampleLibrary& library);

        void prepare (double sampleRate);
        void reset();

        void process (const juce::MidiBuffer& midi, int numSamples, const BlockParams& params,
                      const OutputPointers& outputs, const BusMask& enabledBuses);

        int getNumActiveVoices() const noexcept;

    private:
        struct Voice
        {
            SampleData::Ptr data;               // referencja (licznik atomowy) - sampel żyje, dopóki gra
            const float* left = nullptr;
            const float* right = nullptr;
            int length = 0;
            bool linear = false;                // charakter urządzenia: interpolacja liniowa
            double position = 0.0, increment = 1.0;
            float gainL = 0.0f, gainR = 0.0f;
            float env = 1.0f, envStep = 0.0f;   // zanikanie (gate release / zdławienie)
            bool releasing = false;
            float groupGain = 1.0f;
            int pad = -1, note = -1, group = 0, bus = 0;
            uint64_t age = 0;
            bool active = false;
        };

        struct Event
        {
            int64_t time = 0;
            uint8_t note = 0, velocity = 0;
            bool noteOn = false;
        };

        void handleEvent (const Event& e, const BlockParams& params, const BusMask& enabledBuses);
        void startVoice (int pad, int note, float velocity, float extraSemitones, const BusMask& enabledBuses, bool audible);
        void releaseVoices (int note);
        void render (int start, int count, const BlockParams& params, const OutputPointers& outputs);
        Voice* allocateVoice();
        void pushEvent (const Event& e) noexcept;

        SampleLibrary& library;
        double sampleRate = 48000.0;
        float chokeStep = 1.0f, releaseStep = 1.0f, groupFadeCoeff = 1.0f;

        std::array<Voice, maxVoices> voices;
        uint64_t voiceCounter = 0;

        std::array<Event, maxPendingEvents> events;
        int numEvents = 0;
        int64_t sampleClock = 0;
    };
}
