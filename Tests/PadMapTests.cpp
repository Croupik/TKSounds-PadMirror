#include <juce_core/juce_core.h>
#include "Core/PadMap.h"

class PadMapTests : public juce::UnitTest
{
public:
    PadMapTests() : UnitTest ("Pad -> note mapping", "PadMirror") {}

    void runTest() override
    {
        using namespace pm;

        beginTest ("group ranges A 36-47, B 48-59, C 60-71, D 72-83");
        expectEquals (noteForPad (padFromGroupIndex (0, 0)), 36);
        expectEquals (noteForPad (padFromGroupIndex (0, 11)), 47);
        expectEquals (noteForPad (padFromGroupIndex (1, 0)), 48);
        expectEquals (noteForPad (padFromGroupIndex (1, 11)), 59);
        expectEquals (noteForPad (padFromGroupIndex (2, 0)), 60);
        expectEquals (noteForPad (padFromGroupIndex (2, 11)), 71);
        expectEquals (noteForPad (padFromGroupIndex (3, 0)), 72);
        expectEquals (noteForPad (padFromGroupIndex (3, 11)), 83);

        beginTest ("order inside group: . 0 ENTER 1..9");
        expectEquals (juce::String (padLabel (0)), juce::String ("."));
        expectEquals (juce::String (padLabel (1)), juce::String ("0"));
        expectEquals (juce::String (padLabel (2)), juce::String ("enter"));
        for (int digit = 1; digit <= 9; ++digit)
            expectEquals (juce::String (padLabel (2 + digit)), juce::String (digit));

        // Pad "1" grupy B = 48 + 3 = 51, pad "9" grupy D = 72 + 11 = 83
        expectEquals (noteForPad (padFromGroupIndex (1, 3)), 51);
        expectEquals (noteForPad (padFromGroupIndex (3, 11)), 83);

        beginTest ("note -> pad is the inverse, out of range = -1");
        for (int pad = 0; pad < numPads; ++pad)
            expectEquals (padForNote (noteForPad (pad)), pad);

        expectEquals (padForNote (35), -1);
        expectEquals (padForNote (84), -1);
        expectEquals (padForNote (0), -1);
        expectEquals (noteForPad (-1), -1);
        expectEquals (noteForPad (48), -1);

        beginTest ("grid is a numeric keypad: 7 8 9 on top, . 0 ENTER at the bottom");
        expectEquals (indexAtGrid (0, 0), 9);   // "7"
        expectEquals (indexAtGrid (0, 2), 11);  // "9"
        expectEquals (indexAtGrid (1, 0), 6);   // "4"
        expectEquals (indexAtGrid (2, 0), 3);   // "1"
        expectEquals (indexAtGrid (2, 2), 5);   // "3"
        expectEquals (indexAtGrid (3, 0), 0);   // "."
        expectEquals (indexAtGrid (3, 1), 1);   // "0"
        expectEquals (indexAtGrid (3, 2), 2);   // "ENTER"
        expectEquals (indexAtGrid (4, 0), -1);

        for (int idx = 0; idx < padsPerGroup; ++idx)
            expectEquals (indexAtGrid (gridRowOfIndex (idx), gridColumnOfIndex (idx)), idx);

        for (int idx = 0; idx < padsPerGroup; ++idx)
        {
            const auto label = juce::String (padLabel (idx));
            if (label.containsOnly ("0123456789") && label != "0")
                expectEquals (juce::String (padLabel (indexAtGrid (gridRowOfIndex (idx), gridColumnOfIndex (idx)))), label);
        }
    }
};

static PadMapTests padMapTests;
