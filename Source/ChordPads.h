#pragma once
// ChordPads.h - the six chords that fit a song's key, and which notes to play for each.
// (The Keyboard panel's "Chords" side: one letter key plays a whole chord.)
//
// In C major: C, Dm, Em, F, G, Am. In A minor: Am, C, Dm, Em, F, G. Every key has a
// seventh chord too (Bdim here), but it mostly sounds like a mistake, so it's left out.
//
// No screen or audio in here; Tools/ChordPadsCheck.cpp checks it.

#include <algorithm>
#include <array>
#include <vector>
#include "KeyFinder.h"

namespace ChordPads
{
    constexpr int numPads = 6;
    constexpr int lowestBase = 36, highestBase = 84; // the octaves that sound like chords (not mud, not mice)

    struct Chord
    {
        std::array<int, 3> notes {};           // root, third, fifth: 0 = C ... 11 = B
        bool minor = false;
        juce::String name;                     // "Dm"
        std::array<juce::String, 3> noteNames; // "D", "F", "A"
    };

    // The name of a note of the key's scale (step 0 = the key's own note), as in KeyFinder.h.
    // Spelling: a scale uses each letter once, so F major has Bb, not A#.
    inline int getScaleNote (int key, int step)
    {
        static constexpr int majorScale[] = { 0, 2, 4, 5, 7, 9, 11 }, minorScale[] = { 0, 2, 3, 5, 7, 8, 10 };
        return (SongKey::root (key) + (SongKey::isMinor (key) ? minorScale : majorScale)[step % 7]) % 12;
    }
    inline juce::String getScaleNoteName (int key, int step)
    {
        static constexpr int letterNotes[] = { 0, 2, 4, 5, 7, 9, 11 }; // C D E F G A B
        const int note = getScaleNote (key, step);
        for (int i = 0; i < 7; ++i)
            if (letterNotes[i] == note) // (a white key: say B, not Cb)
                return juce::String::charToString ("CDEFGAB"[i]);
        const auto homeLetter = juce::String ("CDEFGAB").indexOfChar (SongKey::rootName (key)[0]);
        const int letter = (homeLetter + step) % 7;
        const int shift = (note - letterNotes[letter] + 18) % 12 - 6; // -1 = flat, 1 = sharp
        return juce::String::charToString ("CDEFGAB"[letter]) + (shift < 0 ? "b" : "#");
    }

    // What to call all 12 notes (0 = C ... 11 = B) in a song in this key: Bb in F major, A# in
    // B major. The notes outside the scale follow the rest; no key set: sharps.
    inline std::array<juce::String, 12> getNoteNames (int key)
    {
        std::array<juce::String, 12> names { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        if (! SongKey::isSet (key))
            return names;
        bool flats = false;
        for (int step = 0; step < 7; ++step)
            flats = flats || getScaleNoteName (key, step).endsWithChar ('b');
        if (flats)
            names = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
        for (int step = 0; step < 7; ++step)
            names[(size_t) getScaleNote (key, step)] = getScaleNoteName (key, step);
        return names;
    }

    // The six chords of a key (as in KeyFinder.h). No key set: C major's.
    inline std::array<Chord, numPads> getChords (int key)
    {
        if (! SongKey::isSet (key))
            key = 0;
        const bool minorKey = SongKey::isMinor (key);
        static constexpr int majorSteps[] = { 0, 1, 2, 3, 4, 5 }, minorSteps[] = { 0, 2, 3, 4, 5, 6 };

        std::array<Chord, numPads> chords;
        for (size_t pad = 0; pad < chords.size(); ++pad)
        {
            auto& chord = chords[pad];
            const int step = (minorKey ? minorSteps : majorSteps)[pad];
            for (int i = 0; i < 3; ++i) // every other note of the scale
            {
                chord.notes[(size_t) i] = getScaleNote (key, step + 2 * i);
                chord.noteNames[(size_t) i] = getScaleNoteName (key, step + 2 * i);
            }
            chord.minor = (chord.notes[1] - chord.notes[0] + 12) % 12 == 3;
            chord.name = chord.noteNames[0] + (chord.minor ? "m" : "");
        }
        return chords;
    }

    // The notes to play. base: the panel's octave (60 = middle C).
    // The chord is turned over (C E G, E G C or G C E) to sit as near as it can to the middle
    // of that octave, so going from chord to chord moves the hand a little instead of jumping,
    // and a pad always sounds the same. Below it goes the root, like a pianist's left hand.
    inline std::vector<int> getNotes (const Chord& chord, int base)
    {
        base = juce::jlimit (lowestBase, highestBase, base);
        std::array<int, 3> best {};
        int bestDistance = 1000;
        for (int low = base - 12; low < base + 12; ++low)
            for (int turn = 0; turn < 3; ++turn)
            {
                if (low % 12 != chord.notes[(size_t) turn])
                    continue;
                std::array<int, 3> notes { low, 0, 0 };
                for (int i = 1; i < 3; ++i)
                    notes[(size_t) i] = notes[(size_t) i - 1]
                                          + (chord.notes[(size_t) ((turn + i) % 3)] - notes[(size_t) i - 1] % 12 + 12) % 12;
                const int distance = std::abs (notes[0] + notes[1] + notes[2] - 3 * (base + 4)); // (C E G in C)
                if (distance < bestDistance) { bestDistance = distance; best = notes; }
            }

        int root = base - 17; // G to F#, below the chord
        while (root % 12 != chord.notes[0])
            ++root;
        return { root, best[0], best[1], best[2] };
    }

    // On a bass: just the root (three notes that low are mud).
    inline std::vector<int> getBassNote (const Chord& chord, int base)
    {
        while (base % 12 != chord.notes[0])
            ++base;
        return { base };
    }

    // Which key is holding which notes. C and Am share two notes: if you press Am before
    // letting go of C, letting go mustn't cut those two off.
    class HeldNotes
    {
    public:
        // send (note, on)
        template <typename Send> void press (int key, const std::vector<int>& notes, Send&& send)
        {
            release (key, send);
            for (const int note : notes)
            {
                if (isHeld (note))
                    send (note, false); // (play it again, like pressing a piano key again)
                send (note, true);
            }
            if (! notes.empty())
                held.push_back ({ key, notes });
        }

        template <typename Send> void release (int key, Send&& send)
        {
            const auto it = std::find_if (held.begin(), held.end(), [key] (const Held& h) { return h.key == key; });
            if (it == held.end())
                return;
            const auto notes = it->notes;
            held.erase (it);
            for (const int note : notes)
                if (! isHeld (note))
                    send (note, false);
        }

        bool isDown (int key) const { return std::any_of (held.begin(), held.end(), [key] (const Held& h) { return h.key == key; }); }

    private:
        struct Held { int key; std::vector<int> notes; };
        bool isHeld (int note) const
        {
            return std::any_of (held.begin(), held.end(), [note] (const Held& h) { return std::find (h.notes.begin(), h.notes.end(), note) != h.notes.end(); });
        }
        std::vector<Held> held;
    };
}
