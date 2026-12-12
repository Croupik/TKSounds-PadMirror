# TKSounds PadMirror

*[English](README.md) | Polski*

Instrument VST3 (na macOS także AU) dla samplerów Teenage Engineering z serii EP: EP-133 K.O. II, EP-40 riddim
i EP-1320 medieval (model wybierasz w *settings › device model*; okno przyjmuje kolory tego modelu). Robi dwie rzeczy naraz:

1. **Sterowanie** – nuty, CC, MIDI clock i start/stop idą z toru DAW-a do urządzenia; pady i pattern urządzenia
   grają z powrotem lustro (urządzenie z systemem 2.6+).
2. **Lustro** – plugin sam gra te same sample co urządzenie, każdy pad na wybranym wyjściu (główne stereo + 16 stereo),
   żeby kick, snare itd. trafiły w DAW-ie na osobne kanały miksera. Urządzenie ma tylko jedno wyjście stereo.

Do tego wymienia sample z urządzeniem przez USB (eksperymentalne):

- **sync with ep** (jeden przełącznik, w obie strony): plik upuszczony na pad trafia do wolnego slotu (700–899) w urządzeniu
  i jest przypisany do tego samego pada, dźwięk przypisany padowi na urządzeniu pojawia się w pluginie, a pad wyczyszczony
  w pluginie staje się pusty w urządzeniu; sampel o tej samej nazwie, który już jest w urządzeniu, nie jest wgrywany drugi raz,
- **trim / chop**: znaczniki start / end na przebiegu pada i cięcie długiego sampla na kawałki na kolejne pady,
- **kity**: folder sampli na grupę jednym upuszczeniem, zapis i wczytywanie kitów z odsłuchem.

Plugin działa też bez podłączonego urządzenia (wtedy tylko lustro). Interfejs jest własnym projektem PadMirror,
bez logo i nazw producenta urządzenia.

## Okno

![zakładka pads](docs/ui/padmirror_pads.png)

Okno działa jak aplikacja: nagłówek ze stanem urządzenia (model, projekt, tempo, sync), zakładki po lewej i dolny pasek
z najczęściej używanymi przełącznikami (clock, multi-out, monitor device, mirror delay / level, głosy, stan sync).

| Zakładka | Co tam jest |
|---|---|
| **pads** | pikselowy wyświetlacz (pad, sampel, tempo, fader), gałki gain / pitch pada, fader grupy, 12 padów grupy (a-d, m / s = mute / solo), ustawienia wybranego pada (trim, gain, pan, pitch, one-shot / gate, wyjście, character) |
| **kits** | zapisane kity z wyszukiwarką, podgląd padów kitu, strefa na folder sampli, zapis / wczytanie |
| **patterns** | patterny aktywnego projektu jako MIDI (przeciągnij wiersz do DAW-a), utwór, plik MIDI -> nowy pattern |
| **device** | projekty P1-P9, kopia zapasowa, pamięć sampli urządzenia, informacje o urządzeniu, sync tempa, ostatnie MIDI z urządzenia |
| **settings** | MIDI (wyjście, kanał, port, model), sync, lustro, clock, foldery, okno (rozmiar, motyw, zakładka startowa, pomoc) |

Zrzuty wszystkich zakładek: [`docs/ui`](docs/ui). Czcionka to IBM Plex Mono, wbudowana w plugin.
Przycisk **?** w nagłówku otwiera instrukcję w oknie, a większość elementów ma podpowiedzi.

## Obsługiwane urządzenia

| Model | Pady / MIDI | Wymiana sampli i sync (SysEx) |
|---|---|---|
| EP-133 K.O. II | sprawdzone | sprawdzone (OS 2.5.1 / 2.6) |
| EP-40 riddim | ta sama mapa nut co EP-133 (oficjalna instrukcja) | ten sam protokół plików z bajtem produktu `0x3c` (opis kmorrill/ep-series-sysex), **nie sprawdzone z PadMirror** |
| EP-1320 medieval | ustawienia EP-133 | ustawienia EP-133 |

> **Uwaga o EP-1320:** nie mam pewności, czy EP-1320 jest zgodny. Oficjalna instrukcja nie podaje mapy nut padów
> ani SysEx, a opis protokołu od społeczności go nie obejmuje, więc PadMirror używa po prostu konfiguracji EP-133.
> Daj znać, czy działa.

## Instalacja (Windows)

Pobierz z **[Releases](https://github.com/Croupik/TKSounds-PadMirror/releases/latest)**:

- `TKSounds_PadMirror_<wersja>_Setup.exe` (instalator, jest też w [`Installer/Output`](Installer/Output)), albo
- `TKSounds_PadMirror_<wersja>_Windows_VST3.zip` (wersja przenośna, bez instalatora): skopiuj `TKSounds PadMirror.vst3` do
  `C:\Program Files\Common Files\VST3` (potrzebne uprawnienia administratora) i przeskanuj pluginy w DAW; w ZIP-ie są też
  Standalone i skrypt FL Studio (`INSTALL.txt`).

Instalator instaluje plugin VST3 do `C:\Program Files\Common Files\VST3`, a do wyboru także wersję Standalone i skrypt kontrolera
FL Studio. Instalator nie jest podpisany cyfrowo, więc Windows SmartScreen może ostrzec: *Więcej informacji › Uruchom mimo to*.
Odinstalowanie: *Ustawienia › Aplikacje*.

Własny instalator (potrzebny Inno Setup 6): `.\Installer\build_installer.ps1`
(buduje plugin, potem instalator, wersja z `CMakeLists.txt`; `-NoBuild` = tylko instalator).

## Budowanie

Wymagania: CMake 3.22+, kompilator C++17, JUCE 9 (lokalnie w `C:\JUCE` / `~/JUCE`; jeśli go tam nie ma, CMake
pobierze JUCE przez FetchContent – inna ścieżka: `-DPADMIRROR_JUCE_DIR=...`).

**Windows (Visual Studio 2026)** – w PowerShell w tym folderze:

```powershell
.\build.ps1
```

Skrypt konfiguruje `build\`, buduje VST3, Standalone i testy, a potem uruchamia testy. Wyniki:

- `build\PadMirror_artefacts\Release\VST3\TKSounds PadMirror.vst3`
- `build\PadMirror_artefacts\Release\Standalone\TKSounds PadMirror.exe`

Ręcznie: `cmake -S . -B build -G "Visual Studio 18 2026" -A x64`, potem
`cmake --build build --config Release --target PadMirror_VST3 PadMirror_Standalone PadMirrorTests`.

**macOS:** `cmake -S . -B build -G Xcode && cmake --build build --config Release` (VST3, AU, Standalone; universal).

**Testy:** `build\PadMirrorTests_artefacts\Release\PadMirrorTests.exe` (albo `ctest -C Release` w `build`).
Sprawdzają mapowanie pad → nuta, generowanie clocka (także prawdziwy wątek zegara: odstępy i odchyłki taktów),
kolejkę MIDI, routing wyjść, mute / solo, opóźnienie lustra, gate, pitch i zapis / odczyt stanu z brakującym plikiem.

**Instalacja do systemu:** skopiuj `TKSounds PadMirror.vst3` do `C:\Program Files\Common Files\VST3`
(wymaga uprawnień administratora) albo w FL Studio dodaj folder `build\PadMirror_artefacts\Release\VST3`
w *Options › Manage plugins* i kliknij *Find plugins*.

## Mapowanie MIDI (wg instrukcji urządzenia)

| grupa | nuty | kolejność w grupie |
|---|---|---|
| A | 36–47 | `.`, `0`, `ENTER`, `1` … `9` |
| B | 48–59 | jw. |
| C | 60–71 | jw. |
| D | 72–83 | jw. |

CC przekazywane z toru do urządzenia (np. 1 vibrato, 64 sustain). Program change nie jest przekazywany.

## FL Studio

### Wyjście MIDI do urządzenia

Okno pluginu, zakładka *settings*, karta *midi*, pole **midi out**:

- **port** (zalecane) – plugin sam otwiera port USB MIDI urządzenia. Lista *port* ma pozycję *auto* (wykrycie po
  nazwie). Na Windows port MIDI zwykle może mieć otwarty tylko jeden program, dlatego w FL Studio wyłącz ten port
  jako wyjście: *Options › MIDI settings › Output* – zaznacz urządzenie i upewnij się, że **nie** jest włączone.
  Gdy port jest zajęty, nagłówek pokazuje `port busy` (zamknij port w drugim programie).
- **host** – MIDI wychodzi z pluginu do FL Studio (port wybierasz wtedy w FL: *Options › MIDI settings › Output*
  i numer portu w ustawieniach wrappera pluginu). Uwaga: format VST3 nie przenosi komunikatów zegara,
  więc w tym trybie **clock nie działa** – nuty i CC tak.
- **off** – samo lustro.

Kanał MIDI (**ch**) musi się zgadzać z kanałem ustawionym w urządzeniu.

### Multi-out (osobne kanały miksera)

1. W oknie pluginu zostaw włączone **multi-out** (pasek na dole). Domyślnie grupa A → out 1, B → out 2,
   C → out 3, D → out 4; dla każdego pada zmienisz to w sekcji *pad › out* (main, out 1–16).
2. W FL Studio otwórz ustawienia wrappera pluginu (ikona koła zębatego w lewym górnym rogu okna) → zakładka
   **Processing** → **Auto map outputs**. FL przypisze kolejne wyjścia pluginu do wolnych kanałów miksera.
   Ręcznie: w tej samej zakładce w części *Connections* wybierz kanał miksera dla każdego wyjścia.
3. Wyjście 1 pluginu w FL to *main*, wyjście 2 to *out 1* itd.

Jeśli DAW nie włączył jakiegoś wyjścia, pad przypisany do niego gra na *main* (w oknie pluginu widać wtedy
`main` na padzie i `→ main` przy polu *out*) – nic nie ginie po cichu.

## Reaper (multi-out i MIDI)

- Wstaw plugin przez *Insert › Virtual instrument on new track…*. Reaper zapyta, czy zbudować routing
  wielokanałowy dla wyjść instrumentu – zatwierdź: dostaniesz osobną ścieżkę dla każdego wyjścia
  (main, out 1 … out 16). Ręcznie: przycisk *I/O / Route* ścieżki z pluginem → liczba kanałów ścieżki 34,
  a na ścieżkach podrzędnych *receive* z par kanałów 3/4 (out 1), 5/6 (out 2) itd.
- Port MIDI urządzenia: w *Options › Preferences › Audio › MIDI Devices* ustaw wyjście urządzenia jako
  wyłączone (*Disabled*), żeby plugin mógł je otworzyć w trybie **port**. W trybie **host** zostaw je włączone
  i ustaw wyjście MIDI ścieżki (*Route › MIDI hardware output*) na urządzenie.

## Sterowanie z urządzenia (urządzenie -> plugin / DAW)

Sprawdzone na sprzęcie (Windows, FL Studio otwarte w tle): urządzenie wysyła przez USB **nuty padów i nagranego
patternu** (np. pad grupy C = nuta 60, kanał 1) oraz **start / stop**. **Nie wysyła** zmiany grupy, gałek dźwięku
ani przycisku record – tego żaden plugin nie odczyta.

- **Pady i pattern urządzenia grają lustro** (tryb *port* albo *host*): plugin sam otwiera wejście MIDI urządzenia
  (Windows MIDI Services pozwala dzielić port z FL). Pad w oknie miga, a okno przechodzi na grupę, z której grasz
  (po dwóch uderzeniach z tej samej grupy – pattern z kilku grup nie skacze po oknie).
- **System 2.6 i nowszy** (sprawdzone po aktualizacji i resecie): pattern wysyła **nuty z mapy padów na kanale 1**
  (A „.” = 36 …), tak jak pady grane na żywo – plugin rozpoznaje pady bez żadnych ustawień.
  Pad z własnym kanałem w 2.6 odbiera tylko na tym kanale, więc nie przypisuj padom kanałów. Przyciski funkcyjne,
  gałki i zmiana grupy nadal nie wysyłają MIDI. Otwarte narzędzie aktualizacji w przeglądarce odpytuje urządzenie
  przez SysEx – plugin te komunikaty pomija.
- **System 2.5 i starszy**: pattern wysyłał każdy krok jako nutę 60 na kanale pada – plugin tego nie obsługuje,
  zaktualizuj urządzenie do 2.6.
- **Nagrywanie nut z urządzenia w FL**: wejście „EP-133” w *Options › MIDI settings* włączone i skierowane na kanał
  pluginu. Nuty, które przyszły z urządzenia i wracają przez FL, plugin rozpoznaje (ta sama nuta do 300 ms) i nie
  odsyła ich do urządzenia – nic nie gra podwójnie. Nagrane w piano rollu nuty później grają urządzenie normalnie.
- **Play / record na urządzeniu → FL**: plugin nie może sterować transportem DAW-a, więc robi to skrypt FL
  `Tools/FL/TKSounds EP-133/device_TKSounds_EP133.py` (folder kopiujesz do
  `Dokumenty\Image-Line\FL Studio\Settings\Hardware`, w *MIDI settings* wejście EP-133 → *Controller type*
  „TKSounds EP-133”). Start / continue z urządzenia włącza nagrywanie i odtwarzanie w FL, stop zatrzymuje.
  Urządzenie musi wtedy **wysyłać** zegar (SHIFT + ERASE → **102**), a w pluginie wyłącz **clock**.
- Dwa sposoby pracy:
  - **FL prowadzi** (urządzenie 101 = odbiór zegara, plugin *clock* włączony): Play w FL startuje urządzenie.
  - **urządzenie prowadzi** (102 = wysyłanie, plugin *clock* wyłączony, skrypt FL): Play na urządzeniu startuje FL.
  Przy zegarze 100 (wyłączony, domyślnie) urządzenie ani nie rusza od startu z FL, ani FL od urządzenia.

### Diagnoza na sprzęcie

`build\PadMirrorProbe_artefacts\Release\PadMirrorProbe.exe` (budowane przez CMake, target `PadMirrorProbe`):
`listen 60` – co przychodzi z urządzenia; `notes` – wysyła nuty na kanałach 1–16 i mierzy dźwięk z wejścia
USB audio urządzenia; `clock` – start + zegar 4 s; `pad <nuta>` – jedno uderzenie + pomiar.
SysEx (wgrywanie sampli): `ep-info` (tylko odczyt: aktywny projekt, zajęte sloty), `ep-meta <fid>`,
`ep-upload <wav|tone> <slot>` (tylko do wolnego slotu), `ep-assign <pad 0–47> <slot>`, `ep-play <slot>`,
`ep-names [nazwa]` (tylko odczyt: nazwy wszystkich sampli, czas, powtórzone nazwy),
`ep-pad <plik.wav> <pad>` (cała ścieżka pluginu na tonie testowym), `ep-delete-test <slot>` (usuwa tylko ton testowy), `ep-pads` (sloty 48 padów aktywnego projektu), `ep-get <slot> <plik.wav>` (pobranie sampla), `ep-events <s>` (nasłuch zdarzeń).

## Clock, transport i opóźnienie (każdy DAW)

### Clock i transport

Przełącznik **clock** (pasek na dole) wysyła MIDI clock 24 PPQN oraz start/stop zgodnie z tempem i transportem
FL Studio. Zegar idzie z osobnego wątku o wysokim priorytecie (nie blokuje audio), w trybie *port*.
Gdy urządzenie samo wysyła zegar (prowadzi, np. ustawienie 102), plugin sam wyłącza swój **clock** (przycisk pokazuje „clock (ep)”) – przy włączonym urządzenie resetowało się przy zapisie nagrywanego patternu.
Start jest wysyłany tuż przed pierwszym taktem zegara. Gdy FL przestaje grać (albo przestaje przetwarzać
dźwięk), plugin wysyła stop.

**Tempo urządzenia.** Przy włączonym *sync with <model>* plugin czyta tempo aktywnego projektu z urządzenia (SysEx)
po kliknięciu **sync tempo**, które najpierw wysyła też tempo DAW-a do urządzenia (czyta cały plik projektu, co zajmuje urządzenie, więc nie co chwilę) i pokazuje je na wyświetlaczu (`bpm 120.0 ep  92.0`: DAW, potem urządzenie). Plugin nie zmienia tempa DAW-a.
W drugą stronę **eksperymentalnie**: gdy zmienisz tempo w DAW (i ustoi się ok. 1 s), plugin zapisuje je w aktywnym
projekcie urządzenia. Urządzenie trzyma tempo w pliku projektu, więc plugin czyta cały projekt i zapisuje go z nowym tempem
(jak *load project* w Sample Tool; sprawdzone na OS 2.6.1). Najpierw zrób kopię projektów.

### Kompensacja opóźnienia

Dźwięk z urządzenia wraca do DAW-a później niż gra lustro (MIDI → urządzenie → USB audio → DAW).
Ustaw **mirror delay** (0–500 ms) tak, żeby lustro pokrywało się z nagranym urządzeniem: nagraj krótki rytm
z obu źródeł i przesuwaj suwak, aż transjenty się pokryją (opóźnienie jest liczone co do próbki).

**monitor device** wycisza lustro (zostaje tylko sterowanie) – przydatne do porównania z oryginałem.
**m / s** pod grupami to mute / solo grup w lustrze.

### Gałki X / Y i fader grupy

Dwie gałki (zakładka *pads*, **x / y**) to **gain** i **pitch** (półtony) wybranego pada w lustrze – te same wartości co
suwaki w ustawieniach pada po prawej (dwuklik = 0). Są ustawieniem pada (zapisywanym w sesji), nie parametrem automatyki.
Gałki urządzenia nie wysyłają MIDI, więc ich nie odczytamy – jeśli pad ma brzmieć jak w urządzeniu, ustaw go tak samo.

**Fader** pod nimi to fader bieżącej grupy (jak FADER + pad na urządzeniu). W trybie **auto** sam przełącza się na parametr,
który zmienia się w patternie (ruchy fadera z klipu odtwarzanego przez PadMirror, CC 102-113) – nazwa nad siatką pokazuje który.
Klik w parametr w siatce (lvl, ptc, lpf, hpf, atk, rel, pan, tune, vel) wybiera go ręcznie (**fixed**; klik w *auto* = powrót),
a przesuwanie fadera w trakcie grania padów od razu zmienia dźwięk lustra. Dwuklik = wyłączony (ustawienie pada). tim, fx i mod
nie mają odpowiednika w lustrze (przerywana ramka). *reset group X faders* wyłącza wszystkie fadery grupy. Fader urządzenia
nie wysyła MIDI, więc samo urządzenie nie reaguje.

Zakładka *device* ma okienko z ostatnimi komunikatami z urządzenia (np. `in: note 036 v100 ch01`), ostatni widać też w pasku
bocznym. Jeśli wejście urządzenia jest zajęte przez DAW, pojawi się komunikat: wyłącz wejście urządzenia w ustawieniach MIDI DAW-a.
## Ustawienia urządzenia

Według oficjalnego przewodnika (sekcja SYSTEM): ustawienia systemowe otwiera **SHIFT + ERASE**, a parametry
wybiera się kodami liczbowymi. MIDI clock: **100** = wyłączony (domyślnie), **101** = tylko odbiór,
**102** = tylko wysyłanie – dla PadMirror ustaw **101** (odbiór), a gdy Play na urządzeniu ma startować FL – **102** (patrz „Sterowanie z urządzenia”). Kanał MIDI ustaw zgodnie z sekcją MIDI
przewodnika (taki sam jak pole **ch** w pluginie). Sprawdź przewodnik dla swojej wersji firmware:
<https://teenage.engineering/guides/ep-133/system>.

## Nagrywanie urządzenia przez USB audio

Od firmware 2.5 urządzenie działa jako zgodny z klasą interfejs USB audio (stereo). W FL Studio:

1. *Options › Audio settings*: jeśli używasz interfejsu audio (np. Focusrite) z ASIO, FL może korzystać tylko
   z jednego sterownika naraz – do nagrywania urządzenia przez USB wybierz **FL Studio ASIO** (pozwala
   łączyć wejście urządzenia z wyjściem innej karty) albo nagrywaj przez wyjście analogowe urządzenia
   do interfejsu.
2. Na wolnym kanale miksera wybierz wejście urządzenia (*Input* w prawym górnym rogu miksera), uzbrój nagrywanie.
3. Ustaw **mirror delay**, żeby lustro pokrywało się z nagraniem (patrz wyżej).

## Sample w lustrze

- Przeciągnij plik WAV / AIFF / FLAC na pad (pad podświetla się konturem)
  albo użyj *load* w sekcji *pad* (wybór pliku). Prawy klik: menu (load, clear, send to <model>).
- Ustawienia pada: gain, pan, pitch (półtony), one-shot / gate, wyjście, **character** (off / 46.9k / 32k / 26.3k –
  przeliczenie do natywnych częstotliwości urządzenia 46 875 / 32 000 / 26 250 Hz, 16 bit, prosta interpolacja).
- Ponowne uderzenie pada ucisza jego poprzedni dźwięk (jak w urządzeniu).
- W stanie sesji zapisują się ścieżki plików i wszystkie ustawienia. Brakujący plik nie psuje sesji:
  pad pokazuje `missing: …`, a ścieżka zostaje zapisana dalej.

## Kity

- **Folder na pad** (albo kilka plików naraz) wypełnia całą grupę pada: pliki z nazwą kick / bd → `.`, snare / sd → `0`,
  clap → `enter`, hat zamknięty / hh / ch → `1`, hat otwarty / oh → `2`; reszta na kolejne pady w kolejności
  7 8 9 / 4 5 6 / 1 2 3 / . 0 enter (jak chop), wg nazwy. Ponad 12 plików idzie do kolejnych grup (każdy podfolder
  zaczyna nową grupę - folder kitów wypełni a, b, c ...), najdalej do grupy d. Gdy sampli jest więcej niż padów od tej grupy
  do d (razem 4 x 12), pojawia się okno z checkboxami do wyboru; gdy mniej - uwaga, ile padów nie zostało wypełnionych
  (zostają bez zmian).
  Przy włączonym sync sample idą do urządzenia jak każdy wczytany plik.
- Zakładka **kits**: po lewej zapisane kity (z wyszukiwarką); klik w pad kitu = odsłuch (główne wyjście, ponowny klik zatrzymuje),
  podwójny klik w kit albo *load kit -> group X* wczytuje go do grupy widocznej w oknie (zastępuje całą grupę: pady
  bez sampla w kicie są czyszczone). *save group X as kit* kopiuje sample i ustawienia padów grupy (gain, pan, pitch,
  tryb, wyjście, character, trim, attack / release / choke) do kitu; ta sama nazwa zastępuje kit. *folder -> group X*
  działa jak upuszczenie folderu; folder można też upuścić na strefę pod padami.
- **Cały zestaw**: zaznacz *all 4 groups* przed *save*, żeby zapisać wszystkie pady grup a-d jako jeden kit (na liście `all`,
  pliki `a01 …` … `d12 …`; przyciski a / b / c / d przełączają podgląd). Wczytanie takiego kitu zastępuje wszystkie 4 grupy.
- Kity to foldery w `%APPDATA%\TKSounds\PadMirror\Kits` (kit.xml + kopie sampli) – można je skopiować na inny komputer
  albo komuś przekazać. Sloty urządzenia nie są zapisywane: wczytany kit trafia do nowych slotów (700–899).

## Zakładki patterns i device (przy włączonym sync)

Zakładki **patterns** i **device** działają przez to samo łącze SysEx co sync:

- **Projekty P1-P9** (*device*) - przełącza aktywny projekt urządzenia (*active* = bieżący).
- **Pamięć sampli** (*device*) - ile pamięci urządzenia jest zajęte, z pojemnością, którą podaje samo urządzenie
  (EP-133: wersja 64 MB albo 128 MB), liczba sampli we wszystkich slotach 1-999 i ile slotów pluginu 700-899 jest zajętych.
  Odczyt przy starcie sync, po otwarciu zakładki i co minutę.
- **Patterny -> MIDI** (*patterns*) - każdy pattern aktywnego projektu (i utwór złożony ze scen) jako wiersz (takty, nuty,
  kroki fadera, pady); przeciągnięcie wiersza (albo paska utworu) do DAW-a daje plik `.mid` (96 PPQN, tempo projektu,
  nuty 36-83 = pady jak w mapowaniu MIDI); dwuklik = pokaż plik. *read from device* czyta je od nowa.
  Pliki są w `%APPDATA%\TKSounds\PadMirror\Patterns`.
  **Ruchy faderów** nagrane w patternie (dotyczą całej grupy) są w pliku jako CC: **CC 102-113** = LVL, PTC, TIM, LPF,
  HPF, FX, ATK, REL, PAN, TUNE, VEL, MOD, na **kanale MIDI 1-4 = grupa A-D**, wartość 0-32767 -> 0-127.
  Dźwięk lustra w pluginie reaguje na nie przy odtwarzaniu klipu przez PadMirror: LVL, PTC, TUNE, PAN, LPF, HPF (filtry 12 dB),
  ATK / REL (nowe nuty) i VEL (stała siła uderzenia); TIM, FX i MOD nie mają odpowiednika w lustrze. CC 121 zeruje fadery grupy.
- **Plik MIDI -> nowy pattern (eksperyment)** (*patterns*) - `.mid` upuszczony na strefę (albo klik w nią = wybór pliku): nuty 36-83 stają się nowym patternem
  (pierwszy wolny numer) w każdej grupie z nutami; CC 102-113 na kanałach 1-4 stają się ruchami faderów tej grupy
  (krok co 6 ticków, jak nagrywa urządzenie; przerzedzane, gdy pattern przekroczyłby 255 zdarzeń). Cały plik projektu w urządzeniu jest zapisywany od nowa,
  więc najpierw zrób kopię projektu.
- **Kopia zapasowa** (*device*) - wszystkie projekty (`.tar`, *back up all projects*) i opcjonalnie wszystkie sample
  (WAV + JSON, *back up + samples*) do `Dokumenty\TKSounds PadMirror Backups\<data>`; karta pokazuje ostatnią kopię.
- **Tempo** (*device*) - *sync tempo* (zob. „Tempo urządzenia”) i kto prowadzi zegar (*ep leads* / *daw leads*).

Zakładka *device* pokazuje model, wersję OS, porty MIDI, stan zegara i sync. Pad naciśnięty na urządzeniu jest wybierany
w oknie, gdy DAW stoi, a lustro gra attack / release / grupę dławienia pada z urządzenia (czasy przybliżone,
time-stretch urządzenia nie jest odtwarzany).

## Struktura

```
Source/
  Core/          czysta logika (testowana): PadMap, OutputRouting, ClockMath (harmonogram zegara),
                 ShortMidiQueue (kolejka bez blokad), TransportSnapshot (seqlock), EpSysex (protokół SysEx)
  Midi/          MidiBridge (port, wykrywanie, komunikaty), ClockSender (wątek zegara), PreciseTime
  Sampler/       SampleData (dekodowanie, wersje "charakteru"), SampleLibrary (ładowanie w tle, wymiana
                 między wątkami, stan), MirrorSampler (silnik głosów, routing, opóźnienie)
  Device/        wgrywanie sampli przez SysEx: EpFileClient, EpAudio, DeviceLink (protokół: Core/EpSysex)
  UI/            MirrorLookAndFeel (kolory, czcionki, kontrolki), PixelDisplay, PadGrid, PadInspector, TrimView,
                 KitBrowser (zakładka kits), DeviceTools (zakładki patterns / device), DevicePanel, HelpOverlay (instrukcja ?)
Resources/Fonts/ IBM Plex Mono (SIL OFL 1.1), wbudowana w plugin
docs/ui/         zrzuty zakładek
  PluginProcessor / PluginEditor / Parameters
Tests/           testy jednostkowe (juce::UnitTest)
Tools/capture_window.ps1   zrzut okna Standalone do PNG
Tools/midi_monitor.ps1     zapis MIDI z urządzenia do pliku (winmm)
Tools/Probe/               PadMirrorProbe - test urządzenia na sprzęcie (MIDI + pomiar USB audio)
Tools/FL/                  skrypt kontrolera FL Studio (play / record z urządzenia)
```

Wątek audio nie alokuje i nie blokuje: MIDI do portu idzie przez kolejkę bez blokad do wątku zegara, transport
przez seqlock, sample są podmieniane atomowo i zwalniane na wątku wiadomości po czasie karencji.

## Synchronizacja z urządzeniem – sync with <model> (eksperymentalne)

Jeden przełącznik **sync with ep** (zakładka *settings*, domyślnie włączony) działa w obie strony. Urządzenie -> plugin: co ~2 s (z przerwą od play do stopu, na urządzeniu albo w DAW-ie) plugin czyta przez SysEx przypisania 48 padów
**aktywnego projektu** urządzenia (ok. 0,3 s na wszystkie). Gdy na urządzeniu przypiszesz padowi inny dźwięk albo zmienisz
jego ustawienia, lustro samo się aktualizuje:

- sampel ze slotu jest pobierany (ok. 0,25 s na sekundę dźwięku) do pamięci podręcznej
  `%APPDATA%\TKSounds\PadMirror\DeviceSamples` (cały sampel; w nazwie slot i suma kontrolna, więc ten sam dźwięk
  nie jest pobierany drugi raz); przycięcie start / end z pada ustawia znaczniki w lustrze,
- gain (`sound.amplitude`, krzywa zmierzona na 2.5.1), pitch, pan i one-shot / gate (`playmode` „key” = gate) przechodzą
  do ustawień pada w lustrze; character = off (sampel jest już w formacie urządzenia),
- pad wyczyszczony na urządzeniu czyści lustro – tylko jeśli lustro grało dźwięk z urządzenia; plik wczytany lokalnie
  na pad pusty w urządzeniu zostaje,
- przy pierwszym odczycie (otwarcie sesji) pady, które w lustrze już pochodzą z tego samego slotu, zostają z ustawieniami z okna,
- zmiana projektu na urządzeniu = całe lustro według nowego projektu.

Plugin -> urządzenie: plik wczytany na pad (przeciągnięcie, *load*, chop) jest wgrywany na ten sam pad (niżej), przycięcie
zmienione na przebiegu idzie jako start / end pada, a pad wyczyszczony przyciskiem *clear* staje się pusty w urządzeniu
(odpinane jest tylko przypisanie, dźwięk zostaje w bibliotece urządzenia). Gain, pitch i pan zmienione w oknie idą do tego samego pada
urządzenia, gdy wartość ustoi się ok. 0,4 s (tylko pady ze slotem w urządzeniu i wczytanym samplem; nie w trakcie grania urządzenia ani DAW-a),
a zmiany zrobione na urządzeniu (np. gałkami X / Y) wracają do pluginu przy następnym odczycie. Dolny pasek pokazuje stan sync: projekt i liczbę padów z dźwiękiem albo błąd (np. brak urządzenia –
ponowienie co 5 s). Przy pracy z narzędziem do sampli w przeglądarce wyłącz sync (urządzenie obsługuje jedną sesję naraz).
Obwiednia (attack / release) i grupy dławienia są czytane do lustra (w przybliżeniu); nie synchronizujemy: time stretch, pętli, efektów.
## Wgrywanie sampli do urządzenia (eksperymentalne)

Prawy klik na padzie: *send to <model>* / *send all loaded pads to <model>* wgrywa plik pada do urządzenia i przypisuje go do **tego samego pada w aktywnym projekcie** urządzenia – lustro
i urządzenie grają wtedy ten sam sampel.

Przy włączonym **sync with <model>** każdy plik wczytany na pad w oknie (przeciągnięcie, *load*, chop) idzie do urządzenia sam,
bez klikania. Nie są wysyłane: pady przywrócone przy otwarciu sesji, sample pobrane z urządzenia (sync) ani pliki, których
nie udało się wczytać. Kilka plików naraz trafia do kolejki.

**Przycinanie i chop.** Przebieg w ustawieniach pada ma znaczniki start / end (przeciąganie; podwójny klik = cały sampel); lustro gra
tylko ten fragment, a pad w urządzeniu dostaje ten sam start / end. **chop** tnie zaznaczony fragment na najwyżej 12 kawałków (na uderzeniach
albo równo). Pierwszy kawałek zostaje na tym padzie, pozostałe trafiają na **wolne (puste) pady**: najpierw w tej samej grupie,
potem w kolejnych (7 8 9 / 4 5 6 / 1 2 3 / . 0 enter). Pady z samplem nigdy nie są nadpisywane; gdy wolnych padów jest za mało,
sampel jest cięty na mniej kawałków, więc nic nie ginie. Kawałki są zapisywane jako WAV w `%APPDATA%\TKSounds\PadMirror\Chops`.

- **Bez duplikatów**: przed wgraniem plugin czyta nazwy wszystkich sampli w urządzeniu (wszystkie sloty 1-999; za pierwszym
  razem ok. 4 s na 400 sampli, potem z pamięci). Jeśli sampel o tej samej nazwie (bez względu na wielkość liter) już tam jest,
  pad dostaje ten slot i nic nie jest wgrywane drugi raz.
- Nowe sample trafiają tylko do slotów **700–899** (poprzedni slot pada, jeśli jest wolny, inaczej pierwszy wolny),
  więc reszta biblioteki urządzenia jest nietknięta.
- Plik jest zamieniany na mono 46 875 Hz 16 bit (urządzenie i tak przechowuje sample w tym formacie), maks. 120 s.
- Nazwa sampla w urządzeniu: maks. 16 znaków (OS 2.6 odrzuca dłuższe komunikatem „invalid length”); `_` / `-` = spacja,
  krótkie prefiksy paczek wielkimi literami (np. „TRKTRN_MMV_” ze Splice) są pomijane. Gdy nazwa mimo to zostanie odrzucona,
  sampel dostaje nazwę „slot N” – i tak jest przypisany do pada.
  Wysyłanie trwa ok. 3 s na 1 s dźwięku; postęp i wynik są na dole ustawień pada.
- Plugin nie nadpisuje sampli, które już są w urządzeniu, i nic nie usuwa.
- Po udanym wysłaniu przy padzie zapisuje się numer slotu, a lustro przełącza się na *character 46.9k*
  (ta sama częstotliwość co w urządzeniu). Ustawienia dźwięku pada w urządzeniu (pitch, głośność…) zostają domyślne.
- Działa w trybach *port* i *host* (plugin otwiera na chwilę własne porty MIDI urządzenia). W tym czasie zamknij
  oficjalne narzędzie do sampli w przeglądarce – urządzenie obsługuje tylko jedną taką sesję naraz.
- Gdy urządzenie zgłosi błąd firmware, plugin przerywa kolejkę i prosi o wyłączenie i włączenie urządzenia.

Protokół (SysEx „system plików”, którego używa oficjalne narzędzie) nie jest opisany przez producenta. Implementacja
wg dokumentacji społeczności: [kmorrill/ep-series-sysex](https://github.com/kmorrill/ep-series-sysex) (MIT) i
[ZacharySBrown/ep133-ppak](https://github.com/ZacharySBrown/ep133-ppak) (MIT), sprawdzonych na systemie 2.5.1.
Na systemie 2.6 sprawdzone tutaj na sprzęcie 2026-12-09: odczyt listy sampli i aktywnego projektu, upload do wolnego
slotu, przypisanie do pada (metadana `sym`), odsłuch (pomiar USB audio). Kod: `Source/Core/EpSysex.*` (ramki, packed7,
testy w `Tests/EpSysexTests.cpp`), `Source/Device/EpFileClient.*` (sesja), `EpAudio.*` (konwersja),
`DeviceLink.*` (kolejka w wątku tła).

## Rozwiązywanie problemów / FAQ

Jeśli poniższe nie pomaga, zgłoś problem (issue) z modelem urządzenia, wersją systemu (zakładka *device*), DAW-em i opisem, co robiłeś.

**Urządzenie zawiesiło się albo zrestartowało przy włączonym sync.** Wyłącz i włącz urządzenie, potem znów włącz *sync*.
Sync stoi od play do stopu (na urządzeniu albo w DAW-ie), a cały projekt czyta tylko po kliknięciu **sync tempo**
albo otwarciu zakładki **patterns**. Jeśli to się powtarza, wyłącz *sync* i napisz, co wtedy robiłeś.

**Urządzenie restartuje się przy zapisie nagranego patternu.** Działo się tak, gdy urządzenie prowadziło zegar (wysyła clock
i startuje DAW, ustawienie 102), a w pluginie był włączony **clock**. Plugin sam wyłącza teraz swój clock, gdy dostaje zegar
z urządzenia (przycisk pokazuje `clock (ep)`). Clock pluginu włączaj tylko wtedy, gdy DAW prowadzi urządzenie (ustawienie 101).

**Sync pokazuje `no device (or busy) - retrying`.** Urządzenie nie jest podłączone, jest zajęte (gra, nagrywa, zapisuje)
albo jego połączenia SysEx używa inny program (np. narzędzie sampli w przeglądarce). Sync ponawia co kilka sekund – zamknij inny program.

**Sync pokazuje `paused while the device plays`.** To normalne: gdy gra urządzenie albo DAW, nic nie jest czytane ani zapisywane.
Zmiany z tego czasu (gałki, sample, tempo, patterny) idą ok. 3 s po stopie.

**Tempo `ep` na wyświetlaczu jest stare.** Tempo urządzenia jest czytane tylko po kliknięciu **sync tempo**
(które najpierw wysyła też tempo DAW-a do urządzenia).

**Przy wyłączonym clocku pady nadal grają na urządzeniu.** To normalne: **clock** wysyła tylko MIDI clock i start/stop.
Nuty z padów, klawiatury i piano rolla zawsze idą do urządzenia.

**Brakuje patternów albo lista w zakładce patterns jest pusta.** Po nagraniu nowego patternu kliknij **read from device**.
Projekt bez patternów daje pustą listę.

**Pamięć sampli pokazuje `turn on sync`.** Pamięć i lista sampli są czytane przez to samo łącze SysEx co sync, więc potrzebują
włączonego *sync with ep* (i podłączonego urządzenia).

**Sampel upuszczony na pad nie został wgrany.** Jeśli w urządzeniu jest już sampel o tej samej nazwie, pad dostaje ten slot
(bez duplikatów); status pada pokazuje `(already on device)`. Jeśli to inny dźwięk, zmień nazwę pliku.

**Plik MIDI upuszczony jako nowy pattern nie pojawia się w urządzeniu (eksperyment).** Brane są tylko nuty 36-83
(36 = pad `.` grupy A, zob. mapowanie MIDI), do 255 nut na grupę, pierwszy wolny numer patternu w każdej grupie.
Cały plik projektu jest zapisywany od nowa – najpierw zrób kopię (**back up all projects**) i testuj na zapasowym projekcie.

**Lustro brzmi inaczej niż urządzenie.** Attack, release i grupy dławienia są przybliżone; time stretch,
pętle i efekty urządzenia nie są odtwarzane.

## Licencja

TKSounds PadMirror jest wolnym oprogramowaniem na licencji **GNU Affero General Public License v3.0** (plik `LICENSE`).
Możesz go pobierać, używać, zmieniać i rozpowszechniać; zmienione wersje rozpowszechniasz na tej samej licencji, z kodem źródłowym.
AGPLv3 wynika z JUCE: moduły JUCE są dostępne jako open source właśnie na AGPLv3 (albo na licencji komercyjnej JUCE).

- Protokół systemu plików urządzenia opisano na podstawie projektów społeczności na licencji MIT:
  [kmorrill/ep-series-sysex](https://github.com/kmorrill/ep-series-sysex) i
  [ZacharySBrown/ep133-ppak](https://github.com/ZacharySBrown/ep133-ppak) (krzywa głośności pada z pomiarów kmorrill).
- Krój okna to [IBM Plex Mono](https://github.com/IBM/plex) (Copyright IBM Corp.), wbudowany na licencji SIL Open Font License 1.1
  (`Resources/Fonts/OFL.txt`).
- Projekt nie jest powiązany z teenage engineering. EP-133 i K.O. II są znakami towarowymi ich właścicieli; nazwy służą
  wyłącznie do opisu zgodności. Funkcje SysEx są eksperymentalne i korzystasz z nich na własną odpowiedzialność.
