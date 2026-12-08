#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include "Core/ShortMidiQueue.h"

namespace pm
{
    /** Bezpośrednie wyjście MIDI do urządzenia (juce::MidiOutput) - lista portów, automatyczne wykrycie
        po nazwie, obsługa portu zajętego przez DAW (Windows) i kolejka komunikatów z wątku audio.

        Wątki:
          - wątek wiadomości (UI / timer): lista urządzeń, wybór, otwieranie i zamykanie portu,
          - wątek audio: tylko enqueue() - bez blokad i alokacji,
          - wątek zegara (ClockSender): czyta kolejkę i wysyła przez sendNow(). */
    class MidiBridge
    {
    public:
        enum class State
        {
            off,            // nic nie wybrano
            connected,      // port otwarty
            busy,           // urządzenie jest, ale portu nie da się otworzyć (np. zajęty przez DAW)
            missing         // wybrane urządzenie nie jest podłączone
        };

        struct Status
        {
            State state = State::off;
            juce::String deviceName;
            juce::String message;   // czytelny komunikat dla UI (po polsku)
        };

        MidiBridge();
        ~MidiBridge();

        // --- wątek wiadomości ---------------------------------------------------------------------
        /** Odświeża listę portów, wykrywa urządzenie po nazwie, ponawia otwarcie po podłączeniu. Wołać z timera. */
        void refresh();

        juce::Array<juce::MidiDeviceInfo> getDevices() const;

        /** Wybór portu przez użytkownika (pusty identyfikator = brak portu). Zwraca true, gdy port się otworzył. */
        bool selectDevice (const juce::String& identifier);

        void setAutoDetect (bool shouldAutoDetect);
        bool getAutoDetect() const noexcept { return autoDetect; }

        Status getStatus() const;

        /** Do zapisu w stanie pluginu. */
        juce::String getSelectedName() const;
        juce::String getSelectedIdentifier() const;

        /** Odczyt ze stanu pluginu: najpierw identyfikator, a gdy go nie ma (inny komputer / port) - nazwa. */
        void restoreSelection (const juce::String& identifier, const juce::String& name, bool shouldAutoDetect);

        /** Zamyka port (np. przy przełączeniu na tryb "przez hosta", żeby zwolnić go dla DAW-a). */
        void setPortWanted (bool shouldBeOpen);

        /** Wejście MIDI urządzenia (pady / sekwencer urządzenia -> lustro). Niezależne od wyjścia: działa też
            w trybie "przez hosta" (Windows MIDI Services pozwala dzielić port z DAW-em). */
        void setInputWanted (bool shouldBeOpen);

        static bool looksLikeTargetDevice (const juce::String& deviceName);

        // --- dowolny wątek poza audio -------------------------------------------------------------
        bool sendNow (const uint8_t* bytes, int size);
        bool isOpen() const noexcept { return portOpen.load (std::memory_order_acquire); }

        /** Testy: zamiast portu komunikaty trafiają do funkcji (port uznany za otwarty). Wołać przed startem wątku zegara. */
        using TestSink = std::function<void (const uint8_t* bytes, int size)>;
        void setTestSink (TestSink sink);

        /** Komunikaty z urządzenia (wejście MIDI otwierane razem z wyjściem w trybie "port").
            Wołane na wątku MIDI systemu - ustawić raz, przed pierwszym refresh(). */
        using InputHandler = std::function<void (const uint8_t* bytes, int size)>;
        void setInputHandler (InputHandler h) { inputHandler = std::move (h); }
        bool isInputOpen() const noexcept { return inputOpen.load (std::memory_order_acquire); }
        juce::String getInputMessage() const;

        /** Zamyka wejście (wątek wiadomości) - właściciel handlera woła to w destruktorze, zanim zniszczy swoje dane. */
        void stopInput() { closeInput(); }

        /** Rośnie przy każdym otwarciu portu - procesor wysyła wtedy ponownie stan FX X / Y. */
        uint32_t getConnectionGeneration() const noexcept { return connectionGeneration.load (std::memory_order_acquire); }

        // --- wątek audio ----------------------------------------------------------------------------
        bool enqueue (const ShortMidi& m) noexcept { return queue.push (m); }

        ShortMidiQueue<4096>& getQueue() noexcept { return queue; }

    private:
        bool openPort (const juce::MidiDeviceInfo& info);
        void closePort();
        void updateInput (bool wanted, const juce::String& deviceName);
        void closeInput();

        struct InputCallback : juce::MidiInputCallback
        {
            explicit InputCallback (MidiBridge& b) : owner (b) {}
            void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m) override
            {
                if (owner.inputHandler != nullptr)
                    owner.inputHandler (m.getRawData(), m.getRawDataSize());
            }
            MidiBridge& owner;
        };

        InputHandler inputHandler;
        InputCallback inputCallback { *this };
        std::unique_ptr<juce::MidiInput> input;
        std::atomic<bool> inputOpen { false };
        juce::String inputMessage, failedInputName;      // chronione infoLock
        juce::String inputForDevice;                     // wątek wiadomości

        mutable juce::CriticalSection portLock;      // port: wątek wiadomości <-> wątek zegara (nigdy audio)
        std::unique_ptr<juce::MidiOutput> port;
        TestSink testSink;
        std::atomic<bool> portOpen { false };
        std::atomic<uint32_t> connectionGeneration { 0 };

        mutable juce::CriticalSection infoLock;
        juce::Array<juce::MidiDeviceInfo> devices;
        juce::String selectedIdentifier, selectedName;
        bool autoDetect = true;
        bool portWanted = true;
        bool inputWanted = true;
        bool userChoseNone = false;
        State state = State::off;
        juce::String message;
        double lastFailedOpenMs = -1.0e9;
        juce::String lastFailedIdentifier;

        ShortMidiQueue<4096> queue;

        JUCE_DECLARE_NON_COPYABLE (MidiBridge)
    };
}
