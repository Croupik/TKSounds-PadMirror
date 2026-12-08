#include <juce_core/juce_core.h>
#include "Core/OutputRouting.h"

class RoutingTests : public juce::UnitTest
{
public:
    RoutingTests() : UnitTest ("Output routing", "PadMirror") {}

    void runTest() override
    {
        using namespace pm;

        beginTest ("defaults: A -> out 1, B -> out 2, C -> out 3, D -> out 4");
        for (int pad = 0; pad < numPads; ++pad)
            expectEquals (defaultOutputForPad (pad), 1 + groupOfPad (pad));

        expectEquals (defaultOutputForPad (0), 1);
        expectEquals (defaultOutputForPad (12), 2);
        expectEquals (defaultOutputForPad (24), 3);
        expectEquals (defaultOutputForPad (47), 4);

        beginTest ("enabled bus is used as assigned");
        BusMask all {};
        all.fill (true);
        for (int bus = 0; bus < numOutputBuses; ++bus)
            expectEquals (resolveOutputBus (bus, all), bus);

        beginTest ("disabled or invalid bus falls back to main");
        BusMask onlyMain {};
        onlyMain[0] = true;
        for (int bus = 0; bus < numOutputBuses; ++bus)
            expectEquals (resolveOutputBus (bus, onlyMain), mainBus);

        expectEquals (resolveOutputBus (-3, all), mainBus);
        expectEquals (resolveOutputBus (17, all), mainBus);

        BusMask some = onlyMain;
        some[2] = true;
        expectEquals (resolveOutputBus (2, some), 2);
        expectEquals (resolveOutputBus (3, some), mainBus);

        beginTest ("mute / solo / monitor");
        GroupMuteState s;
        for (int g = 0; g < numGroups; ++g)
            expect (isGroupAudible (s, g));

        s.mute[1] = true;
        expect (isGroupAudible (s, 0));
        expect (! isGroupAudible (s, 1));

        s.solo[1] = true;   // solo wygrywa z mute, pozostałe grupy cichną
        expect (isGroupAudible (s, 1));
        expect (! isGroupAudible (s, 0));
        expect (! isGroupAudible (s, 2));

        s.solo[3] = true;
        expect (isGroupAudible (s, 3));

        s.monitorDevice = true;
        for (int g = 0; g < numGroups; ++g)
            expect (! isGroupAudible (s, g));
    }
};

static RoutingTests routingTests;
