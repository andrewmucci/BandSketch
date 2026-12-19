#pragma once
// MidiImport.h - reads a standard MIDI file (.mid) into parts BandSketch can
// play: the other half of MidiExport. Drag a .mid onto the tracks and each part
// becomes a region on an instrument track (drums on a drum kit).
//
// MIDI files come from everywhere: other music apps, websites, and AI tools
// that write songs. Each track of the file (and each channel within it) is one
// part. Channel 10 is the General MIDI drum channel, so those notes are drums.
// The sustain pedal (controller 64) comes in as BandSketch's pedal "note".
//
// It only needs JUCE's audio basics (no UI), so a check tool can test it.

#include <juce_audio_basics/juce_audio_basics.h>
#include "MidiTrack.h"

namespace MidiImport
{
    struct Part
    {
        juce::String name;       // the track's name in the file, or the file's name
        MidiNotes notes;         // sorted by startBeat; beats are quarter notes from the start of the file
        bool isDrums = false;    // played on MIDI channel 10
        double endBeat = 0.0;    // where the last note (or pedal) lets go
    };

    struct Result
    {
        std::vector<Part> parts;           // empty if the file has no notes
        double bpm = 0.0;                  // the file's first tempo (0 = it doesn't say)
        int timeSigNumerator = 0, timeSigDenominator = 0; // its first time signature (0 = it doesn't say)
        juce::String error;                // what went wrong, for the user (empty = fine)
    };

    bool canImport (const juce::File& file); // .mid, .midi, .smf, .kar

    Result read (const juce::File& file);
    Result read (juce::InputStream& stream, const juce::String& fallbackName);
}
