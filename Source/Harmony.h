#pragma once
// Harmony.h - sings a second voice above or below a recorded one ("Add Harmony").
//
//   1. Follow the pitch of the singing (PitchCorrector::followPitch) and turn it into
//      steady notes in the song's key.
//   2. For each note, pick the harmony's: the nearest note of the chord that's playing,
//      at least a third away. (No chords to follow? Then a third up or down the scale.)
//      A long note changes along with the chords under it.
//   3. Move the voice there (PitchCorrector::movePitch), keeping its own sound and timing.
//
// So it sounds like a second person and not a copy, it's a few milliseconds late,
// drifts very slightly, keeps some of the singer's own slides, and leaves most of the
// "s" sounds and breaths to the main voice.
//
// No screen or tracks in here; Tools/HarmonyCheck.cpp checks it.

#include "ChordFinder.h"

namespace Harmony
{
    enum class Voice { high, low };

    struct Settings
    {
        int key = 0;                            // as in KeyFinder.h: 0-11 major, 12-23 minor
        std::vector<ChordFinder::Chord> chords; // from ChordFinder (may be empty)
        double startBeat = 0.0;                 // the song position of the first sample
        double samplesPerBeat = 24000.0;
    };

    struct Note // one steady note, for checking
    {
        double startSeconds = 0.0, endSeconds = 0.0;
        int sung = 0, harmony = 0; // 60 = middle C
    };

    // The harmony note for one sung note.
    int pickNote (int sung, const ChordFinder::Chord* chord, int key, Voice voice);

    // Returns one harmony channel per input channel, the same length. Slow: never on the audio thread.
    // `notes` is empty afterwards if there was no clear singing.
    std::vector<std::vector<float>> sing (const float* const* channels, int numChannels, int numSamples, double sampleRate,
                                          const Settings& settings, Voice voice, std::vector<Note>* notes = nullptr);
}
