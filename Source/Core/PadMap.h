#pragma once

// Mapowanie padów urządzenia na nuty MIDI (wg oficjalnej instrukcji urządzenia - nie zmieniać).
//
//   4 grupy po 12 nut: A = 36-47, B = 48-59, C = 60-71, D = 72-83.
//   W każdej grupie: pierwsza nuta = pad ".", potem "0", "ENTER", a dalej "1".."9".
//
// Numeracja w kodzie: pad = grupa * 12 + indeks w grupie (0..47), indeks 0 = ".", 1 = "0", 2 = "ENTER",
// 3..11 = "1".."9". Siatka 3 x 4 jak klawiatura numeryczna: na górze 7 8 9, na dole . 0 ENTER.

namespace pm
{
    constexpr int numGroups     = 4;
    constexpr int padsPerGroup  = 12;
    constexpr int numPads       = numGroups * padsPerGroup;   // 48
    constexpr int firstPadNote  = 36;
    constexpr int lastPadNote   = firstPadNote + numPads - 1; // 83

    constexpr int gridColumns   = 3;
    constexpr int gridRows      = 4;

    constexpr bool isValidPad (int pad) noexcept            { return pad >= 0 && pad < numPads; }
    constexpr int groupOfPad (int pad) noexcept             { return pad / padsPerGroup; }
    constexpr int indexInGroup (int pad) noexcept           { return pad % padsPerGroup; }
    constexpr int padFromGroupIndex (int group, int index) noexcept { return group * padsPerGroup + index; }

    /** Nuta MIDI wysyłana / odbierana dla pada (tryb padów). */
    constexpr int noteForPad (int pad) noexcept             { return isValidPad (pad) ? firstPadNote + pad : -1; }

    /** Pad dla nuty MIDI albo -1, jeśli nuta nie leży w zakresie padów 36-83. */
    constexpr int padForNote (int note) noexcept
    {
        return (note >= firstPadNote && note <= lastPadNote) ? note - firstPadNote : -1;
    }

    constexpr char groupLetter (int group) noexcept         { return (char) ('a' + group); }

    /** Etykieta pada wg indeksu w grupie: ".", "0", "enter", "1".."9". */
    inline const char* padLabel (int indexInGroupValue) noexcept
    {
        static const char* labels[padsPerGroup] = { ".", "0", "enter", "1", "2", "3", "4", "5", "6", "7", "8", "9" };
        return (indexInGroupValue >= 0 && indexInGroupValue < padsPerGroup) ? labels[indexInGroupValue] : "?";
    }

    /** Indeks w grupie dla pozycji w siatce (wiersz 0 = góra, kolumna 0 = lewa). */
    constexpr int indexAtGrid (int row, int column) noexcept
    {
        if (row < 0 || row >= gridRows || column < 0 || column >= gridColumns)
            return -1;

        if (row == gridRows - 1)          // dolny rząd: "." "0" "ENTER"
            return column;

        // rząd 0: 7 8 9 (indeksy 9..11), rząd 1: 4 5 6 (6..8), rząd 2: 1 2 3 (3..5)
        return 3 + (2 - row) * 3 + column;
    }

    /** Odwrotność indexAtGrid: wiersz i kolumna dla indeksu w grupie. */
    constexpr int gridRowOfIndex (int index) noexcept       { return index < 3 ? gridRows - 1 : 2 - (index - 3) / 3; }
    constexpr int gridColumnOfIndex (int index) noexcept    { return index < 3 ? index : (index - 3) % 3; }

    /** Tryb keys urządzenia: pady jako chromatyczna klawiatura 0-127. */
    constexpr bool isValidKeysNote (int note) noexcept      { return note >= 0 && note <= 127; }

    /** Numery slotów dźwięków w urządzeniu (bank select / etap 2: upload). 0 = brak przypisania. */
    constexpr int minDeviceSlot = 1;
    constexpr int maxDeviceSlot = 999;

    /** Sloty, do których plugin wgrywa sample (decyzja użytkownika 2026-12-10: reszta biblioteki urządzenia nietknięta). */
    constexpr int firstUploadSlot = 700;
    constexpr int lastUploadSlot = 899;
}
