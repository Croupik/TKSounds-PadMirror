#include <juce_events/juce_events.h>
#include <cstdio>

namespace
{
    struct StdoutLogger : juce::Logger
    {
        void logMessage (const juce::String& message) override
        {
            std::printf ("%s\n", message.toRawUTF8());
            std::fflush (stdout);
        }
    };
}

// Uruchamia wszystkie testy juce::UnitTest (kategoria "PadMirror"). Kod wyjścia 1 = co najmniej jeden błąd.
int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;   // MessageManager dla MidiOutput
    StdoutLogger logger;
    juce::Logger::setCurrentLogger (&logger);

    juce::UnitTestRunner runner;
    runner.setAssertOnFailure (false);
    runner.runTestsInCategory ("PadMirror");

    int failures = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
        failures += runner.getResult (i)->failures;

    std::printf ("\nPadMirror tests: %d failure(s)\n", failures);
    juce::Logger::setCurrentLogger (nullptr);
    return failures == 0 ? 0 : 1;
}
