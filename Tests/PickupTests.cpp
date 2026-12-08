#include <juce_core/juce_core.h>
#include "Core/KnobPickup.h"

class PickupTests : public juce::UnitTest
{
public:
    PickupTests() : UnitTest ("Knob pickup (soft takeover)", "PadMirror") {}

    void runTest() override
    {
        using pm::KnobPickup;
        using A = KnobPickup::Action;

        beginTest ("knob far from the stored value is held until it crosses it");
        {
            KnobPickup p;
            expect (p.onKnob (10, 80, true) == A::hold);
            expect (p.onKnob (40, 80, true) == A::hold);
            expect (p.onKnob (79, 80, true) == A::follow);   // w tolerancji
            expect (p.onKnob (60, 80, true) == A::follow);   // przejęta: idzie w dół
        }

        beginTest ("fast move jumping over the value still picks up");
        {
            KnobPickup p;
            expect (p.onKnob (100, 50, true) == A::hold);
            expect (p.onKnob (30, 50, true) == A::follow);
        }

        beginTest ("first touch exactly at the value picks up; external change releases");
        {
            KnobPickup p;
            expect (p.onKnob (64, 64, true) == A::follow);
            p.parameterChanged (64);                         // ta sama wartość (echo) - dalej trzyma
            expect (p.isPickedUp());
            p.parameterChanged (100);                        // automatyka zmieniła wartość
            expect (! p.isPickedUp());
            expect (p.onKnob (65, 100, true) == A::hold);
            expect (p.onKnob (101, 100, true) == A::follow);
        }

        beginTest ("pickup off: knob always follows");
        {
            KnobPickup p;
            expect (p.onKnob (0, 127, false) == A::follow);
        }
    }
};

static PickupTests pickupTests;
