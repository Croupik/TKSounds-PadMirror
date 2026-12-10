#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>
#include <functional>
#include "Core/PadMap.h"

namespace pm::chop
{
    /** Cięcie długiego sampla na kawałki dla kolejnych padów.
        Wynik: granice kawałków w próbkach, rosnąco: { start, s1, s2, ..., end } (kawałków = size - 1). */

    /** Równe kawałki. */
    std::vector<int> equalSlices (int start, int end, int count);

    /** Kawałki od transjentów (wzrost energii), najwyżej maxSlices; pierwszy zaczyna się zawsze od start.
        Cięcia przesunięte do przejścia przez zero tuż przed uderzeniem. */
    std::vector<int> transientSlices (const juce::AudioBuffer<float>& buffer, double sampleRate,
                                      int start, int end, int maxSlices);

    /** Najwięcej kawałków = liczba padów w grupie. */
    constexpr int maxSlices = padsPerGroup;

    /** Pady dla kawałków: pierwszy kawałek zostaje na padzie źródłowym, reszta idzie na WOLNE pady -
        najpierw w grupie źródła, potem w kolejnych grupach, w kolejności czytania siatki
        (7 8 9 / 4 5 6 / 1 2 3 / . 0 enter). Zajęte pady są pomijane; brak wolnych = mniej kawałków. */
    std::vector<int> chopTargets (int sourcePad, int count, const std::function<bool (int pad)>& isFree);
}
