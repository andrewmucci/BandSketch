#pragma once
// KeyFinder.h - the song's key: its name, and a guess from what's been recorded.
//
// A key is stored as one number: -1 = not set, 0-11 = C major ... B major,
// 12-23 = C minor ... B minor.
//
// How the guess works ("Krumhansl-Schmuckler", from music psychology research):
// count how long each of the 12 notes is sung or played in the song (any octave).
// Every key has a typical "shape": its home note is used most, then the 5th and
// 3rd, then the rest of its scale, and notes outside the scale rarely. The guess
// is the key whose shape matches the counts best. Songs that use two keys'
// notes about equally (e.g. C major and A minor share all 7) can be close
// calls, so the runner-up is given too and you get to pick.

#include <juce_core/juce_core.h>
#include <array>

namespace SongKey
{
    constexpr int notSet = -1;

    inline bool isSet (int key)   { return key >= 0 && key < 24; }
    inline int root (int key)     { return key % 12; } // 0 = C ... 11 = B
    inline bool isMinor (int key) { return key >= 12; }

    // The usual spelling: Bb major (not A#), but G# minor (not Ab).
    inline juce::String rootName (int key)
    {
        static const char* majors[] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        static const char* minors[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B" };
        return isSet (key) ? juce::String ((isMinor (key) ? minors : majors)[root (key)]) : juce::String();
    }

    // "C# minor", "Bb major" ("" when not set).
    inline juce::String name (int key)
    {
        return isSet (key) ? rootName (key) + (isMinor (key) ? " minor" : " major") : juce::String();
    }

    // For the top bar: "C#m", "Bb".
    inline juce::String shortName (int key)
    {
        return isSet (key) ? rootName (key) + (isMinor (key) ? "m" : "") : juce::String();
    }

    // Reads back name() (as saved in song files). notSet if it isn't a key.
    inline int fromName (const juce::String& text)
    {
        for (int key = 0; key < 24; ++key)
            if (text.trim().equalsIgnoreCase (name (key)))
                return key;
        return notSet;
    }
}

class KeyFinder
{
public:
    // Add sound: `note` as a note number (69 = A4; the octave doesn't matter),
    // lasting `seconds`.
    void addNote (int note, double seconds);

    // Add a recording: follows its pitch (as pitch correction does) and adds every
    // sung or played note. Slow-ish (about half a second per 2 minutes): not on
    // the audio thread.
    void addRecording (const float* samples, int numSamples, double sampleRate);

    struct Guess
    {
        int key = SongKey::notSet;      // the best match (notSet: not enough to go on)
        int runnerUp = SongKey::notSet; // the next best
        double match = 0.0, runnerUpMatch = 0.0; // how well each fits (-1 to 1; above ~0.6 is a good fit)
        bool closeCall = false;         // the runner-up fits almost as well: worth offering both
    };
    Guess guess() const;

    double getTotalSeconds() const;

private:
    std::array<double, 12> seconds {};
};
