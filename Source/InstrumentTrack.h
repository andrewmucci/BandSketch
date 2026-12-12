#pragma once
// InstrumentTrack.h - a MIDI track with its own instrument: Piano, drums, 808...
//
// Each one bundles everything it needs to make sound:
//   midi        - its regions (the notes on the timeline), plus mute and solo
//   sfz         - the SFZ instrument chosen in its header menu (if any)
//   simpleKeys  - the built-in synth, which plays when no SFZ instrument is loaded
//   effects     - its Smart Controls

#include "MidiTrack.h"
#include "SfzInstrument.h"
#include "SimpleKeysSynth.h"
#include "TrackEffects.h"

struct InstrumentTrack
{
    // The instruments play at full level; the track's volume is applied after them.
    InstrumentTrack() { simpleKeys.setVolume (1.0f); sfz.volume = 1.0f; }

    MidiTrack midi;
    SfzInstrument sfz;
    SimpleKeysSynth simpleKeys;
    TrackEffects effects;

    std::atomic<float> volume { 0.8f };
    std::atomic<float> outputLevel { 0.0f }; // the loudest sample in the latest block (for the meter)
    bool wasUsingSfz = false;                 // (audio thread only)

    juce::String name; // e.g. "Piano" (UI thread only)
    int id = 0;        // tells tracks apart, even after one is deleted (UI thread only)
};

// All the instrument tracks in the song: a fixed-size array with a counter,
// for the same reason as AudioTrackList (the audio thread can loop over it safely).
struct InstrumentTrackList
{
    static constexpr int maxTracks = 8;

    int size() const                                   { return count.load(); }
    InstrumentTrack& operator[] (int index)             { return tracks[(size_t) index]; }
    const InstrumentTrack& operator[] (int index) const { return tracks[(size_t) index]; }

    std::array<InstrumentTrack, maxTracks> tracks;
    std::atomic<int> count { 0 };
};

constexpr int maxInstrumentTracks = InstrumentTrackList::maxTracks;
