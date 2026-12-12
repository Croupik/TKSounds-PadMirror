#pragma once

#include <juce_core/juce_core.h>
#include <vector>
#include "Core/PadMap.h"

namespace pm
{
    class SampleLibrary;
}

namespace pm::kit
{
    /** Zestawy (kity): sample jednej grupy (12 padów) albo całego zestawu (4 grupy, 48 padów) z ustawieniami padów.

        Kit na dysku = folder w getKitsFolder() z plikiem kit.xml i KOPIAMI sampli (kit działa po przeniesieniu
        na inny komputer i nie zależy od pamięci podręcznej sync). Slot urządzenia nie jest zapisywany - po
        wczytaniu sample idą do urządzenia jak nowe (auto send przy włączonym sync). */

    /** Ustawienia jednego pada kitu (kit grupy: indeks w grupie 0..11 ".", "0", "enter", "1".."9"; cały zestaw: pad 0..47). */
    struct PadEntry
    {
        int index = 0;
        juce::File file;
        float gainDb = 0.0f, pan = 0.0f, pitch = 0.0f;
        int gate = 0, output = 0, character = 0;
        float trimStart = 0.0f, trimEnd = 1.0f;
        int attack = 0, release = 255, choke = 0;
    };

    struct Kit
    {
        juce::String name;
        juce::File folder;
        std::vector<PadEntry> pads;    // tylko pady z samplem
        bool allGroups = false;        // cały zestaw (4 grupy, index = pad 0..47), inaczej jedna grupa (index 0..11)

        bool isValid() const noexcept { return ! pads.empty(); }
        const PadEntry* find (int index) const noexcept
        {
            for (auto& p : pads)
                if (p.index == index)
                    return &p;
            return nullptr;
        }
    };

    juce::File getKitsFolder();

    /** Pliki audio z listy przeciągniętych ścieżek: foldery rozwijane (z podfolderami, najwyżej 2 poziomy),
        kolejność naturalna wg nazwy (01, 02 ... 10). */
    juce::Array<juce::File> collectAudioFiles (const juce::StringArray& paths);

    /** Rozkład plików na pady grupy. Rozpoznane nazwy perkusji idą na stałe miejsca
        (kick ".", snare "0", clap "enter", hat zamknięty "1", hat otwarty "2"), reszta na wolne pady
        w kolejności czytania siatki (7 8 9 / 4 5 6 / 1 2 3 / . 0 enter - jak chop).
        Wynik: para (indeks w grupie, plik); najwyżej 12, nadmiar pominięty. */
    std::vector<std::pair<int, juce::File>> assignToGroup (const juce::Array<juce::File>& files);

    /** Podział plików na kolejne grupy (najwyżej maxGroups): każdy podfolder zaczyna nową grupę (folder kitów),
        ponad 12 plików = następna grupa. Gdy podział wg folderów nie mieści się, pliki idą po 12 bez względu na foldery.
        Pusty wynik = nie mieści się w maxGroups grupach (więcej niż maxGroups * 12 plików). */
    std::vector<juce::Array<juce::File>> splitIntoGroups (const juce::Array<juce::File>& files, int maxGroups);

    /** Rola perkusji rozpoznana z nazwy pliku: indeks w grupie albo -1. */
    int drumSlotForName (const juce::String& fileName);

    /** Kity w folderze kitów (posortowane wg nazwy). */
    juce::Array<juce::File> listKits();

    /** Wczytuje kit z folderu (kit.xml). Niepoprawny = isValid() false. */
    Kit loadKit (const juce::File& folder);

    /** Zapisuje grupę biblioteki (group < 0 = cały zestaw) jako kit (nazwa = nazwa folderu; istniejący kit o tej nazwie jest zastępowany).
        Zwraca folder kitu albo błąd w errorOut. */
    juce::File saveGroup (const SampleLibrary& library, int group, const juce::String& name, juce::String& errorOut);

    /** Zapis gotowego opisu (pliki z entries są kopiowane do folderu kitu) - wspólne dla saveGroup i testów. */
    juce::File writeKit (const juce::File& kitsRoot, const juce::String& name, const std::vector<PadEntry>& entries,
                         bool allGroups, juce::String& errorOut);

    /** Nazwa pliku w kicie bez numeru pada na początku ("01 " albo "a01 "). */
    juce::String withoutKitPrefix (const juce::String& fileName);

    constexpr const char* kitFileName = "kit.xml";
}
