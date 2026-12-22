#pragma once
// PitchCorrector.h - pitch correction ("auto-tune") for a recorded vocal.
//
// It works on a whole recording at once (not live), in three steps:
//
//   1. Follow the pitch: every 5 ms, which note is being sung? This reuses the
//      tuner's detector (PitchDetector::detect, the "YIN" method), on a
//      lower-rate copy of the sound so it's quick.
//   2. Decide the target: the nearest note (or the nearest note in the song's
//      key), and how far to move towards it. The Amount sets how hard and how
//      fast: a little nudges notes gently and keeps slides and vibrato; all the
//      way snaps instantly to the note (the robotic "auto-tune" sound).
//   3. Move the pitch without changing the timing ("PSOLA"): the voice is cut
//      into small overlapping pieces, one per wave of the note. Putting the
//      pieces a little closer together raises the pitch; further apart lowers
//      it. Each piece is taken from the same moment it's played back at, so
//      nothing slides in time, and "s" sounds and breaths pass through as they are.

#include <vector>

namespace PitchCorrector
{
    struct Settings
    {
        float amount = 0.0f;  // 0 = off (the sound is untouched) ... 1 = snap instantly
        int keyRoot = -1;     // -1 = any note; 0 = C, 1 = C#, ... 11 = B
        bool minorKey = false;
        double a4 = 440.0;    // tuning
    };

    // One moment of the followed pitch (for checking, and for drawing later).
    struct PitchPoint
    {
        double seconds = 0.0;
        bool voiced = false;     // a clear note (not silence, a breath or an "s")
        double note = 0.0;       // sung pitch as a note number: 69 = A4, 69.5 = a quarter-tone sharp
        double shift = 0.0;      // how far it's moved, in semitones
    };

    // Returns the corrected sound, the same length as the input.
    // With amount 0 it's an exact copy. (Not for the audio thread: it takes a while.)
    std::vector<float> correct (const float* samples, int numSamples, double sampleRate,
                                const Settings& settings, std::vector<PitchPoint>* pitchOut = nullptr);

    // The same for a stereo (or any) recording: the pitch is followed on all the
    // channels mixed together, and every channel is moved the same way, so left
    // and right stay together. Returns one corrected channel per input channel.
    std::vector<std::vector<float>> correctChannels (const float* const* channels, int numChannels, int numSamples,
                                                     double sampleRate, const Settings& settings,
                                                     std::vector<PitchPoint>* pitchOut = nullptr);

    // Step 3 alone: moves each moment by its `shift` (used for harmonies, which decide their own).
    std::vector<std::vector<float>> movePitch (const float* const* channels, int numChannels, int numSamples,
                                               double sampleRate, const std::vector<PitchPoint>& points);

    // Step 1 alone: the pitch every 5 ms.
    std::vector<PitchPoint> followPitch (const float* samples, int numSamples, double sampleRate);

    // How the Amount maps to strength (how much of the way to the note) and
    // speed (seconds to get most of the way there).
    float strengthFor (float amount);
    float retuneSecondsFor (float amount);
}
