#pragma once

#include "PadMap.h"
#include <array>

// Routing wyjść lustra: główne stereo (bus 0) + 16 dodatkowych stereo (bus 1..16).
// W UI: "main", "out 1".."out 16". Domyślnie grupa A -> out 1, B -> out 2, C -> out 3, D -> out 4.
// Gdy host wyłączył bus przypisany padowi, dźwięk idzie na main (nic nie ginie po cichu).

namespace pm
{
    constexpr int numAuxOutputs = 16;
    constexpr int numOutputBuses = 1 + numAuxOutputs; // 17
    constexpr int mainBus = 0;

    using BusMask = std::array<bool, numOutputBuses>;

    constexpr int defaultOutputForPad (int pad) noexcept
    {
        return isValidPad (pad) ? 1 + groupOfPad (pad) : mainBus;
    }

    /** Bus, na który faktycznie trafi pad przypisany do `assigned`, przy danych aktywnych busach. */
    inline int resolveOutputBus (int assigned, const BusMask& enabled) noexcept
    {
        if (assigned > 0 && assigned < numOutputBuses && enabled[(size_t) assigned])
            return assigned;

        return mainBus;
    }

    struct GroupMuteState
    {
        std::array<bool, numGroups> mute {};
        std::array<bool, numGroups> solo {};
        bool monitorDevice = false; // "monitor EP": lustro wyciszone, zostaje samo sterowanie
    };

    /** Czy grupa jest słyszalna w lustrze (solo ma pierwszeństwo przed mute). */
    inline bool isGroupAudible (const GroupMuteState& s, int group) noexcept
    {
        if (group < 0 || group >= numGroups || s.monitorDevice)
            return false;

        bool anySolo = false;
        for (bool b : s.solo)
            anySolo = anySolo || b;

        return anySolo ? s.solo[(size_t) group] : ! s.mute[(size_t) group];
    }
}
