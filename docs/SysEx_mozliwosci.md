# PadMirror – co jeszcze da się zrobić przez SysEx (EP-133 / EP-40)

Przegląd z 2026-12-10. Źródła: opisy protokołu ep133-ppak (ZacharySBrown), ep133-mcp (wil-gerard),
ep-series-sysex (kmorrill), ep133-sysex (yggi), mcp-koii (benjaminr) + nasze testy na EP-133 OS 2.6.1.
Oznaczenia: **[sprawdzone]** = ktoś potwierdził na sprzęcie, **[niepewne]** = wywnioskowane albo sprzeczne opisy.

Ryzyko: 🟢 tylko odczyt · 🟡 zapis metadanych (łatwo cofnąć) · 🟠 zapis pliku projektu (może zepsuć projekt)
· 🔴 może zablokować urządzenie / wymagać formatu.

## Co już mamy

- Odczyt padów (sample, gain, pitch, pan, gate, przycięcie), pobieranie sampli, wysyłanie sampli do slotów 700–899,
  przypisanie / czyszczenie padów, gain / pitch / pan / trim do urządzenia.
- Tempo projektu: odczyt (plik `settings`, bajt 4) i zapis z DAW (zapis całego pliku projektu, test na P9).

## 1. Odczyt (bezpieczne 🟢)

| Funkcja | Jak | Uwagi |
|---|---|---|
| Info o urządzeniu: model, wersja OS, numer | komenda GREET (0x01) | [sprawdzone]; można pokazać „EP-133 OS 2.6.1” w pluginie i ostrzegać przy nieznanej wersji |
| Pad naciśnięty na EP → zaznaczenie w pluginie | zdarzenie METADATA_UPDATED z `active` (po FILE_INIT) | [sprawdzone]; działa też bez MIDI, pokazuje też wybór grupy |
| Aktywna grupa i pad na EP | metadane węzłów grup `{"active": …}` | [sprawdzone] |
| Lista projektów P1–P9 z tempem | odczyt plików projektów | trwa ok. 0,1–0,6 s na projekt |
| Lista wszystkich sampli w EP (przeglądarka 1–999) | LIST /sounds + metadane | [sprawdzone]; nazwa, długość, CRC; odsłuch w pluginie |
| Odsłuch sampla **na głośniku EP** | PLAYBACK 05 01 / 05 02 | [sprawdzone]; brak kontroli zakresu offsetu – podawać tylko poprawne |
| Wolne miejsce / zajęte sloty | LIST + rozmiary | pamięć całkowita nie jest nigdzie opisana [niepewne] |
| Patterny: nuty i automatyka faderów | pliki `patterns/aNN` w TAR projektu (8 B na zdarzenie, 96 PPQN) | [sprawdzone]; **import patternów EP jako MIDI do DAW** (przeciągnij klip) |
| Sceny i song mode | plik `scenes` (99 scen × 4 grupy, kolejka utworu) | [sprawdzone]; podgląd aranżacji, eksport całego utworu jako MIDI |
| Ustawienia FX (typ, X/Y, kompresor wyjścia) | `fx_settings` | [sprawdzone]; pokazać / zautomatyzować w pluginie |
| Sidechain grup | `fx_settings` bajty 144–159 | [częściowo sprawdzone] |
| Fadery grup (LVL, PTC, LPF, HPF, FX…) i przypisanie | `settings` od bajtu 24 / 216 | [sprawdzone dla LVL i FX] |
| Ustawienia pada spoza JSON: attack, release, time-stretch, choke group, kanał MIDI, root note | rekord pada 26 B w TAR | [sprawdzone]; lustro mogłoby grać obwiednię i choke jak EP |
| Sample BPM / tryb time-stretch slotu | metadane `sound.bpm`, `time.mode`, `sound.bars` | [sprawdzone]; lustro mogłoby rozciągać jak EP |
| Pętle sampla | `sound.loopstart / loopend` | [sprawdzone] |
| Kopia zapasowa projektów do pliku (.tar / .ppak) | odczyt TAR-ów + sampli | bez Sample Tool, z poziomu pluginu |

## 2. Zapis metadanych (🟡, cofnąć można zapisem starej wartości)

| Funkcja | Jak | Uwagi |
|---|---|---|
| Przełączanie projektu z pluginu (P1–P9) | `/projects` `{"active": fid}` | [sprawdzone]; zmiana na żywo, potem kilka s na „ustatkowanie” |
| Wybór grupy / pada na EP z pluginu | `{"active": …}` węzłów grup | [sprawdzone] |
| Attack / release, tryb gry (oneshot / key / legato), choke group, kanał MIDI pada | metadane pada | [sprawdzone]; uwaga: częściowy zapis bywa nadpisywany ustawieniami slotu |
| Time-stretch pada (off / bpm / bar) i BPM sampla | `time.mode`, `sound.bpm`, `sound.bars` | zakresy niejasne (60–180 lub 1–200) [niepewne] |
| Root note sampla (granie w KEY) | `sound.rootnote` | |
| Zmiana nazwy sampla na EP | `name` (max 16 znaków) | [sprawdzone] |
| Pętla sampla | `sound.loopstart / loopend` | |

## 3. Zapis pliku projektu (🟠 – jak tempo: czytamy cały TAR, zmieniamy, zapisujemy)

Każdy taki zapis przepisuje cały projekt. Zmiany zrobione na EP w tej samej sekundzie mogą przepaść.
Po zapisie trzeba ok. 6 s przed startem transportu.

| Funkcja | Uwagi |
|---|---|
| **Wysyłanie MIDI z DAW jako pattern na EP** (klip → pattern A01…) | format zdarzeń znany; błędy: `err pattern 71` (zły nagłówek – blokuje system plików do restartu) |
| Automatyka faderów w patternach | wartości 0–32767 (65535 = `err fader 93`) |
| Ustawianie scen / song mode z DAW | sceny wskazujące nieistniejące patterny = `err pattern 187` |
| Zmiana FX projektu (typ, X/Y, kompresor) z pluginu / automatyka | |
| Sidechain grup z pluginu | |
| Fadery grup (LVL itd.) z pluginu | |
| Przywracanie kopii projektu | to samo co „load project” w Sample Tool |
| Kopiowanie projektu P1 → P5 | odczyt + zapis pod innym numerem |
| Pełny eksport / import .ppak bez Sample Tool | |

## 4. Groźne (🔴)

| Operacja | Co może się stać |
|---|---|
| Przerwany odczyt pliku / nakładające się sesje (np. Sample Tool i plugin naraz) | zawieszenie, `err 8200` / `err lfs 6327`, restart konieczny (nam się to przydarzyło) |
| Plik `settings` zbudowany od zera | `ERROR CLOCK 43`, przetrwał restart, pomógł dopiero format pamięci |
| Zły nagłówek patternu, zerowe sygnatury scen | `err pattern 71` / `err scene 156`, w jednym przypadku format |
| Usuwanie sampli (DELETE `06 <fid>`) | nieodwracalne; np. „posprzątaj nieużywane sample” |
| Usuwanie / nadpisywanie projektów | nieodwracalne bez kopii |
| Aktualizacja firmware / DFU (`0x03`) | nieopisane, brak sposobu ratunku – **nie robić** |

## 5. Czego się nie da (wg źródeł)

- Swing, skala / tonacja, krzywa velocity, metronom, ustawienia MIDI (clock, kanał) – są globalne, nie ma ich w żadnym pliku ani węźle.
- Głośność główna – nieopisana.
- Zmiana sceny / patternu / punch-in FX na żywo przez MIDI lub SysEx – nie istnieje (tylko przez plik projektu).
- Fadery grup nie mają CC; CC12 / CC13 (FX X / Y) – sprzeczne opisy, w teście nic nie robiły.
- Program change – nieobsługiwany od OS 2.0.2.
- Restart urządzenia, format – tylko z przycisków.

## Moje propozycje (kolejność)

1. 🟢 Wersja OS i model z GREET + pad naciśnięty na EP zaznacza się w pluginie.
2. 🟢 Import patternów EP jako MIDI do DAW (przeciągnięcie).
3. 🟡 Przełącznik projektu P1–P9 w pluginie.
4. 🟢/🟡 Lustro gra attack / release / choke / time-stretch jak EP.
5. 🟠 Wysyłanie klipu MIDI z DAW jako pattern na EP (eksperyment, jak tempo).
6. 🟢 Kopia zapasowa projektów z pluginu.
