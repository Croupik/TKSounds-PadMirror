# TKSounds PadMirror

*English | [Polski](README.pl.md)*

A VST3 instrument (plus AU on macOS) for the Teenage Engineering EP-series samplers: EP-133 K.O. II, EP-40 riddim
and EP-1320 medieval (choose the model in *settings › device model*; the window takes the colours of that model).
It does two things at once:

1. **Control**: notes, CC, MIDI clock and start/stop go from the DAW track to the device; the device pads and
   recorded patterns play the mirror back (device OS 2.6+).
2. **Mirror**: the plugin plays the same samples as the device itself, each pad on its own output (main stereo + 16 stereo),
   so kick, snare etc. land on separate mixer channels in the DAW. The device itself has only one stereo output.

On top of that it can exchange samples with the device over USB (experimental):

- **sync with <model>** (one switch, both ways): a file dropped on a pad goes to a free slot (700–899) on the device and is assigned
  to the same pad, a sound you assign to a pad on the device shows up in the plugin, and a pad cleared in the plugin
  becomes empty on the device,
- **trim / chop**: start / end markers on the pad's waveform, and cutting a long sample into slices on the following pads.
- **kits**: a folder of samples onto a group in one drop, kits saved and loaded per group, with preview.

The plugin also works without the device connected (mirror only). The interface is PadMirror's own design, with no
logos or names of the device maker.

## The window

![pads tab](docs/ui/padmirror_pads.png)

The window works like an app: a header with the device status (model, project, tempo, sync), tabs on the left and a bottom
bar with the most used switches (clock, multi-out, monitor device, mirror delay / level, voices, sync status).

| Tab | What is there |
|---|---|
| **pads** | pixel display (pad, sample, tempo, fader), the pad gain / pitch knobs, the group fader, 12 pads of the group (a-d, m / s = mute / solo), the selected pad's settings (trim, gain, pan, pitch, one-shot / gate, output, character) |
| **kits** | saved kits with search, preview of a kit's pads, drop zone for a folder of samples, save / load |
| **patterns** | patterns of the active device project as MIDI (drag a row into the DAW), song, MIDI file -> new pattern |
| **device** | projects P1-P9, backup, sample memory of the device, device info, tempo sync, the last MIDI from the device |
| **settings** | MIDI (out, channel, port, model), sync, mirror, clock, folders, window (size, theme, start tab, help) |

Screenshots of every tab: [`docs/ui`](docs/ui). The font is IBM Plex Mono, built into the plugin.
The **?** button in the header opens the in-window guide, and most controls have tooltips.

## Supported devices

| Model | Pads / MIDI | Sample transfer and sync (SysEx) |
|---|---|---|
| EP-133 K.O. II | tested | tested (OS 2.5.1 / 2.6) |
| EP-40 riddim | same note map as EP-133 (official guide) | same file protocol with product byte `0x3c` (documented by kmorrill/ep-series-sysex), **not tested with PadMirror** |
| EP-1320 medieval | uses the EP-133 settings | uses the EP-133 settings |

> **Note on EP-1320:** I am not sure the EP-1320 is compatible. Its official guide does not publish a pad note map
> or SysEx, and the community protocol documentation does not cover it, so PadMirror simply uses the EP-133
> configuration. Please report whether it works.

## Installing (Windows)

Download from **[Releases](https://github.com/Croupik/TKSounds-PadMirror/releases/latest)**:

- `TKSounds_PadMirror_<version>_Setup.exe` (installer, also in [`Installer/Output`](Installer/Output)), or
- `TKSounds_PadMirror_<version>_Windows_VST3.zip` (portable, no installer): copy `TKSounds PadMirror.vst3` to
  `C:\Program Files\Common Files\VST3` (needs administrator permission) and rescan plugins in your DAW; the ZIP also has
  the Standalone app and the FL Studio script (`INSTALL.txt`).

The installer puts the VST3 plugin in `C:\Program Files\Common Files\VST3`, and optionally the Standalone app and the FL Studio
controller script. The installer is not code-signed, so Windows SmartScreen may warn you: *More info › Run anyway*.
Uninstall from *Settings › Apps*.

To build the installer yourself (Inno Setup 6 needed): `.\Installer\build_installer.ps1`
(builds the plugin, then the installer, with the version from `CMakeLists.txt`; `-NoBuild` = installer only).

## Building

Requirements: CMake 3.22+, a C++17 compiler, JUCE 9 (locally in `C:\JUCE` / `~/JUCE`; if it is not there, CMake
fetches JUCE with FetchContent; another path: `-DPADMIRROR_JUCE_DIR=...`).

**Windows (Visual Studio 2026)**, in PowerShell in this folder:

```powershell
.\build.ps1
```

The script configures `build\`, builds the VST3, the Standalone app and the tests, then runs the tests. Results:

- `build\PadMirror_artefacts\Release\VST3\TKSounds PadMirror.vst3`
- `build\PadMirror_artefacts\Release\Standalone\TKSounds PadMirror.exe`

Manually: `cmake -S . -B build -G "Visual Studio 18 2026" -A x64`, then
`cmake --build build --config Release --target PadMirror_VST3 PadMirror_Standalone PadMirrorTests`.

**macOS:** `cmake -S . -B build -G Xcode && cmake --build build --config Release` (VST3, AU, Standalone; universal).

**Tests:** `build\PadMirrorTests_artefacts\Release\PadMirrorTests.exe` (or `ctest -C Release` in `build`).
They cover the pad → note map, clock generation (including the real clock thread: tick spacing and jitter),
the MIDI queue, output routing, mute / solo, mirror delay, gate, pitch, state save / load with a missing file,
and the SysEx framing used for sample transfer.

**Installing:** copy `TKSounds PadMirror.vst3` to `C:\Program Files\Common Files\VST3`
(needs administrator rights), or in FL Studio add the folder `build\PadMirror_artefacts\Release\VST3`
under *Options › Manage plugins* and click *Find plugins*.

## MIDI map (from the device manual)

| group | notes | order within the group |
|---|---|---|
| A | 36–47 | `.`, `0`, `ENTER`, `1` … `9` |
| B | 48–59 | same |
| C | 60–71 | same |
| D | 72–83 | same |

CC messages are passed from the track to the device (e.g. 1 vibrato, 64 sustain). Program change is not passed on.

## FL Studio

### MIDI output to the device

Plugin window, *settings* tab, *midi* card, **midi out** field:

- **port** (recommended): the plugin opens the device's USB MIDI port itself. The *port* list has an *auto* entry
  (detection by name). On Windows a MIDI port can usually be opened by one program only, so disable that port
  as an output in FL Studio: *Options › MIDI settings › Output*, select the device and make sure it is **not** enabled.
  When the port is busy, the header shows `port busy` (close the port in the other program).
- **host**: MIDI goes from the plugin to FL Studio (choose the port in FL: *Options › MIDI settings › Output*
  and the port number in the plugin wrapper settings). Note: the VST3 format does not carry clock messages,
  so in this mode **clock does not work**; notes and CC do.
- **off**: mirror only.

The MIDI channel (**ch**) must match the channel set on the device.

### Multi-out (separate mixer channels)

1. Leave **multi-out** on in the plugin window (bottom bar). By default group A → out 1, B → out 2,
   C → out 3, D → out 4; change it per pad in *pad › out* (main, out 1–16).
2. In FL Studio open the plugin wrapper settings (gear icon, top left of the plugin window) → **Processing** tab
   → **Auto map outputs**. FL assigns the plugin outputs to free mixer channels.
   Manually: in the same tab, under *Connections*, pick a mixer channel for each output.
3. Plugin output 1 in FL is *main*, output 2 is *out 1*, and so on.

If the DAW has not enabled an output, a pad assigned to it plays on *main* (the plugin window then shows
`main` on the pad and `→ main` next to the *out* field), so nothing goes silent.

## Reaper (multi-out and MIDI)

- Insert the plugin with *Insert › Virtual instrument on new track…*. Reaper asks whether to build multichannel
  routing for the instrument outputs; accept it and you get a track per output
  (main, out 1 … out 16). Manually: the *I/O / Route* button of the plugin track → 34 track channels,
  and on the child tracks a *receive* from channel pairs 3/4 (out 1), 5/6 (out 2) and so on.
- Device MIDI port: in *Options › Preferences › Audio › MIDI Devices* set the device output to
  *Disabled* so the plugin can open it in **port** mode. In **host** mode leave it enabled
  and set the track's MIDI output (*Route › MIDI hardware output*) to the device.


## Controlling from the device (device → plugin / DAW)

Tested on hardware (Windows, FL Studio open in the background): over USB the device sends **the notes of the pads and of
the recorded pattern** (e.g. a group C pad = note 60, channel 1) plus **start / stop**. It does **not** send group changes,
sound knobs or the record button, so no plugin can read those.

- **The device pads and pattern play the mirror** (*port* or *host* mode): the plugin opens the device's MIDI input
  itself (Windows MIDI Services lets it share the port with FL). The pad flashes in the window, and the window jumps to the
  group you are playing (after two hits from the same group, so a pattern across several groups does not make it jump around).
- **OS 2.6 and later** (tested after updating and resetting): the pattern sends **notes from the pad map on channel 1**
  (A "." = 36 …), the same as pads played live, so the plugin recognises the pads with no setup.
  On 2.6 a pad with its own channel only listens on that channel, so do not assign channels to pads. Function buttons,
  knobs and group changes still send no MIDI. The update tool open in a browser polls the device over SysEx;
  the plugin ignores those messages.
- **OS 2.5 and earlier**: the pattern sent every step as note 60 on the pad's channel; the plugin does not support that,
  so update the device to 2.6.
- **Recording device notes in FL**: the "EP-133" input in *Options › MIDI settings* enabled and routed to the plugin's
  channel. The plugin recognises notes that came from the device and return through FL (same note within 300 ms) and does
  not send them back to the device, so nothing plays twice. Notes recorded in the piano roll play the device normally later.
- **Play / record on the device → FL**: a plugin cannot control the DAW transport, so an FL script does it:
  `Tools/FL/TKSounds EP-133/device_TKSounds_EP133.py` (copy the folder to
  `Documents\Image-Line\FL Studio\Settings\Hardware`, then in *MIDI settings* set the EP-133 input's *Controller type* to
  "TKSounds EP-133"). Start / continue from the device starts recording and playback in FL, stop stops it.
  The device must then **send** clock (SHIFT + ERASE → **102**), and **clock** must be off in the plugin.
- Two ways to work:
  - **FL leads** (device 101 = receive clock, plugin *clock* on): Play in FL starts the device.
  - **the device leads** (102 = send, plugin *clock* off, FL script): Play on the device starts FL.
  With clock 100 (off, the default) the device does not start from FL, and FL does not start from the device.

### Hardware diagnostics

`build\PadMirrorProbe_artefacts\Release\PadMirrorProbe.exe` (built by CMake, target `PadMirrorProbe`; its console output is in Polish):
`listen 60`: what comes from the device; `notes`: sends notes on channels 1–16 and measures the sound from the device's
USB audio input; `clock`: start + 4 s of clock; `pad <note>`: one hit + measurement.
SysEx (sample transfer): `ep-info` (read only: active project, used slots), `ep-meta <fid>`,
`ep-upload <wav|tone> <slot>` (free slots only), `ep-assign <pad 0–47> <slot>`, `ep-play <slot>`,
`ep-names [name]` (read only: names of all samples, time, duplicate names),
`ep-pad <file.wav> <pad>` (the full plugin path with a test tone), `ep-delete-test <slot> [name]` (deletes only a test tone
or a slot with the given name), `ep-pads` (slots of the 48 pads in the active project), `ep-get <slot> <file.wav>` (download
a sample), `ep-unnamed` (slots without a name), `ep-events <s>` (listen for events).

## Clock, transport and latency (any DAW)

### Clock and transport

The **clock** switch (bottom bar) sends 24 PPQN MIDI clock plus start/stop following the DAW tempo and transport,
in *port* mode. The clock runs on its own high-priority thread (it never blocks audio).
While the device sends its own clock (it leads, e.g. setting 102) the plugin switches its **clock** off (the switch shows "clock (ep)"): with it on the device reset when it saved a recorded pattern.
Start is sent right before the first clock tick. When the DAW stops playing (or stops processing
audio), the plugin sends stop.

**Device tempo.** With *sync with <model>* on, the plugin reads the tempo of the active project from the device (SysEx)
when you click **sync tempo**, which also sends the DAW tempo to the device first (it reads the whole project file, which keeps the device busy, so it is not polled) and shows it on the display (`bpm 120.0 ep  92.0`: DAW, then device). The plugin cannot change the DAW tempo.
The other way is **experimental**: when you change the tempo in the DAW (and it stays put for ~1 s), the plugin writes it to
the active device project. The device keeps the tempo in the project file, so the plugin reads the whole project and writes it
back with the new tempo (like *load project* in Sample Tool; tested on OS 2.6.1). Back up your projects first.

### Latency compensation

The device's audio comes back to the DAW later than the mirror plays (MIDI → device → USB audio → DAW).
Set **mirror delay** (0–500 ms) so the mirror lines up with the recorded device: record a short rhythm
from both sources and move the slider until the transients line up (the delay is sample accurate).

**monitor device** mutes the mirror (control only), handy for comparing with the original.
**m / s** under the groups are group mute / solo in the mirror.

### X / Y knobs and the group fader

The two knobs (*pads* tab, **x / y**) are **gain** and **pitch** (semitones) of the selected pad in the mirror, the same values
as the sliders in the pad settings on the right (double-click = 0). They are pad settings (saved in the session), not automation
parameters. The device knobs send no MIDI, so they cannot be read; if a pad should sound as on the device, set it the same way.

The **fader** under them is the group fader of the current group (like FADER + pad on the device). In **auto** mode it follows
the parameter that moves in the pattern (fader moves from a clip played back through PadMirror, CC 102-113): the name above
the grid shows which one. Click a parameter in the grid (lvl, ptc, lpf, hpf, atk, rel, pan, tune, vel) to pick it by hand
(**fixed**; click *auto* to go back) and drag the fader while playing pads; the mirror sound changes at once. Double-click
= off (the pad's own setting). tim, fx and mod have no counterpart in the mirror (dashed). *reset group X faders* turns all of
the group's faders off. The device fader sends no MIDI, so the device itself does not follow.

The *device* tab has a box with the last messages from the device (e.g. `in: note 036 v100 ch01`), and the sidebar shows the
last one too. If the device input is taken by the DAW, a message tells you to disable the device input in the DAW's MIDI settings.

## Device settings

From the official guide (SYSTEM section): **SHIFT + ERASE** opens the system settings, and parameters are
chosen with number codes. MIDI clock: **100** = off (default), **101** = receive only,
**102** = send only. For PadMirror set **101** (receive), or **102** when Play on the device should start FL
(see "Controlling from the device"). Set the MIDI channel as in the MIDI section of the guide (the same as the **ch** field
in the plugin). Check the guide for your firmware version: <https://teenage.engineering/guides/ep-133/system>.

## Recording the device over USB audio

Since firmware 2.5 the device works as a class-compliant USB audio interface (stereo). In FL Studio:

1. *Options › Audio settings*: if you use an audio interface (e.g. Focusrite) with ASIO, FL can use only one
   driver at a time. To record the device over USB pick **FL Studio ASIO** (it can combine the device input with
   another card's output), or record the device's analog output through your interface.
2. On a free mixer channel pick the device input (*Input* at the top right of the mixer) and arm recording.
3. Set **mirror delay** so the mirror lines up with the recording (see above).

## Samples in the mirror

- Drag a WAV / AIFF / FLAC file onto a pad (the pad gets an outline)
  or use *load* in the *pad* section (file chooser). Right-click: menu (load, clear, send to <model>).
- Pad settings: gain, pan, pitch (semitones), one-shot / gate, output, **character** (off / 46.9k / 32k / 26.3k:
  resampling to the device's native rates of 46 875 / 32 000 / 26 250 Hz, 16 bit, simple interpolation).
- Hitting a pad again chokes its previous sound (as on the device).
- The session state stores file paths and all settings. A missing file does not break the session:
  the pad shows `missing: …` and the path stays saved.

## Kits

- **A folder onto a pad** (or several files at once) fills the pad's whole group: files named kick / bd → `.`,
  snare / sd → `0`, clap → `enter`, closed hat / hh / ch → `1`, open hat / oh → `2`; the rest go to the other pads
  in the order 7 8 9 / 4 5 6 / 1 2 3 / . 0 enter (like chop), sorted by name. More than 12 files continue in the next
  groups (each subfolder starts a new group - a folder of kits fills a, b, c ...), up to group d. If there are more
  samples than pads from that group to d (4 x 12 in total), a window with checkboxes lets you pick the ones to load;
  fewer than the pads they reach = a note saying how many pads were not filled.
  Pads the files do not reach keep their samples. With sync on, the samples go to the device like any loaded file.
- **kits** tab: saved kits on the left (with search); click a pad of a kit to listen to it (main output, click it again to stop),
  double-click a kit or *load kit -> group X* to load it into the group shown in the window (the whole group is replaced:
  pads without a sample in the kit are cleared). *save group X as kit* copies the group's samples and pad settings
  (gain, pan, pitch, play mode, output, character, trim, attack / release / choke) into a kit; the same name replaces the kit.
  *folder -> group X* does the same as dropping a folder; you can also drop a folder on the drop zone under the pads.
- **Whole set**: tick *all 4 groups* before *save* to store every pad of groups a-d as one kit (marked `all` in the list,
  files named `a01 …` … `d12 …`; the a / b / c / d buttons switch the preview). Loading such a kit replaces all 4 groups.
- Kits are folders in `%APPDATA%\TKSounds\PadMirror\Kits` (kit.xml + copies of the samples) – copy them to another
  computer or share them as they are. Device slots are not stored: a loaded kit goes to new slots (700–899).

## Sync with the device: sync with <model> (experimental)

One switch, **sync with ep** (*settings* tab, on by default), works in both directions. Device -> plugin: every ~2 s (paused from play to stop, on the device or in the DAW) the plugin reads, over SysEx, the assignments of the
48 pads in the device's **active project** (about 0.3 s for all of them). When you assign a different sound to a pad on the
device or change its settings, the mirror updates by itself:

- the sample is downloaded from its slot (about 0.25 s per second of audio) into the cache
  `%APPDATA%\TKSounds\PadMirror\DeviceSamples` (the whole sample; the file name holds the slot and checksum, so the same
  sound is never downloaded twice); the pad's start / end trim sets the trim markers in the mirror,
- gain (`sound.amplitude`, curve measured on 2.5.1), pitch, pan and one-shot / gate (`playmode` "key" = gate) go to the
  pad settings in the mirror; character = off (the sample is already in the device format),
- a pad cleared on the device clears the mirror, but only if the mirror was playing a sound from the device; a file loaded
  locally onto a pad that is empty on the device stays,
- on the first read (when a session opens) pads that already come from the same slot keep the settings from the window,
- switching project on the device = the whole mirror follows the new project.

Plugin -> device: a file loaded onto a pad (drag and drop, *load*, chop) is uploaded to the same pad (see below), a trim
changed on the waveform is sent as the pad's start / end, and a pad cleared with *clear* becomes empty on the device
(only the pad assignment is removed; the sound stays in the device library). Gain, pitch and pan changed in the window go to the same device pad
once the value has been stable for ~0.4 s (only for pads with a device slot and a loaded sample; not while the device or the DAW plays),
and changes made on the device (e.g. the X / Y knobs) come back to the plugin with the next read. The bottom bar shows the sync state
(the project and the number of pads with sound, or an error, e.g. no device, retried every 5 s). Turn sync off while you use the browser sample tool
(the device handles one such session at a time). Envelope (attack / release) and mute groups are read into the mirror (approximate); not synced: time stretch,
loops, effects.

## Patterns and device tabs (sync on)

The **patterns** and **device** tabs work over the same SysEx link as sync:

- **Projects P1-P9** (*device*) - makes the project active on the device (*active* = the current one).
- **Sample memory** (*device*) - how much of the device memory is used, with the capacity the device reports itself
  (EP-133: 64 MB or 128 MB version), the number of samples in all slots 1-999 and how many of the plugin's slots 700-899 are taken.
  Read when sync starts, when you open the tab and every minute.
- **Patterns -> MIDI** (*patterns*) - every pattern of the active project (and the song built from the scenes) as a row
  (bars, notes, fader steps, pads); drag a row (or the song bar) into the DAW to get a `.mid` file
  (96 PPQN, project tempo, notes 36-83 = pads, like the MIDI map); double-click = show the file. *read from device* reads them again.
  Files are kept in `%APPDATA%\TKSounds\PadMirror\Patterns`.
  **Fader moves** recorded in a pattern (they belong to the whole group) come as CC: **CC 102-113** = LVL, PTC, TIM, LPF,
  HPF, FX, ATK, REL, PAN, TUNE, VEL, MOD, on **MIDI channel 1-4 = group A-D**, value 0-32767 -> 0-127.
  The plugin's mirror sound follows them when the clip plays back through PadMirror: LVL, PTC, TUNE, PAN, LPF, HPF (12 dB filters),
  ATK / REL (new notes) and VEL (fixed velocity); TIM, FX and MOD have no counterpart in the mirror. CC 121 resets the group's faders.
- **MIDI file -> new pattern (experimental)** (*patterns*) - drop a `.mid` on the drop zone (or click it to pick a file): notes 36-83 become a new pattern
  (first free number) in every group that has notes; CC 102-113 on channels 1-4 become fader moves of that group
  (one step per 6 ticks, as the device records them; thinned if the pattern would exceed 255 events). The whole project file is rewritten on the device,
  so back the project up first.
- **Backup** (*device*) - all project files (`.tar`) (*back up all projects*) and optionally every sample (WAV + JSON,
  *back up + samples*) to `Documents\TKSounds PadMirror Backups\<date>`; the card shows the last backup.
- **Tempo** (*device*) - *sync tempo* (see "Device tempo") and who leads the clock (*ep leads* / *daw leads*).

The *device* tab shows the model, OS version, MIDI ports, clock and sync state. A pad hit on the device is selected in the
window while the DAW is stopped, and the mirror plays the pad's attack / release / choke group from the device
(times are approximate; the device's time-stretch is not reproduced).

## Sending samples to the device (experimental)

Right-click a pad: *send to <model>* / *send all loaded pads to <model>* uploads the pad's file to the device and assigns it to **the same pad in the device's active project**, so the mirror
and the device play the same sample.

With **sync with <model>** on, every file loaded onto a pad in the window (drag and drop, *load*, chop) goes to the device
by itself. Not sent: pads restored when a session opens, samples downloaded from the device (sync), and files that failed
to load. Several files at once go into a queue.

**Trim and chop.** The waveform in the pad settings has start / end markers (drag; double-click = whole sample); the mirror
plays only that part and the device pad gets the same start / end. **chop** cuts the marked part into up to 12 slices (at the hits or
into equal parts). The first slice stays on this pad, the others go to **free (empty) pads**: first in the same group, then
in the next groups (7 8 9 / 4 5 6 / 1 2 3 / . 0 enter). Pads with a sample are never overwritten; if there are not enough
free pads, the sample is cut into fewer slices so nothing is lost. The slices are saved as WAV files in
`%APPDATA%\TKSounds\PadMirror\Chops`.

- **No duplicates**: before uploading, the plugin reads the names of all samples on the device (all slots 1-999; about 4 s for
  400 samples the first time, then kept in memory). If a sample with the same name (case ignored) is already there, the pad
  gets that slot and nothing is uploaded again.
- New samples go only to slots **700–899** (the pad's previous slot if it is free, otherwise the first free one),
  so the rest of the device library is never touched.
- The file is converted to mono 46 875 Hz 16 bit (the device stores samples in this format anyway), max. 120 s.
- Sample name on the device: max. 16 characters (OS 2.6 rejects longer ones with "invalid length"); `_` / `-` become spaces,
  and short all-caps pack prefixes (e.g. "TRKTRN_MMV_" from Splice) are dropped. If the name is still rejected,
  the sample is named "slot N" and is assigned to the pad anyway.
  Sending takes about 3 s per 1 s of audio; progress and result are shown at the bottom of the pad settings.
- The plugin never overwrites samples that are already on the device and never deletes anything.
- After a successful upload the pad remembers the slot number and the mirror switches to *character 46.9k*
  (the same rate as on the device). The pad's sound settings on the device (pitch, level…) stay at their defaults.
- Works in *port* and *host* modes (the plugin briefly opens its own MIDI ports to the device). Close the official
  browser sample tool meanwhile; the device handles only one such session at a time.
- If the device reports a firmware error, the plugin stops the queue and asks you to power-cycle the device.

The protocol (the "file system" SysEx used by the official tool) is not documented by the manufacturer. The implementation
follows community documentation: [kmorrill/ep-series-sysex](https://github.com/kmorrill/ep-series-sysex) (MIT) and
[ZacharySBrown/ep133-ppak](https://github.com/ZacharySBrown/ep133-ppak) (MIT), both tested on OS 2.5.1.
On OS 2.6 it was tested here on hardware (2026-12-09): reading the sample list and the active project, uploading to a free
slot, assigning to a pad (`sym` metadata), playback (USB audio measurement), downloading and pad sync. Code:
`Source/Core/EpSysex.*` (frames, packed7, tests in `Tests/EpSysexTests.cpp`), `Source/Device/EpFileClient.*` (session),
`EpAudio.*` (conversion), `DeviceLink.*` (background queue and sync).

## Troubleshooting / FAQ

If something below does not help, please open an issue with your device model, OS version (shown in the *device* tab),
DAW and what you did.

**The device froze or restarted while sync was on.** Switch the device off and on, then turn *sync* on again.
Sync pauses from play to stop (on the device or in the DAW) and reads the whole project only when you click
**sync tempo** or open the **patterns** tab. If it keeps happening, turn *sync* off and tell us what you were doing.

**The device restarts when it saves a pattern I recorded.** This happened when the device led the clock (it sends clock
and starts the DAW, setting 102) and the plugin's **clock** was on. The plugin now turns its clock off by itself when it
receives the device's clock (the switch shows `clock (ep)`). Use the plugin clock only when the DAW leads the device (setting 101).

**Sync shows `no device (or busy) - retrying`.** The device is not connected, is busy (playing, recording, saving) or
another program uses its SysEx connection (e.g. the browser sample tool). Sync retries every few seconds; close the other tool.

**Sync shows `paused while the device plays`.** Normal: nothing is read or written while the device or the DAW plays.
Changes made in the meantime (knobs, samples, tempo, patterns) are sent about 3 s after stop.

**The `ep` tempo on the display is old.** The device tempo is read only when you click **sync tempo**
(it also sends the DAW tempo to the device first).

**Pads still play on the device with clock off.** Normal: **clock** only sends MIDI clock and start/stop.
Notes from the pads, the keyboard and the piano roll always go to the device.

**Patterns are missing or empty in the patterns tab.** Click **read from device** after recording a new pattern.
Projects without patterns show an empty list.

**Sample memory says `turn on sync`.** The memory and the sample list are read over the same SysEx link as sync, so they
need *sync with ep* on (and the device connected).

**A sample I dropped on a pad was not uploaded.** If a sample with the same name is already on the device, the pad gets
that slot instead (no duplicates); the pad status says `(already on device)`. Rename the file if it is a different sound.

**A MIDI file dropped as a new pattern does not appear on the device (experimental).** Only notes 36-83 are used
(36 = pad `.` of group A, see the MIDI map), up to 255 notes per group, first free pattern number in each group.
The whole project file is rewritten, so back up first (**back up all projects**) and test on a spare project.

**The mirror sounds different from the device.** Attack, release and choke groups are approximate; time stretch,
loops and effects of the device are not reproduced.

## Project structure

```
Source/
  Core/          pure logic (tested): PadMap, OutputRouting, ClockMath (clock schedule),
                 ShortMidiQueue (lock-free queue), TransportSnapshot (seqlock), EpSysex (SysEx protocol)
  Midi/          MidiBridge (port, detection, messages), ClockSender (clock thread), PreciseTime
  Sampler/       SampleData (decoding, "character" versions), SampleLibrary (background loading, swapping
                 between threads, state), MirrorSampler (voice engine, routing, delay)
  Device/        sample transfer over SysEx: EpFileClient, EpAudio, DeviceLink (protocol: Core/EpSysex)
  UI/            MirrorLookAndFeel (colours, fonts, controls), PixelDisplay, PadGrid, PadInspector, TrimView,
                 KitBrowser (kits tab), DeviceTools (patterns / device tabs), DevicePanel, HelpOverlay (the ? help)
Resources/Fonts/ IBM Plex Mono (SIL OFL 1.1), built into the plugin
docs/ui/         screenshots of the tabs
  PluginProcessor / PluginEditor / Parameters
Tests/           unit tests (juce::UnitTest)
Tools/capture_window.ps1   screenshot of the Standalone window to PNG
Tools/midi_monitor.ps1     log MIDI from the device to a file (winmm)
Tools/Probe/               PadMirrorProbe - hardware test tool (MIDI + USB audio measurement)
Tools/FL/                  FL Studio controller script (play / record from the device)
```

The audio thread never allocates or blocks: MIDI to the port goes through a lock-free queue to the clock thread,
the transport through a seqlock, and samples are swapped atomically and freed on the message thread after a grace period.
Source code comments are in Polish.

## License

TKSounds PadMirror is free software under the **GNU Affero General Public License v3.0** (see `LICENSE`).
You may download, use, modify and redistribute it; modified versions must be distributed under the same license, with
source code. AGPLv3 follows from JUCE: the JUCE modules are available as open source under AGPLv3 (or under the
commercial JUCE licence).

- The device file-system protocol is based on MIT-licensed community projects:
  [kmorrill/ep-series-sysex](https://github.com/kmorrill/ep-series-sysex) and
  [ZacharySBrown/ep133-ppak](https://github.com/ZacharySBrown/ep133-ppak) (pad level curve from kmorrill's measurements).
- The window font is [IBM Plex Mono](https://github.com/IBM/plex) (Copyright IBM Corp.), embedded under the SIL Open Font License 1.1
  (`Resources/Fonts/OFL.txt`).
- This project is not affiliated with teenage engineering. EP-133, K.O. II, EP-40, riddim, EP-1320 and medieval are trademarks of their owners; the names are
  used only to describe compatibility. The SysEx features are experimental and you use them at your own risk.
