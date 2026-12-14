#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include "Core/EpSysex.h"

namespace pm::ep
{
    /** Klient systemu plików urządzenia przez SysEx (wgrywanie sampli, przypisanie do pada).
        Wszystkie metody są blokujące - wołać z wątku roboczego, nigdy z audio ani z wątku wiadomości.
        Ma własne porty MIDI (Windows MIDI Services pozwala otworzyć je obok DAW-a i mostu pluginu).

        Zasady bezpieczeństwa z opisu protokołu: jedna sesja naraz (nie uruchamiać równolegle oficjalnego
        narzędzia do sampli w przeglądarce), odczyt tylko do rozmiaru pliku, a ramka błędu firmware
        (F0 00 20 76 33 33 ...) przerywa wszystko - urządzenie trzeba wtedy wyłączyć i włączyć. */
    class EpFileClient : private juce::MidiInputCallback
    {
    public:
        EpFileClient() = default;
        ~EpFileClient() override;

        /** Otwiera wejście i wyjście urządzenia (najpierw po dokładnej nazwie, potem po rozpoznaniu nazwy). */
        juce::Result open (const juce::String& preferredName = {});
        void close();
        juce::String getDeviceName() const { return deviceName; }

        /** Bajt produktu w ramkach SysEx (model urządzenia). */
        void setProduct (uint8_t p) noexcept { product = p; }

        /** Nasłuchuje chwilę, czy urządzenie nie jest w pętli błędu (wtedy nic nie wysyłamy). */
        juce::Result preflight (int ms = 1200);

        juce::Result init (bool write, int* chunkSize = nullptr);
        juce::Result listSounds (std::vector<Node>& out);
        juce::Result listChildren (int node, std::vector<Node>& out);
        juce::Result getMetadata (int fid, const std::string& key, std::string& json);
        juce::Result setMetadata (int fid, const std::string& json);
        juce::Result activeProjectFid (int& fid);
        juce::Result play (int fid);

        using PageProgress = std::function<void (float fraction)>;

        /** Zapis surowego PCM (16 bit LE mono 46 875 Hz) do slotu 1..999 + metadane (nazwa, format). */
        juce::Result writeSound (int slot, const std::vector<uint8_t>& pcm, const std::string& name, PageProgress progress);

        /** Odczyt całego pliku (np. slotu sampla) - dokładnie do rozmiaru z odpowiedzi na otwarcie. */
        juce::Result readFile (int fid, std::vector<uint8_t>& data, PageProgress progress = nullptr);

        /** EKSPERYMENT: zapis całego pliku projektu (TAR) na miejsce projektu projectFid - jak "load project" w Sample Tool
            (put z flagami 6, rodzic /projects, nazwa "NN"). Niesprawdzone na urządzeniu poza testami. */
        juce::Result writeProject (int projectFid, const std::vector<uint8_t>& tar);
        /** Slot przypisany do pada (0 = pusty) w projekcie o danym fid. */
        juce::Result padSlot (int projectFileId, int pad, int& slot);

        /** Ramki urządzenia niebędące odpowiedzią na żądanie (zdarzenia systemu plików) - wątek MIDI. */
        std::function<void (const uint8_t* data, size_t size)> onUnsolicited;

        /** Usuwa sampel ze slotu (NIEODWRACALNE; pady, które go używały, urządzenie samo czyści). */
        juce::Result deleteSound (int slot);

        /** Przypisuje slot do pada (0..47) w projekcie o danym fid. */
        juce::Result assignPad (int projectFileId, int pad, int slot);

        /** Ostatnie surowe żądanie / odpowiedź - diagnostyka (narzędzie Probe). */
        juce::Result request (const std::vector<uint8_t>& raw, std::vector<uint8_t>& payload, int timeoutMs = 3000,
                              uint8_t command = cmdFile);

        /** GREET: tekst urządzenia "product:EP-133;os_version:2.6.1;..." (bez sesji plików). */
        juce::Result greet (juce::String& info);

    private:
        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;

        std::unique_ptr<juce::MidiInput> input;
        std::unique_ptr<juce::MidiOutput> output;
        juce::String deviceName;

        juce::CriticalSection lock;          // pending* i debug*
        int pendingId = -1;
        uint8_t pendingCommand = cmdFile;
        bool gotResponse = false;
        int pendingStatus = 0;
        std::vector<uint8_t> pendingPayload;
        std::string debugText;
        juce::WaitableEvent responseEvent;
        int nextRequestId = 0x300;
        std::atomic<uint8_t> product { productEp133 };
    };
}
