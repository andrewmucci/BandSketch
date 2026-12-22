#pragma once
// ChordFinder.h - works out which chord is playing on every beat of a song, by
// listening to its tracks. (Harmonies need this: they sing notes from the chord.)
//
//   1. For every beat: how much of each of the 12 notes (C, C#, D...) is there?
//      Recordings are split into frequencies (an FFT); keyboard notes are simply counted.
//      A bass track's notes are also kept apart, since a bass usually plays the chord's root.
//   2. How well does each of the 24 major and minor chords fit that beat?
//   3. Pick the most likely path through the whole song (the "Viterbi" method): chords
//      usually stay for a while, change at the start of a bar, and belong to the key.
//      So one odd beat (a passing note, a fill) doesn't become a chord change.
//
// No screen or audio device in here; Tools/ChordCheck.cpp checks it on songs with known chords.

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <vector>

class ChordFinder
{
public:
    struct Chord
    {
        double startBeat = 0.0;
        int root = 0; // 0 = C ... 11 = B
        bool minor = false;

        bool contains (int note) const
        {
            const int above = (((note - root) % 12) + 12) % 12;
            return above == 0 || above == 7 || above == (minor ? 3 : 4);
        }
    };

    explicit ChordFinder (int numBeats) : beats ((size_t) juce::jmax (0, numBeats)) {}

    // A recording whose first sample plays at startBeat. (Leave out drums, and the voice you're harmonising.)
    // Returns how much it counts: 1 for a track that plays chords, little for one that sings or plays
    // one note at a time (its notes often aren't in the chord), unless it's a bass.
    double addAudio (const float* samples, int numSamples, double samplesPerBeat, double sampleRate, double startBeat);

    // A note on a keyboard track (not drums).
    void addNote (int note, double startBeat, double lengthInBeats);

    // The chords, in order; empty if there's nothing to go on. key: as in KeyFinder.h (-1 = not set).
    // barStarts: other places where a bar starts, e.g. a chorus that comes in halfway through one.
    std::vector<Chord> find (int key, int beatsPerBar, const std::vector<double>& barStarts = {}) const;

    static const Chord* at (const std::vector<Chord>& chords, double beat); // nullptr before the first one

private:
    using Notes = std::array<double, 12>;
    struct Beat { Notes notes {}, bass {}; };
    std::vector<Beat> beats;
};
