#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

// Plik projektu urządzenia (TAR z pliku projektu 3000 + 1000 * (n - 1)): odczyt i zmiana członków, patterny,
// sceny, rekordy padów, eksport do MIDI. Format wg opisów kmorrill/ep-series-sysex i wil-gerard/ep133-mcp
// (OS 2.5.1, nasze testy: 2.6.1). Bez JUCE - współdzielone z testami.

namespace pm::ep
{
    struct TarMember
    {
        std::string name;               // np. "patterns/a01", "pads/a/p01", "settings"
        char type = '0';                // '0' plik, '5' katalog
        std::vector<uint8_t> header;    // oryginalny nagłówek 512 B (zachowany przy zapisie)
        std::vector<uint8_t> data;
    };

    /** Rozkłada TAR na członków. false = uszkodzony. */
    bool readTar (const std::vector<uint8_t>& tar, std::vector<TarMember>& out);

    /** Składa TAR: nagłówki członków z poprawionym rozmiarem i sumą kontrolną, dwa puste bloki na końcu. */
    std::vector<uint8_t> writeTar (const std::vector<TarMember>& members);

    /** Nagłówek nowego członka wzorowany na istniejącym (te same pola trybu / właściciela / czasu). */
    std::vector<uint8_t> makeTarHeader (const std::vector<uint8_t>& like, const std::string& name, char type);

    // --- patterny --------------------------------------------------------------------------------------
    constexpr int ticksPerQuarter = 96;
    constexpr int ticksPerBar = 384;
    constexpr size_t eventBytes = 7;     // nuta w patternie (OS 2.6.1)
    constexpr size_t automationEventBytes = 6;   // ruch fadera w patternie (OS 2.6.1, zrzut z urządzenia)
    constexpr int patternNoteUnison = 60;

    struct PatternEvent
    {
        int tick = 0;           // 96 PPQN od początku patternu
        int pad = 0;            // 0..47 (jak w lustrze)
        int type = 0;           // 0 nuta, 1 automatyka fadera
        int note = 60;          // nuta: wysokość względem root (60 = bez zmiany); automatyka: id fadera
        int velocity = 100;     // 1..127
        int duration = 24;      // nuta: długość w tickach; automatyka: wartość 0..32767
        int flag = 0;
    };

    struct Pattern
    {
        int group = 0;          // 0..3
        int number = 1;         // 1..99
        int bars = 1;
        std::vector<PatternEvent> events;
    };

    /** "patterns/a01" -> grupa 0, numer 1. */
    bool parsePatternName (const std::string& name, int& group, int& number);
    std::string patternName (int group, int number);

    bool parsePattern (const TarMember& m, Pattern& out);
    std::vector<uint8_t> buildPattern (const Pattern& p);

    /** Numer pada w protokole (1..12 od góry) <-> indeks w grupie lustra. */
    int indexFromSysexPadNumber (int number) noexcept;

    // --- sceny -----------------------------------------------------------------------------------------
    struct Scene
    {
        std::array<int, 4> patterns {};     // numer patternu w grupie A..D (0 = brak)
        int numerator = 4, denominator = 4;
    };

    struct Song
    {
        std::vector<Scene> scenes;          // 99 scen (pusta = same zera)
        int cursor = 1;                     // wybrana scena (1-based)
        std::vector<int> order;             // kolejność scen w trybie song (1-based)
    };

    bool parseScenes (const std::vector<uint8_t>& data, Song& out);

    // --- eksport MIDI ----------------------------------------------------------------------------------
    // Automatyka faderów (zdarzenie typu 1, na grupę, zatrzaskowa: wartość trzyma do następnego zdarzenia tego parametru).
    // W MIDI: CC 102..113 = parametr 0..11 (LVL PTC TIM LPF HPF FX ATK REL PAN TUNE VEL MOD), kanał 1..4 = grupa A..D,
    // wartość 0..32767 <-> CC 0..127. Urządzenie zapisuje ją co 6 ticków; nie ma CC, które by ją nagrywało na żywo.
    constexpr int numFaderParams = 12;
    constexpr int faderFirstCc = 102;
    constexpr int automationStepTicks = 6;
    const char* faderParamName (int param) noexcept;
    inline int faderValueToCc (int value) noexcept   { return std::clamp ((value * 127 + 16383) / 32767, 0, 127); }
    inline int faderCcToValue (int cc) noexcept      { return std::clamp ((cc * 32767 + 63) / 127, 0, 32767); }

    /** Plik MIDI (typ 0, 96 PPQN) z nut patternów i automatyki faderów (CC, zob. wyżej). Nuta pada = 36 + pad (jak urządzenie). */
    std::vector<uint8_t> patternsToMidi (const std::vector<const Pattern*>& patterns, int lengthTicks, float bpm,
                                         const std::string& trackName);

    /** Cały utwór: kolejne sceny kolejki song (albo wybrana scena, gdy kolejka pusta), każda tak długa jak
        najdłuższy jej pattern; krótsze patterny się powtarzają. */
    std::vector<uint8_t> songToMidi (const Song& song, const std::vector<Pattern>& patterns, float bpm, int& outScenes);

    /** Długość taktu sceny w tickach (metrum num/den). */
    int barTicks (int numerator, int denominator) noexcept;
}

namespace pm::ep
{
    /** Wkłada patterny do TAR-u projektu: istniejący członek o tej nazwie jest zastępowany, nowy trafia
        za ostatni pattern (kolejność nazw). false = brak katalogu "patterns" albo TAR uszkodzony. */
    bool putPatternsInTar (std::vector<uint8_t>& tar, const std::vector<Pattern>& patterns);

    /** Pierwszy wolny numer patternu w grupie (1..99), 0 = brak miejsca. */
    int firstFreePatternNumber (const std::vector<TarMember>& members, int group);
}
