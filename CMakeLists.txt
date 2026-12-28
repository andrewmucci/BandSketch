# ---------------------------------------------------------------------------
# BandSketch - a musician-first, GarageBand-inspired DAW for Windows.
# This file tells CMake how to build the app. We'll grow it a little at a time.
# ---------------------------------------------------------------------------
cmake_minimum_required(VERSION 3.22)

# Build Microsoft's C++ runtime INTO the .exe (instead of needing its DLLs),
# so BandSketch starts on any Windows PC without installing anything extra.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# For hunting memory bugs: configure a SEPARATE build folder with
#   cmake -S . -B build-asan -DBANDSKETCH_ASAN=ON
# and the compiler's AddressSanitizer reports any bad memory access, with the line.
option(BANDSKETCH_ASAN "Build with AddressSanitizer (finds memory bugs; slower)" OFF)
if (BANDSKETCH_ASAN)
    # Everything (JUCE, sfizz, BandSketch) must be built the same way.
    add_compile_options(/fsanitize=address /Zi)
    add_link_options(/INCREMENTAL:NO /DEBUG)
endif()

project(BandSketch VERSION 1.18.0 LANGUAGES C CXX)

# Where JUCE lives on this PC. (Can be overridden with -DJUCE_DIR=... later.)
set(JUCE_DIR "C:/dev/JUCE" CACHE PATH "Path to the JUCE framework")
add_subdirectory(${JUCE_DIR} JUCE)
include(CMake/PlainMicSound.cmake) # built-in mics: no video-call noise cancelling

# sfizz: plays SFZ sampled instruments (the Piano track's real sounds).
# We build only its core library, as a static library linked into our app.
set(SFIZZ_DIR "C:/dev/sfizz" CACHE PATH "Path to the sfizz source code")
set(CPM_SOURCE_CACHE "C:/dev/cpm-cache" CACHE PATH "Where sfizz's helper libraries are downloaded")
set(SFIZZ_JACK    OFF CACHE BOOL "" FORCE) # no stand-alone sfizz program
set(SFIZZ_RENDER  OFF CACHE BOOL "" FORCE) # no command-line renderer
set(SFIZZ_SHARED  OFF CACHE BOOL "" FORCE) # no DLL
set(SFIZZ_STATIC  ON  CACHE BOOL "" FORCE) # a static library we link in
set(SFIZZ_INSTALL OFF CACHE BOOL "" FORCE)
set(ENABLE_LTO    OFF CACHE BOOL "" FORCE) # keeps our Debug builds fast
set(ABSL_MSVC_STATIC_RUNTIME ON CACHE BOOL "" FORCE) # sfizz's helper library: match our built-in C++ runtime
add_subdirectory(${SFIZZ_DIR} sfizz EXCLUDE_FROM_ALL)

# Create a desktop GUI application called BandSketch.
juce_add_gui_app(BandSketch
    PRODUCT_NAME "BandSketch"
    COMPANY_NAME "BandSketch"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/BandSketch.png") # the app icon (taskbar, title bar, the .exe)

# Our own source files.
target_sources(BandSketch PRIVATE
    Source/Main.cpp
    Source/MainComponent.cpp
    Source/Metronome.cpp
    Source/SimpleKeysSynth.cpp
    Source/AudioRecorder.cpp
    Source/SongShape.cpp
    Source/SongStrip.cpp
    Source/AudioTrack.cpp
    Source/RulerComponent.cpp
    Source/TrackHeaderComponent.cpp
    Source/TracksComponent.cpp
    Source/SongFile.cpp
    Source/MidiTrack.cpp
    Source/MidiExport.cpp
    Source/MidiImport.cpp
    Source/MixCheck.cpp
    Source/MixCheckPanel.cpp
    Source/MixerComponent.cpp
    Source/BandSketchLookAndFeel.cpp
    Source/TransportControls.cpp
    Source/NewTrackChooser.cpp
    Source/SfzInstrument.cpp
    Source/TrackEffects.cpp
    Source/SmartControlsPanel.cpp
    Source/AudioImport.cpp
    Source/Bass808.cpp
    Source/ElectronicSynths.cpp
    Source/DrumMachine808.cpp
    Source/DrumGroove.cpp
    Source/DrummerPanel.cpp
    Source/PitchDetector.cpp
    Source/PitchCorrector.cpp
    Source/KeyFinder.cpp
    Source/TunerPanel.cpp
    Source/BeatPanel.cpp
    Source/SpeakerCheck.cpp
    Source/KeyboardPanel.cpp
    Source/DrumPictures.cpp
    Source/SectionStrip.cpp
    Source/ChordFinder.cpp
    Source/Harmony.cpp
    Source/LatencyMeasurer.cpp
    Source/RecordingDelayPanel.cpp
    Source/Loudness.cpp
    Source/Mp3Writer.cpp
    Source/PianoRollComponent.cpp
    Source/StepSequencerComponent.cpp)

target_compile_features(BandSketch PRIVATE cxx_std_20)

target_compile_definitions(BandSketch PRIVATE
    JUCE_WEB_BROWSER=0      # we don't need an embedded web browser
    JUCE_USE_CURL=0         # or internet downloads
    JUCE_USE_MP3AUDIOFORMAT=1 # read MP3 files (for Import; the MP3 patents have expired)
    JUCE_ASIO=1             # ASIO drivers (an interface maker's own driver: exact delay, less of it). JUCE bundles Steinberg's ASIO SDK headers, used under GPLv3.
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:BandSketch,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:BandSketch,JUCE_VERSION>")

# The JUCE modules we use. juce_audio_utils pulls in audio devices, MIDI,
# synthesiser and audio-file support, which we'll need over the next parts.
target_link_libraries(BandSketch
    PRIVATE
        juce::juce_gui_extra
        juce::juce_audio_utils
        juce::juce_dsp
        sfizz::static
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# DrummerPreview: a developer tool (not shipped). Writes every Drummer style
# to WAV files with the 808 kit, and checks the groove engine.
# It's only built when asked for:
#   cmake --build build --config Release --target DrummerPreview
# ---------------------------------------------------------------------------
juce_add_console_app(DrummerPreview PRODUCT_NAME "DrummerPreview")
set_target_properties(DrummerPreview PROPERTIES EXCLUDE_FROM_ALL TRUE EXCLUDE_FROM_DEFAULT_BUILD TRUE)
target_sources(DrummerPreview PRIVATE
    Tools/DrummerPreview.cpp
    Source/DrumGroove.cpp
    Source/DrumMachine808.cpp)
target_compile_features(DrummerPreview PRIVATE cxx_std_20)
target_compile_definitions(DrummerPreview PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(DrummerPreview
    PRIVATE
        juce::juce_audio_formats
        sfizz::static # (to render the Acoustic Kit)
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# TakesCheck: a developer tool (not shipped). Checks that recording over a region
# keeps the old audio as takes, lined up to the sample. Build and run it with:
#   cmake --build build --config Release --target TakesCheck
juce_add_console_app(TakesCheck PRODUCT_NAME "TakesCheck")
set_target_properties(TakesCheck PROPERTIES EXCLUDE_FROM_ALL TRUE EXCLUDE_FROM_DEFAULT_BUILD TRUE)
target_sources(TakesCheck PRIVATE Tools/TakesCheck.cpp Source/AudioRecorder.cpp Source/SongShape.cpp Source/MidiTrack.cpp Source/AudioTrack.cpp Source/TrackEffects.cpp Source/PitchCorrector.cpp Source/PitchDetector.cpp)
target_link_libraries(TakesCheck PRIVATE juce::juce_graphics)
target_compile_features(TakesCheck PRIVATE cxx_std_20)
target_compile_definitions(TakesCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(TakesCheck
    PRIVATE
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# SectionsCheck: a developer tool (not shipped). Checks that moving, copying and
# deleting a section of a song keeps every track's sound, notes and volume right:
#   cmake --build build --config Release --target SectionsCheck
juce_add_console_app(SectionsCheck PRODUCT_NAME "SectionsCheck")
set_target_properties(SectionsCheck PROPERTIES EXCLUDE_FROM_ALL TRUE EXCLUDE_FROM_DEFAULT_BUILD TRUE)
target_sources(SectionsCheck PRIVATE Tools/SectionsCheck.cpp Source/MidiTrack.cpp Source/AudioTrack.cpp Source/TrackEffects.cpp Source/PitchCorrector.cpp Source/PitchDetector.cpp)
target_compile_features(SectionsCheck PRIVATE cxx_std_20)
target_compile_definitions(SectionsCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(SectionsCheck
    PRIVATE
        juce::juce_graphics
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# ChordCheck: a developer tool (not shipped). Checks that the chord finder (for
# harmonies) hears the right chords, or prints the chords in a WAV. Build and run it with:
#   cmake --build build --config Release --target ChordCheck
juce_add_console_app(ChordCheck PRODUCT_NAME "ChordCheck")
set_target_properties(ChordCheck PROPERTIES EXCLUDE_FROM_ALL TRUE EXCLUDE_FROM_DEFAULT_BUILD TRUE)
target_sources(ChordCheck PRIVATE Tools/ChordCheck.cpp Source/ChordFinder.cpp)
target_compile_features(ChordCheck PRIVATE cxx_std_20)
target_compile_definitions(ChordCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(ChordCheck
    PRIVATE
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# HarmonyCheck: a developer tool (not shipped). Checks that Add Harmony sings the
# right notes, in tune and in time. Build and run it with:
#   cmake --build build --config Release --target HarmonyCheck
juce_add_console_app(HarmonyCheck PRODUCT_NAME "HarmonyCheck")
set_target_properties(HarmonyCheck PROPERTIES EXCLUDE_FROM_ALL TRUE EXCLUDE_FROM_DEFAULT_BUILD TRUE)
target_sources(HarmonyCheck PRIVATE Tools/HarmonyCheck.cpp Source/Harmony.cpp Source/ChordFinder.cpp Source/PitchCorrector.cpp Source/PitchDetector.cpp)
target_compile_features(HarmonyCheck PRIVATE cxx_std_20)
target_compile_definitions(HarmonyCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(HarmonyCheck
    PRIVATE
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# TunerCheck: a developer tool (not shipped). Feeds the tuner known notes and
# checks what it hears. Build and run it with:
#   cmake --build build --config Release --target TunerCheck
juce_add_console_app(TunerCheck PRODUCT_NAME "TunerCheck")
set_target_properties(TunerCheck PROPERTIES EXCLUDE_FROM_ALL TRUE EXCLUDE_FROM_DEFAULT_BUILD TRUE)
target_sources(TunerCheck PRIVATE Tools/TunerCheck.cpp Source/PitchDetector.cpp)
target_compile_features(TunerCheck PRIVATE cxx_std_20)
target_link_libraries(TunerCheck
    PRIVATE
        juce::juce_core
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# PitchCheck: a developer tool (not shipped). Checks pitch correction on tones of
# known pitch, or corrects a WAV to listen to. Build and run it with:
#   cmake --build build --config Release --target PitchCheck
juce_add_console_app(PitchCheck PRODUCT_NAME "PitchCheck")
set_target_properties(PitchCheck PROPERTIES EXCLUDE_FROM_ALL TRUE EXCLUDE_FROM_DEFAULT_BUILD TRUE)
target_sources(PitchCheck PRIVATE Tools/PitchCheck.cpp Source/PitchCorrector.cpp Source/PitchDetector.cpp Source/KeyFinder.cpp)
target_compile_features(PitchCheck PRIVATE cxx_std_20)
target_compile_definitions(PitchCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(PitchCheck
    PRIVATE
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# LatencyCheck: a developer tool (not shipped). Runs the recording-delay
# measurement through a pretend device with a known delay. Build and run it with:
#   cmake --build build --config Release --target LatencyCheck
juce_add_console_app(LatencyCheck PRODUCT_NAME "LatencyCheck")
set_target_properties(LatencyCheck PROPERTIES EXCLUDE_FROM_ALL TRUE EXCLUDE_FROM_DEFAULT_BUILD TRUE)
target_sources(LatencyCheck PRIVATE Tools/LatencyCheck.cpp Source/LatencyMeasurer.cpp)
target_compile_features(LatencyCheck PRIVATE cxx_std_20)
target_link_libraries(LatencyCheck
    PRIVATE
        juce::juce_audio_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# MidiImportCheck: a developer tool (not shipped). Writes MIDI files and checks
# they come back in with every note in place. Build and run it with:
#   cmake --build build --config Release --target MidiImportCheck
juce_add_console_app(MidiImportCheck PRODUCT_NAME "MidiImportCheck")
set_target_properties(MidiImportCheck PROPERTIES EXCLUDE_FROM_ALL TRUE EXCLUDE_FROM_DEFAULT_BUILD TRUE)
target_sources(MidiImportCheck PRIVATE Tools/MidiImportCheck.cpp Source/MidiImport.cpp Source/MidiExport.cpp)
target_compile_features(MidiImportCheck PRIVATE cxx_std_20)
target_compile_definitions(MidiImportCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(MidiImportCheck
    PRIVATE
        juce::juce_audio_formats
        juce::juce_dsp
        juce::juce_graphics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# MixCheckCheck: a developer tool (not shipped). Checks "Check my mix" finds
# clipping, quiet tracks, a missing key and an unbalanced mix. Build and run it with:
#   cmake --build build --config Release --target MixCheckCheck
# (Give it audio files to just print their measurements.)
juce_add_console_app(MixCheckCheck PRODUCT_NAME "MixCheckCheck")
set_target_properties(MixCheckCheck PROPERTIES EXCLUDE_FROM_ALL TRUE EXCLUDE_FROM_DEFAULT_BUILD TRUE)
target_sources(MixCheckCheck PRIVATE Tools/MixCheckCheck.cpp Source/MixCheck.cpp Source/Loudness.cpp)
target_compile_features(MixCheckCheck PRIVATE cxx_std_20)
target_compile_definitions(MixCheckCheck PRIVATE JUCE_USE_MP3AUDIOFORMAT=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(MixCheckCheck
    PRIVATE
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# SongFileCheck: a developer tool (not shipped). Checks songs with lots of tracks
# save and open again. Build and run it with:
#   cmake --build build --config Release --target SongFileCheck
juce_add_console_app(SongFileCheck PRODUCT_NAME "SongFileCheck")
set_target_properties(SongFileCheck PROPERTIES EXCLUDE_FROM_ALL TRUE EXCLUDE_FROM_DEFAULT_BUILD TRUE)
target_sources(SongFileCheck PRIVATE Tools/SongFileCheck.cpp Source/SongFile.cpp Source/AudioTrack.cpp Source/MidiTrack.cpp
    Source/KeyFinder.cpp Source/TrackEffects.cpp Source/PitchCorrector.cpp Source/PitchDetector.cpp Source/DrumGroove.cpp
    Source/SfzInstrument.cpp Source/SimpleKeysSynth.cpp Source/Bass808.cpp Source/ElectronicSynths.cpp Source/DrumMachine808.cpp)
target_compile_features(SongFileCheck PRIVATE cxx_std_20)
target_compile_definitions(SongFileCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(SongFileCheck
    PRIVATE
        juce::juce_audio_formats
        juce::juce_audio_utils
        juce::juce_dsp
        sfizz::static
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# ChordPadsCheck: a developer tool (not shipped). Checks the Keyboard panel's chord
# pads in every key. Build and run it with:
#   cmake --build build --config Release --target ChordPadsCheck
juce_add_console_app(ChordPadsCheck PRODUCT_NAME "ChordPadsCheck")
set_target_properties(ChordPadsCheck PROPERTIES EXCLUDE_FROM_ALL TRUE EXCLUDE_FROM_DEFAULT_BUILD TRUE)
target_sources(ChordPadsCheck PRIVATE Tools/ChordPadsCheck.cpp)
target_compile_features(ChordPadsCheck PRIVATE cxx_std_20)
target_compile_definitions(ChordPadsCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(ChordPadsCheck
    PRIVATE
        juce::juce_core
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# BeatNumbersCheck: a developer tool (not shipped). Checks when the big beat numbers
# show, and that the click stops after the count-in. Build and run it with:
#   cmake --build build --config Release --target BeatNumbersCheck
juce_add_console_app(BeatNumbersCheck PRODUCT_NAME "BeatNumbersCheck")
set_target_properties(BeatNumbersCheck PROPERTIES EXCLUDE_FROM_ALL TRUE EXCLUDE_FROM_DEFAULT_BUILD TRUE)
target_sources(BeatNumbersCheck PRIVATE Tools/BeatNumbersCheck.cpp Source/Metronome.cpp Source/SpeakerCheck.cpp)
target_compile_features(BeatNumbersCheck PRIVATE cxx_std_20)
target_compile_definitions(BeatNumbersCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(BeatNumbersCheck
    PRIVATE
        juce::juce_audio_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# KitCheck: a developer tool (not shipped). Plays every drum on every kit and checks
# that none is silent. Build and run it with:
#   cmake --build build --config Release --target KitCheck
juce_add_console_app(KitCheck PRODUCT_NAME "KitCheck")
set_target_properties(KitCheck PROPERTIES EXCLUDE_FROM_ALL TRUE EXCLUDE_FROM_DEFAULT_BUILD TRUE)
target_sources(KitCheck PRIVATE Tools/KitCheck.cpp Source/MidiTrack.cpp Source/TrackEffects.cpp Source/DrumGroove.cpp
    Source/SfzInstrument.cpp Source/SimpleKeysSynth.cpp Source/Bass808.cpp Source/ElectronicSynths.cpp Source/DrumMachine808.cpp)
target_compile_features(KitCheck PRIVATE cxx_std_20)
target_compile_definitions(KitCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(KitCheck
    PRIVATE
        juce::juce_audio_formats
        juce::juce_audio_utils
        juce::juce_dsp
        sfizz::static
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# SynthCheck: a developer tool (not shipped). Plays the built-in synths and checks
# that they're in tune, clean and evenly loud. Build and run it with:
#   cmake --build build --config Release --target SynthCheck
juce_add_console_app(SynthCheck PRODUCT_NAME "SynthCheck")
set_target_properties(SynthCheck PROPERTIES EXCLUDE_FROM_ALL TRUE EXCLUDE_FROM_DEFAULT_BUILD TRUE)
target_sources(SynthCheck PRIVATE Tools/SynthCheck.cpp Source/MidiTrack.cpp Source/TrackEffects.cpp Source/DrumGroove.cpp
    Source/SfzInstrument.cpp Source/SimpleKeysSynth.cpp Source/Bass808.cpp Source/ElectronicSynths.cpp Source/DrumMachine808.cpp)
target_compile_features(SynthCheck PRIVATE cxx_std_20)
target_compile_definitions(SynthCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(SynthCheck
    PRIVATE
        juce::juce_audio_formats
        juce::juce_audio_utils
        juce::juce_dsp
        sfizz::static
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# ExportCheck: a developer tool (not shipped). Checks the loudness meter,
# "Make it louder", and MP3 writing. Build and run it with:
#   cmake --build build --config Release --target ExportCheck
juce_add_console_app(ExportCheck PRODUCT_NAME "ExportCheck")
set_target_properties(ExportCheck PROPERTIES EXCLUDE_FROM_ALL TRUE EXCLUDE_FROM_DEFAULT_BUILD TRUE)
target_sources(ExportCheck PRIVATE Tools/ExportCheck.cpp Source/Loudness.cpp Source/Mp3Writer.cpp)
target_compile_features(ExportCheck PRIVATE cxx_std_20)
target_compile_definitions(ExportCheck PRIVATE JUCE_USE_MP3AUDIOFORMAT=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(ExportCheck
    PRIVATE
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# DrumsCheck: a developer tool (not shipped). Writes every Drummer groove and checks
# the hits stay on the grid, fills land at the end of each 4 bars, and endings work:
#   cmake --build build --config Release --target DrumsCheck
add_executable(DrumsCheck Tools/DrumsCheck.cpp Source/DrumGroove.cpp)
set_target_properties(DrumsCheck PROPERTIES EXCLUDE_FROM_ALL TRUE EXCLUDE_FROM_DEFAULT_BUILD TRUE)
target_compile_features(DrumsCheck PRIVATE cxx_std_20)
target_include_directories(DrumsCheck PRIVATE Source)
