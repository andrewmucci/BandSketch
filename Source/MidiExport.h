#pragma once
// MidiExport.h - saves instrument parts as a standard MIDI file (.mid), which
// opens in GarageBand, Logic, Ableton, FL Studio, MuseScore and so on.
//
// Notes are written as they PLAY: quantize applied, trimmed parts left out,
// the chosen take. The drum machine goes on channel 10 (the General MIDI drum
// channel), so other apps play it as drums.

#include <juce_audio_basics/juce_audio_basics.h>
#include "MidiTrack.h"

namespace MidiExport
{
    struct Part
    {
        juce::String name;
        std::vector<MidiRegion> regions;
        bool isDrums = false;
    };

    // Beats are quarter notes. Everything is moved earlier by startBeat (so a
    // single region exported on its own starts at the beginning of the file).
    // Returns an empty string, or what went wrong.
    juce::String write (const juce::File& file, const std::vector<Part>& parts,
                        double bpm, int timeSigNumerator, int timeSigDenominator,
                        double startBeat = 0.0);
}
