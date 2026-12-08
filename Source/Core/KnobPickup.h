#pragma once

#include <cstdlib>

// Miękkie przejęcie gałki (pickup / soft takeover).
//
// Gałki urządzenia to potencjometry bez silnika: po zmianie wartości z DAW-a ich pozycja nie zgadza się
// z zapisaną wartością. Gdy pickup jest włączony, ruch gałki jest ignorowany (plugin od razu odsyła
// do urządzenia zapisaną wartość), dopóki gałka nie przejdzie przez tę wartość. Od tego momentu gałka
// "trzyma" parametr i plugin za nią idzie - aż do zmiany wartości z innego źródła (automatyka, okno pluginu).

namespace pm
{
    class KnobPickup
    {
    public:
        enum class Action
        {
            follow,   // gałka steruje: ustaw parametr na wartość gałki
            hold      // gałka jeszcze nie przejęła: przywróć w urządzeniu zapisaną wartość
        };

        /** Tolerancja "trafienia" w wartość (gałka może przeskoczyć o kilka kroków przy szybkim ruchu). */
        static constexpr int tolerance = 2;

        /** Nowa wartość gałki (0..127) przy zapisanej wartości target. enabled = pickup włączony. */
        Action onKnob (int knob, int target, bool enabled) noexcept
        {
            if (! enabled)
                pickedUp = true;
            else if (! pickedUp)
            {
                const bool near = std::abs (knob - target) <= tolerance;
                const bool crossed = last >= 0 && ((last < target && knob >= target) || (last > target && knob <= target));
                pickedUp = near || crossed;
            }

            last = knob;

            if (pickedUp)
                lastFollowed = knob;

            return pickedUp ? Action::follow : Action::hold;
        }

        /** Wartość parametru zmieniła się z innego źródła niż gałka: gałka znów musi ją "złapać". */
        void parameterChanged (int newValue) noexcept
        {
            if (pickedUp && newValue != lastFollowed)
                pickedUp = false;
        }

        void reset() noexcept
        {
            pickedUp = false;
            last = lastFollowed = -1;
        }

        bool isPickedUp() const noexcept { return pickedUp; }
        int getLastKnob() const noexcept { return last; }

    private:
        bool pickedUp = false;
        int last = -1, lastFollowed = -1;
    };
}
