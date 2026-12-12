# TKSounds PadMirror - sterowanie samplerem sprzętowym przez MIDI + lustro sampli z multi-out.
#
# Build (Windows, Visual Studio 2026):
#   cmake -S . -B build -G "Visual Studio 18 2026" -A x64
#   cmake --build build --config Release --target PadMirror_VST3 PadMirror_Standalone PadMirrorTests
# albo po prostu: .\build.ps1
#
# macOS:
#   cmake -S . -B build -G Xcode   (albo -G Ninja)
#   cmake --build build --config Release

cmake_minimum_required(VERSION 3.22)

# macOS: must be set before project(), which otherwise creates these cache entries itself (host arch only,
# deployment target = the build machine's macOS) and the values below are then ignored. Ignored on other platforms.
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version (oldest that current Xcode can target)")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")

project(PADMIRROR VERSION 0.5.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8)   # źródła w UTF-8 (polskie komunikaty)
endif()

# --- JUCE --------------------------------------------------------------------------------------
# Domyślnie lokalna kopia JUCE (Windows: C:/JUCE, macOS: ~/JUCE). Jeśli jej nie ma - FetchContent.
if(WIN32)
    set(_padmirror_default_juce "C:/JUCE")
else()
    set(_padmirror_default_juce "$ENV{HOME}/JUCE")
endif()
set(PADMIRROR_JUCE_DIR "${_padmirror_default_juce}" CACHE PATH "Lokalna kopia JUCE (pusta = pobierz z GitHub)")

if(PADMIRROR_JUCE_DIR AND EXISTS "${PADMIRROR_JUCE_DIR}/CMakeLists.txt")
    message(STATUS "PadMirror: JUCE z ${PADMIRROR_JUCE_DIR}")
    add_subdirectory("${PADMIRROR_JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
else()
    message(STATUS "PadMirror: pobieram JUCE (FetchContent)")
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        9.0.4
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# --- Plugin ------------------------------------------------------------------------------------
set(PADMIRROR_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND PADMIRROR_FORMATS AU)
endif()

juce_add_plugin(PadMirror
    PRODUCT_NAME                "TKSounds PadMirror"
    COMPANY_NAME                "TKSounds"
    BUNDLE_ID                   "com.tksounds.padmirror"
    PLUGIN_MANUFACTURER_CODE    Tkso
    PLUGIN_CODE                 Pmr1
    FORMATS                     ${PADMIRROR_FORMATS}
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           TRUE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Instrument Sampler
    AU_MAIN_TYPE                kAudioUnitType_MusicDevice
    MICROPHONE_PERMISSION_ENABLED FALSE)

# Źródła: Source/Core = czysta logika bez GUI i audio-IO (współdzielona z testami).
file(GLOB_RECURSE PADMIRROR_CORE_SOURCES CONFIGURE_DEPENDS Source/Core/*.h Source/Core/*.cpp)
file(GLOB_RECURSE PADMIRROR_SOURCES CONFIGURE_DEPENDS Source/*.h Source/*.cpp)
file(GLOB PADMIRROR_TEST_SOURCES CONFIGURE_DEPENDS Tests/*.h Tests/*.cpp)
file(GLOB PADMIRROR_MIDI_SOURCES CONFIGURE_DEPENDS Source/Midi/*.h Source/Midi/*.cpp Source/Sampler/*.h Source/Sampler/*.cpp)
target_sources(PadMirror PRIVATE ${PADMIRROR_SOURCES})

# Krój okna (makieta): IBM Plex Mono, SIL Open Font License 1.1 (Resources/Fonts/OFL.txt).
juce_add_binary_data(PadMirrorFonts
    NAMESPACE BinaryData
    SOURCES
        Resources/Fonts/IBMPlexMono-Regular.ttf
        Resources/Fonts/IBMPlexMono-Medium.ttf
        Resources/Fonts/IBMPlexMono-SemiBold.ttf)
target_include_directories(PadMirror PRIVATE Source)

target_compile_definitions(PadMirror
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
    PRIVATE
        PADMIRROR_HAS_PLEX=1)

target_link_libraries(PadMirror
    PRIVATE
        PadMirrorFonts
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# --- Testy jednostkowe -------------------------------------------------------------------------
juce_add_console_app(PadMirrorTests PRODUCT_NAME "PadMirrorTests")

target_sources(PadMirrorTests PRIVATE ${PADMIRROR_CORE_SOURCES} ${PADMIRROR_MIDI_SOURCES} ${PADMIRROR_TEST_SOURCES})
target_include_directories(PadMirrorTests PRIVATE Source)
target_compile_definitions(PadMirrorTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_UNIT_TESTS=1)
target_link_libraries(PadMirrorTests
    PRIVATE
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_data_structures
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# --- Sprawdzenie na sprzęcie (Tools/Probe): MIDI do / z urządzenia + pomiar jego USB audio --------------
juce_add_console_app(PadMirrorProbe PRODUCT_NAME "PadMirrorProbe")
target_sources(PadMirrorProbe PRIVATE Tools/Probe/ProbeMain.cpp Source/Midi/MidiBridge.cpp Source/Midi/PreciseTime.cpp
    Source/Core/EpSysex.cpp Source/Core/EpProject.cpp Source/Device/EpFileClient.cpp Source/Device/EpAudio.cpp
    Source/Device/DeviceLink.cpp Source/Device/EpPatternIO.cpp)
target_include_directories(PadMirrorProbe PRIVATE Source)
target_compile_definitions(PadMirrorProbe PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(PadMirrorProbe
    PRIVATE
        juce::juce_audio_devices
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags)

enable_testing()
add_test(NAME PadMirrorTests COMMAND PadMirrorTests)
