# ---------------------------------------------------------------------------
# BandSketch - a musician-first, GarageBand-inspired DAW for Windows.
# This file tells CMake how to build the app. We'll grow it a little at a time.
# ---------------------------------------------------------------------------
cmake_minimum_required(VERSION 3.22)

project(BandSketch VERSION 0.1.0 LANGUAGES C CXX)

# Where JUCE lives on this PC. (Can be overridden with -DJUCE_DIR=... later.)
set(JUCE_DIR "C:/dev/JUCE" CACHE PATH "Path to the JUCE framework")
add_subdirectory(${JUCE_DIR} JUCE)

# Create a desktop GUI application called BandSketch.
juce_add_gui_app(BandSketch
    PRODUCT_NAME "BandSketch"
    COMPANY_NAME "BandSketch")

# Our own source files.
target_sources(BandSketch PRIVATE
    Source/Main.cpp
    Source/MainComponent.cpp
    Source/Metronome.cpp
    Source/SimpleKeysSynth.cpp
    Source/AudioRecorder.cpp
    Source/AudioTrack.cpp
    Source/RulerComponent.cpp
    Source/TrackHeaderComponent.cpp
    Source/TracksComponent.cpp
    Source/SongFile.cpp
    Source/MidiTrack.cpp)

target_compile_features(BandSketch PRIVATE cxx_std_20)

target_compile_definitions(BandSketch PRIVATE
    JUCE_WEB_BROWSER=0      # we don't need an embedded web browser
    JUCE_USE_CURL=0         # or internet downloads
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:BandSketch,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:BandSketch,JUCE_VERSION>")

# The JUCE modules we use. juce_audio_utils pulls in audio devices, MIDI,
# synthesiser and audio-file support, which we'll need over the next parts.
target_link_libraries(BandSketch
    PRIVATE
        juce::juce_gui_extra
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
