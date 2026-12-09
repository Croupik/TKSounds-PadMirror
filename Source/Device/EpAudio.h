#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <vector>

namespace pm::ep
{
    /** Plik audio -> surowe PCM urządzenia: mono (średnia kanałów), 46 875 Hz, 16 bit little-endian.
        Pusty wynik + komunikat, gdy pliku nie da się odczytać albo jest dłuższy niż maxSeconds. */
    std::vector<uint8_t> makeDevicePcm (const juce::File& file, juce::String& error, double maxSeconds = 120.0);

    /** PCM z urządzenia (16 bit LE, przeplatane kanały) -> plik WAV. */
    bool writeDeviceWav (const juce::File& file, const std::vector<uint8_t>& pcm, int channels, double sampleRate);

    /** To samo dla bufora w pamięci (testy). */
    std::vector<uint8_t> makeDevicePcm (const juce::AudioBuffer<float>& source, double sampleRate);
}
