// ChordPadsCheck - do the Keyboard panel's chord pads play the right chords, in every key?
#include "../Source/ChordPads.h"
#include <iostream>
#include <map>
#include <set>

namespace
{
    int failures = 0;
    void check (bool ok, const juce::String& what)
    {
        if (! ok) ++failures;
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
    }

    juce::String names (int key)
    {
        juce::StringArray list;
        for (const auto& c : ChordPads::getChords (key)) list.add (c.name);
        return list.joinIntoString (" ");
    }
}

int main()
{
    using namespace ChordPads;
    const auto key = [] (const char* name) { return SongKey::fromName (name); };

    std::cout << "Names\n";
    check (names (key ("C major")) == "C Dm Em F G Am", "C major: " + names (key ("C major")));
    check (names (SongKey::notSet) == names (key ("C major")), "no key set: C major's");
    check (names (key ("A minor")) == "Am C Dm Em F G", "A minor: " + names (key ("A minor")));
    check (names (key ("F major")) == "F Gm Am Bb C Dm", "F major: " + names (key ("F major")));
    check (names (key ("E major")) == "E F#m G#m A B C#m", "E major: " + names (key ("E major")));
    check (names (key ("Eb major")) == "Eb Fm Gm Ab Bb Cm", "Eb major: " + names (key ("Eb major")));
    check (names (key ("G# minor")) == "G#m B C#m D#m E F#", "G# minor: " + names (key ("G# minor")));
    check (names (key ("Eb minor")) == "Ebm Gb Abm Bbm B Db", "Eb minor: " + names (key ("Eb minor")));
    check (getChords (key ("D major"))[4].noteNames == std::array<juce::String, 3> { "A", "C#", "E" }, "A in D major is A C# E");

    std::cout << "Note names on the piano keys\n";
    {
        const auto all = [] (int k) { juce::StringArray list; for (const auto& n : getNoteNames (k)) list.add (n); return list.joinIntoString (" "); };
        check (all (SongKey::notSet) == "C C# D D# E F F# G G# A A# B", "no key set: sharps");
        check (all (key ("F major")) == "C Db D Eb E F Gb G Ab A Bb B", "F major: " + all (key ("F major")));
        check (all (key ("E major")) == "C C# D D# E F F# G G# A A# B", "E major: " + all (key ("E major")));
        bool right = true, sameAsChords = true;
        for (int k = 0; k < 24; ++k)
        {
            const auto noteNames = getNoteNames (k);
            for (int i = 0; i < 12; ++i)
            {
                const auto& n = noteNames[(size_t) i];
                right &= (juce::String ("C D EF G A B").indexOfChar (n[0]) + (n.endsWith ("#") ? 1 : n.length() == 2 ? -1 : 0) + 12) % 12 == i;
            }
            for (const auto& c : getChords (k))
                for (size_t i = 0; i < 3; ++i)
                    sameAsChords &= noteNames[(size_t) c.notes[i]] == c.noteNames[i];
        }
        check (right, "in every key, every name is the right note");
        check (sameAsChords, "in every key, the chords call their notes the same");
    }

    std::cout << "Every key, every octave\n";
    bool inKey = true, triads = true, rightNotes = true, ordered = true, smooth = true, spelled = true, bass = true;
    for (int k = 0; k < 24; ++k)
    {
        std::set<int> scale;
        for (const int n : { 0, 2, 4, 5, 7, 9, 11 })
            scale.insert ((SongKey::root (k) + (SongKey::isMinor (k) ? 3 : 0) + n) % 12); // (a minor key has the notes of the major key 3 above)
        const auto chords = getChords (k);
        for (const auto& c : chords)
        {
            for (int i = 0; i < 3; ++i)
            {
                inKey &= scale.count (c.notes[(size_t) i]) == 1;
                const auto& n = c.noteNames[(size_t) i]; // does the name say the note?
                spelled &= (juce::String ("C D EF G A B").indexOfChar (n[0]) + (n.endsWith ("#") ? 1 : n.length() == 2 ? -1 : 0) + 12) % 12 == c.notes[(size_t) i];
            }
            triads &= (c.notes[1] - c.notes[0] + 12) % 12 == (c.minor ? 3 : 4) && (c.notes[2] - c.notes[0] + 12) % 12 == 7;
            for (int base = 24; base <= 96; base += 12)
            {
                const auto notes = getNotes (c, base);
                std::set<int> played;
                for (const int n : notes) played.insert (n % 12);
                rightNotes &= notes.size() == 4 && played == std::set<int> (c.notes.begin(), c.notes.end()) && notes[0] % 12 == c.notes[0];
                ordered &= notes[0] < notes[1] && notes[1] < notes[2] && notes[2] < notes[3] && notes[3] - notes[1] < 12 && notes[0] >= 0 && notes[3] < 128;
                for (const auto& other : chords)
                    for (size_t i = 1; i < 4; ++i)
                        smooth &= std::abs (getNotes (other, base)[i] - notes[i]) <= 5;
                const auto low = getBassNote (c, base);
                bass &= low.size() == 1 && low[0] % 12 == c.notes[0] && low[0] >= base && low[0] < base + 12;
            }
        }
    }
    check (inKey, "every note belongs to the key");
    check (triads, "every chord is a real major or minor chord");
    check (spelled, "every name matches its note");
    check (rightNotes, "the notes played are the chord's, with the root at the bottom");
    check (ordered, "low to high, and within reach");
    check (smooth, "from any chord to any other, no finger moves more than 5 notes");
    check (bass, "a bass plays just the root");
    check (getNotes (getChords (0)[0], 60) == std::vector<int> { 48, 60, 64, 67 }, "C in C major is C, then C E G from middle C");

    std::cout << "Holding and letting go\n";
    {
        std::map<int, int> on; // note -> is it sounding?
        bool clean = true;
        const auto send = [&] (int note, bool down) { clean &= (on[note] == 1) != down; on[note] = down; };
        const auto sounding = [&] { std::vector<int> list; for (const auto& [n, d] : on) if (d) list.push_back (n); return list; };
        HeldNotes held;
        const auto c = getNotes (getChords (0)[0], 60), am = getNotes (getChords (0)[5], 60);
        held.press (0, c, send);
        held.press (5, am, send);
        held.release (0, send);
        check (sounding() == am, "Am pressed before C is let go: all of Am still sounds");
        held.release (5, send);
        check (sounding().empty(), "then nothing is left hanging");
        held.press (0, c, send);
        held.press (0, am, send);
        held.release (0, send);
        held.release (0, send);
        check (sounding().empty() && clean && ! held.isDown (0), "no note is started or stopped twice");
    }

    std::cout << (failures == 0 ? "All checks passed.\n" : "Some checks FAILED.\n");
    return failures == 0 ? 0 : 1;
}
