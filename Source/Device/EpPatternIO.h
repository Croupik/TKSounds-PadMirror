#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "Core/EpProject.h"

// Patterny projektu urządzenia <-> pliki MIDI (okno pluginu, przeciąganie do DAW-a).
namespace pm::ep
{
    struct ProjectView
    {
        int number = 0;                     // projekt 1..9
        float bpm = 0.0f;                   // 0 = nieznane
        std::vector<Pattern> patterns;      // posortowane: grupa, numer
        Song song;
        bool hasSong = false;
    };

    bool parseProject (const std::vector<uint8_t>& tar, int number, ProjectView& out);

    /** Folder plików MIDI z patternów (%APPDATA%\TKSounds\PadMirror\Patterns). */
    juce::File patternMidiFolder();

    /** Zapisuje pattern / cały utwór jako .mid i zwraca plik (pusty File = błąd). */
    juce::File writePatternMidi (const ProjectView& project, const Pattern& pattern);
    juce::File writeSongMidi (const ProjectView& project, int& scenes);

    /** Plik MIDI z DAW-a -> nowe patterny: nuty 36..83 trafiają na pady (jak w urządzeniu), osobny pattern dla
        każdej grupy z nutami, numer = pierwszy wolny w grupie; długość zaokrąglona w górę do taktu (1..99).
        report = opis po angielsku (do okna). */
    std::vector<Pattern> midiToPatterns (const juce::File& file, const std::vector<TarMember>& members, juce::String& report);

    juce::String describePattern (const Pattern& p);
}
