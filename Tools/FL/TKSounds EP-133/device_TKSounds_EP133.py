# name=TKSounds EP-133
# Skrypt kontrolera FL Studio dla urządzenia (PadMirror).
#
# Play na urządzeniu (MIDI Start / Continue) uruchamia FL - z nagrywaniem, gdy RECORD_ON_START = True.
# Stop na urządzeniu (MIDI Stop) zatrzymuje FL. Nuty idą dalej normalnie do wybranego kanału FL.
#
# Wymaga, żeby urządzenie WYSYŁAŁO start / stop: SHIFT + ERASE -> zegar 102 (wysyłanie).
# Wtedy w pluginie wyłącz "clock" (urządzenie jest wtedy zegarem nadrzędnym, nie FL).
#
# Instalacja: folder "TKSounds EP-133" do Dokumenty\Image-Line\FL Studio\Settings\Hardware,
# potem w FL: Options > MIDI settings > wejście "EP-133" > Controller type: "TKSounds EP-133", Enable.

import transport
import ui

RECORD_ON_START = True   # False = Play na urządzeniu tylko odtwarza FL, bez nagrywania

MIDI_START = 0xFA
MIDI_CONTINUE = 0xFB
MIDI_STOP = 0xFC


def OnInit():
    ui.setHintMsg("TKSounds EP-133: play / stop z urzadzenia")


def OnMidiIn(event):
    status = event.status

    if status in (MIDI_START, MIDI_CONTINUE):
        if RECORD_ON_START and not transport.isRecording():
            transport.record()
        if not transport.isPlaying():
            transport.start()
        event.handled = True

    elif status == MIDI_STOP:
        if transport.isPlaying():
            transport.stop()
        event.handled = True
