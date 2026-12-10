#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include "PadMap.h"

// Protokół SysEx urządzenia (system plików przez SysEx - z niego korzysta oficjalne narzędzie do sampli).
// Nieudokumentowany przez producenta; opis wg projektów społeczności (kmorrill/ep-series-sysex - MIT,
// ZacharySBrown/ep133-ppak - MIT), sprawdzonych na systemie 2.5.1. Tu tylko czysta logika ramek (testowana),
// wysyłanie: Device/EpFileClient.
//
//   F0 00 20 76 33 40 <0x60|id_hi5> <id_lo7> <cmd> <packed7...> F7          żądanie
//   F0 00 20 76 33 40 <0x20|id_hi5> <id_lo7> <cmd> <status> <packed7...> F7 odpowiedź (status poza packed7)
//   F0 00 20 76 33 33 <ascii> F7                                            ramka błędu firmware - STOP

namespace pm::ep
{
    constexpr uint8_t productEp133 = 0x33;
    constexpr uint8_t productEp40  = 0x3c;    // EP-40 riddim (kmorrill/ep-series-sysex); EP-1320: jak EP-133 (niepotwierdzone)
    constexpr uint8_t cmdGreet     = 0x01;     // informacje o urządzeniu (tekst "klucz:wartość;...")
    constexpr uint8_t cmdFile      = 0x05;

    constexpr int soundsNode       = 1000;      // /sounds, dzieci = sloty 1..999 (fid = numer slotu)
    constexpr int projectsNode     = 2000;      // /projects, metadana "active" = fid aktywnego projektu
    constexpr int deviceSampleRate = 46875;     // urządzenie i tak przelicza sample do 46 875 Hz mono

    /** 8 bitów -> 7 bitów: bajt flag (bit n = najstarszy bit n-tego bajtu grupy) + do 7 bajtów danych. */
    std::vector<uint8_t> pack7 (const uint8_t* raw, size_t size);
    std::vector<uint8_t> unpack7 (const uint8_t* encoded, size_t size);

    /** Pełna ramka F0 ... F7 żądania FILE (id 12-bitowe). */
    std::vector<uint8_t> buildFileRequest (int requestId, const std::vector<uint8_t>& rawPayload, uint8_t product = productEp133,
                                           uint8_t command = cmdFile);

    enum class Match { none, response, debugFrame };

    /** Rozpoznaje odpowiedź na żądanie. data = bajty SysEx BEZ F0 / F7 (jak juce::MidiMessage::getSysExData). */
    Match matchResponse (const uint8_t* data, size_t size, int requestId, int& status,
                         std::vector<uint8_t>& payload, std::string& debugText, uint8_t command = cmdFile);

    /** Ile surowych bajtów mieści jedna strona zapisu dla rozmiaru porcji podanego przez urządzenie. */
    int putPayloadBytes (int deviceChunkSize) noexcept;

    /** Numer pada w protokole: 1..12 od góry (7 8 9 = 1 2 3, . 0 ENTER = 10 11 12). */
    constexpr int sysexPadNumber (int indexInGroupValue) noexcept
    {
        return gridRowOfIndex (indexInGroupValue) * gridColumns + gridColumnOfIndex (indexInGroupValue) + 1;
    }

    /** fid projektu P (1..9) i fid pada (projekt + 200 + grupa * 100 + numer pada). */
    constexpr int projectFid (int project) noexcept         { return 3000 + (project - 1) * 1000; }
    constexpr int padFid (int projectFileId, int pad) noexcept
    {
        return projectFileId + 200 + groupOfPad (pad) * 100 + sysexPadNumber (indexInGroup (pad));
    }

    // --- treść żądań FILE (przed packed7) -----------------------------------------------------------
    std::vector<uint8_t> fileInit (bool write);
    std::vector<uint8_t> listNodes (int page, int node);
    std::vector<uint8_t> metadataGet (int fid, int page, const std::string& key);
    std::vector<uint8_t> metadataSet (int fid, const std::string& json);
    std::vector<uint8_t> putOpen (int fid, int parent, uint32_t size, const std::string& name, uint8_t flags = 0x05);
    std::vector<uint8_t> putData (int page, const uint8_t* data, size_t size);
    std::vector<uint8_t> playFile (int fid);
    std::vector<uint8_t> getOpen (int fid);          // 03 00 fid offset=0
    std::vector<uint8_t> getData (int page);         // 03 01 page

    struct Node { int fid = 0; int flags = 0; uint32_t size = 0; std::string name; };

    /** Strona listy: false = koniec listy (odpowiedź bez wpisów). */
    bool parseListPage (const std::vector<uint8_t>& payload, int expectedPage, std::vector<Node>& out);

    /** Najdłuższa nazwa sampla przyjmowana przez urządzenie (OS 2.6: 17+ znaków = "invalid length"). */
    inline constexpr size_t maxSampleNameLength = 16;

    /** Nazwa sampla w urządzeniu: tylko ASCII 0x20..0x7E, bez cudzysłowów i ukośników, '_' / '-' = spacja,
        bez krótkich prefiksów paczki wielkimi literami, gdy za długa; do maxSampleNameLength znaków. */
    std::string sanitizeName (const std::string& name);

    /** Wartość liczbowa klucza z prostego JSON-a (np. {"active":3000}) albo fallback. */
    long jsonNumber (const std::string& json, const std::string& key, long fallback);
    double jsonDouble (const std::string& json, const std::string& key, double fallback);
    std::string jsonString (const std::string& json, const std::string& key);

    /** Głośność pada (sound.amplitude, 100 = jedność) -> dB. Krzywa zmierzona na 2.5.1 (kmorrill, measured-curves). */
    float amplitudeToDb (double amplitude) noexcept;

    /** Odwrotność amplitudeToDb: dB -> sound.amplitude (0..200, liczba całkowita). */
    int dbToAmplitude (float db) noexcept;

    /** Tempo projektu z jego pliku (TAR z pliku projektu 3000 + 1000 * (n - 1)): plik "settings", float32
        little-endian na bajcie 4 (wg ep133-mcp, OS 2.5.1). tar może być tylko początkiem pliku.
        Zwraca 1 = znalezione (bpm), 0 = potrzeba więcej danych, -1 = w tym pliku nie ma tempa. */
    int projectBpmFromTar (const std::vector<uint8_t>& tar, float& bpm) noexcept;

    /** Zmienia tempo w pliku "settings" całego TAR-u projektu (20..400). false = brak pliku settings. */
    bool setProjectBpmInTar (std::vector<uint8_t>& tar, float bpm) noexcept;
}
