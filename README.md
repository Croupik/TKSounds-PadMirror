# TKSounds PadMirror

Instrument VST3 (na macOS także AU) dla samplera Teenage Engineering EP-133 K.O. II. Robi dwie rzeczy naraz:

1. **Sterowanie** – nuty, CC, FX X / Y (CC 12 / 13), MIDI clock i start/stop idą z toru DAW-a do urządzenia.
2. **Lustro** – plugin sam gra te same sample co urządzenie, każdy pad na wybranym wyjściu (główne stereo + 16 stereo),
   żeby kick, snare itd. trafiły w DAW-ie na osobne kanały miksera. Urządzenie ma tylko jedno wyjście stereo.

Plugin działa też bez podłączonego urządzenia (wtedy tylko lustro). Interfejs jest własnym projektem PadMirror,
bez logo i nazw producenta urządzenia.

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

Tryb keys urządzenia: pady jako klawiatura 0–127 (w lustrze: przełącznik *keys mode*, wybrany pad grany
chromatycznie, nuta 60 = oryginalna wysokość). CC: 1 vibrato, 12 FX X, 13 FX Y, 64 sustain. Program change
przekazywany tylko po włączeniu *prog. change (exp.)* – nie jest potwierdzony w instrukcji.

## FL Studio

### Wyjście MIDI do urządzenia

Okno pluginu, sekcja *device*, pole **midi out**:

- **port** (zalecane) – plugin sam otwiera port USB MIDI urządzenia. Lista *port* ma pozycję *auto* (wykrycie po
  nazwie). Na Windows port MIDI zwykle może mieć otwarty tylko jeden program, dlatego w FL Studio wyłącz ten port
  jako wyjście: *Options › MIDI settings › Output* – zaznacz urządzenie i upewnij się, że **nie** jest włączone.
  Gdy port jest zajęty, wyświetlacz pokazuje `DEV: PORT BUSY!`, a pod listą jest opis, co zrobić.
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

## LUNA (multi-out)

- Dodaj plugin na ścieżkę instrumentu. Dodatkowe wyjścia dodajesz z okna pluginu albo prawym klikiem
  (Ctrl + klik) na nazwie kanału w mikserze LUNA – każde wyjście staje się osobną ścieżką
  ([pomoc UA](https://help.uaudio.com/hc/en-us/articles/30088622351636-Using-Multi-Output-Plug-Ins-in-LUNA)).
- Usunięcie głównej ścieżki instrumentu usuwa też ścieżki jego wyjść.
- Port MIDI: jeśli LUNA ma otwarte wyjście MIDI urządzenia, użyj w pluginie trybu **host** albo wyłącz
  to urządzenie w ustawieniach MIDI LUNA, żeby tryb **port** (z zegarem) mógł go otworzyć.

## Sterowanie z urządzenia (urządzenie -> plugin / DAW)

Sprawdzone na sprzęcie (Windows, FL Studio otwarte w tle): urządzenie wysyła przez USB **nuty padów i nagranego
patternu** (np. pad grupy C = nuta 60, kanał 1) oraz **start / stop**. **Nie wysyła** zmiany grupy, gałek dźwięku
ani przycisku record – tego żaden plugin nie odczyta.

- **Pady i pattern urządzenia grają lustro** (tryb *port* albo *host*): plugin sam otwiera wejście MIDI urządzenia
  (Windows MIDI Services pozwala dzielić port z FL). Pad w oknie miga, a okno przechodzi na grupę, z której grasz
  (po dwóch uderzeniach z tej samej grupy – pattern z kilku grup nie skacze po oknie).
- **Pattern z urządzenia**: odtwarzany pattern wysyła **każdy krok jako nutę 60** (wysokość kroku) **na kanale MIDI pada**
  (sprawdzone na sprzęcie; nuta główna pada tego nie zmienia, zmienia tylko nutę pada granego na żywo). Pady
  rozróżnia się więc kanałem: w urządzeniu każdemu padowi z patternu ustaw inny kanał 2–16 (SHIFT + SOUND, strona
  MIDI, gałka X), a w pluginie przy tym samym padzie wybierz ten sam kanał w polu **ch** obok wyjścia. Kanał 1
  zostaw dla padów granych na żywo (wysyłają nuty 36–83 na kanale 1). Kanał nieprzypisany = nuta 60 trafia
  w pad „.” grupy C.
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
USB audio urządzenia; `fx` – CC 12 / 13 w trakcie dźwięku; `clock` – start + zegar 4 s.

## Clock, transport i opóźnienie (każdy DAW)

### Clock i transport

Przełącznik **clock** (pasek na dole) wysyła MIDI clock 24 PPQN oraz start/stop zgodnie z tempem i transportem
FL Studio. Zegar idzie z osobnego wątku o wysokim priorytecie (nie blokuje audio), w trybie *port*.
Start jest wysyłany tuż przed pierwszym taktem zegara. Gdy FL przestaje grać (albo przestaje przetwarzać
dźwięk), plugin wysyła stop.

### Kompensacja opóźnienia

Dźwięk z urządzenia wraca do DAW-a później niż gra lustro (MIDI → urządzenie → USB audio → DAW).
Ustaw **mirror delay** (0–500 ms) tak, żeby lustro pokrywało się z nagranym urządzeniem: nagraj krótki rytm
z obu źródeł i przesuwaj suwak, aż transjenty się pokryją (opóźnienie jest liczone co do próbki).

**monitor device** wycisza lustro (zostaje tylko sterowanie) – przydatne do porównania z oryginałem.
**m / s** pod grupami to mute / solo grup w lustrze.

### Gałki FX X / Y urządzenia (przywracanie i przejęcie)

Gałki urządzenia nie mają silnika, więc po zmianie FX X / Y z DAW-a ich fizyczne położenie nie zgadza się
z zapisaną wartością. Plugin robi dwie rzeczy (tylko tryb **port**):

- **przy każdym Play** (i po podłączeniu urządzenia) wysyła zapisane FX X / Y (CC 12 / 13), więc utwór zawsze
  startuje z tymi samymi wartościami, nawet gdy ktoś przekręcił gałkę;
- **knob pickup** (pasek na dole, domyślnie włączony): plugin otwiera też wejście MIDI urządzenia. Ruch gałki,
  która jest daleko od zapisanej wartości, jest ignorowany – plugin od razu odsyła do urządzenia zapisaną wartość
  (pod pokrętłem pojawia się pomarańczowe **czeka**). Gdy gałka przejdzie przez zapisaną wartość, przejmuje
  parametr (**gałka**): od tej chwili jej ruch zmienia FX X / Y w pluginie (z gestem – FL nagra to jako
  automatykę). Zmiana z automatyki albo z okna pluginu znowu „odczepia” gałkę.
  Wyłączony pickup: gałka zawsze od razu steruje parametrem.

Pickup działa tylko, jeśli urządzenie wysyła CC z gałek X / Y. Sprawdź to w panelu **device**: linia
`in:` pokazuje ostatnie komunikaty z urządzenia (np. `cc12=087 ch01`). Jeśli przy kręceniu gałką nic się nie
pojawia, urządzenie nie wysyła tych CC (sprawdź ustawienia MIDI out w urządzeniu) – wtedy zostaje samo
przywracanie przy Play. Jeśli wejście urządzenia jest zajęte przez DAW, panel pokaże komunikat: wyłącz wejście
urządzenia w ustawieniach MIDI DAW-a (wyjście może zostać używane przez plugin w trybie port).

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

- Przeciągnij plik WAV / AIFF / FLAC na pad (pad podświetla się konturem) albo kliknij dwukrotnie pad
  (wybór pliku), albo *load* w sekcji *pad*. Prawy klik: menu (load, clear, use as keys pad).
- Ustawienia pada: gain, pan, pitch (półtony), one-shot / gate, wyjście, **character** (off / 46.9k / 32k / 26.3k –
  przeliczenie do natywnych częstotliwości urządzenia 46 875 / 32 000 / 26 250 Hz, 16 bit, prosta interpolacja).
- Ponowne uderzenie pada ucisza jego poprzedni dźwięk (jak w urządzeniu).
- W stanie sesji zapisują się ścieżki plików i wszystkie ustawienia. Brakujący plik nie psuje sesji:
  pad pokazuje `brak: …`, a ścieżka zostaje zapisana dalej.
- **device slot** – numer dźwięku w urządzeniu (1–999), przygotowany pod etap 2 (upload sampli).

## Struktura

```
Source/
  Core/          czysta logika (testowana): PadMap, OutputRouting, ClockMath (harmonogram zegara),
                 ShortMidiQueue (kolejka bez blokad), TransportSnapshot (seqlock), KnobPickup (przejęcie gałek)
  Midi/          MidiBridge (port, wykrywanie, komunikaty), ClockSender (wątek zegara), PreciseTime
  Sampler/       SampleData (dekodowanie, wersje "charakteru"), SampleLibrary (ładowanie w tle, wymiana
                 między wątkami, stan), MirrorSampler (silnik głosów, routing, opóźnienie)
  Device/        IDeviceSampleUploader - interfejs pod etap 2 (bez logiki SysEx)
  UI/            MirrorLookAndFeel, PixelDisplay, PadGrid, PadInspector, DevicePanel
  PluginProcessor / PluginEditor / Parameters
Tests/           testy jednostkowe (juce::UnitTest)
Tools/capture_window.ps1   zrzut okna Standalone do PNG
Tools/midi_monitor.ps1     zapis MIDI z urządzenia do pliku (winmm)
Tools/Probe/               PadMirrorProbe - test urządzenia na sprzęcie (MIDI + pomiar USB audio)
Tools/FL/                  skrypt kontrolera FL Studio (play / record z urządzenia)
```

Wątek audio nie alokuje i nie blokuje: MIDI do portu idzie przez kolejkę bez blokad do wątku zegara, transport
przez seqlock, sample są podmieniane atomowo i zwalniane na wątku wiadomości po czasie karencji.

## Etap 2 (przygotowane, niezaimplementowane)

Wgrywanie sampli do slotów 1–999 przez USB MIDI SysEx (protokół nieudokumentowany). Jest interfejs
`pm::IDeviceSampleUploader` (`Source/Device`), pusta implementacja `NullSampleUploader`, numer slotu przy każdym
padzie (zapisywany w stanie) i nieaktywny przycisk *upload* w oknie.
