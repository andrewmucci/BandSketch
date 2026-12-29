#pragma once
// KeyboardPanel.h - play drums and keys with your computer's keyboard (press K).
// For when there's no MIDI keyboard around.
//
//   Keyboard tracks: A S D F... are the white keys, W E T Y U... the black ones.
//                    Z and X go an octave down or up.
//                    Or switch to Chords: A to H each play a whole chord that fits the
//                    song's key (see ChordPads.h).
//   Drum tracks:     A = kick, S = snare, F and G = hi-hats... X shows more sounds, on
//                    kits that have them (Z goes back).
//
// It shows at the bottom of the window: the notes, with the letter to press under each. You can click the
// keys too. The notes go wherever a MIDI keyboard's notes go, so recording,
// layering and everything else works the same.

#include <array>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "ChordPads.h"
#include "DrumPictures.h"

class KeyboardPanel : public juce::Component
{
public:
    enum class Sound { none, keys, bass,
                       drums,        // the built-in electronic kits: 11 sounds, all on the keys at once
                       acousticKit,  // the recorded kit: no clap, but a second snare and more cymbals and toms
                       otherKit };   // a kit you added: the standard drum notes

    KeyboardPanel();

    std::function<void (int noteNumber, int velocity)> onNote; // velocity 0 = let go
    std::function<void()> onClose;

    void setTrack (Sound sound, const juce::String& trackName); // the track you're playing (cheap if it's the same)
    void setSongKey (int key); // for the chords and the notes' names (as in KeyFinder.h; cheap if it's the same)

    // From the window's keyPressed: true = this key belongs to the panel, so it mustn't
    // also be a shortcut (S would split a region...).
    bool handleKeyPress (const juce::KeyPress& key);
    // From the window's keyStateChanged: plays and lets go of notes. True = one of ours changed.
    bool updateKeys();
    void releaseAll(); // let go of everything (closing, another track, another window in front)

    static constexpr int preferredHeight = 144;

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override { playWithMouse (findKeyAt (e.position)); }
    void mouseDrag (const juce::MouseEvent& e) override { playWithMouse (findKeyAt (e.position)); }
    void mouseUp (const juce::MouseEvent&) override     { playWithMouse (-1); }

private:
    struct Key { char letter; int semitone; bool black; int drumNote; const char* drumName; DrumPicture picture; };
    static const std::array<Key, 17> keys;
    static constexpr int velocity = 100;
    static constexpr int numWhite = 10;

    struct Drum { int note; const char* name; DrumPicture picture; };
    Drum getDrum (int key) const;                    // what this key plays on a drum track (note -1 = nothing)
    bool isDrums() const        { return sound == Sound::drums || sound == Sound::acousticKit || sound == Sound::otherKit; }
    bool hasMoreDrums() const   { return sound == Sound::acousticKit || sound == Sound::otherKit; }
    bool canPlayChords() const  { return sound == Sound::keys || sound == Sound::bass; }
    bool showsChords() const    { return chordMode && canPlayChords(); }
    void setChordMode (bool shouldPlayChords);
    int getChordPad (int key) const;                 // which chord this key plays (-1 = none)
    std::vector<int> getNotes (int key) const;       // empty = does nothing on this track
    juce::Rectangle<float> getKeyBounds (int key) const;
    int findKeyAt (juce::Point<float> position) const;
    void playWithMouse (int key);
    void refresh (int key);                          // plays or lets go, to match typed / mouseKey
    void moveOctave (int direction);                 // (on drums: the other set of sounds)

    Sound sound = Sound::none;
    juce::String trackName;
    int baseNote = 60;                               // what A plays (60 = middle C)
    bool chordMode = false;                          // Chords, not Notes (kept while you go to other tracks)
    int songKey = SongKey::notSet;
    std::array<ChordPads::Chord, ChordPads::numPads> chords = ChordPads::getChords (SongKey::notSet);
    std::array<juce::String, 12> noteNames = ChordPads::getNoteNames (SongKey::notSet);
    bool moreDrums = false;                          // showing the second set of drum sounds
    std::array<bool, 17> typed {};                   // held on the keyboard
    ChordPads::HeldNotes sounding;                   // the notes each key is playing
    int mouseKey = -1;

    juce::TextButton doneButton { "Done" }, octaveDown { "-" }, octaveUp { "+" };
    juce::TextButton notesButton { "Notes" }, chordsButton { "Chords" };
};
