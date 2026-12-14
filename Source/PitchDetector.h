#pragma once
// PitchDetector.h - works out which note you're playing, for the tuner.
//
// The audio thread hands it the microphone's sound (pushSamples). About 20
// times a second the tuner asks for the latest pitch (analyse), which looks
// at the last ~85 ms of sound on the UI thread, never on the audio thread.
//
// How it finds the pitch: the "YIN" method (de Cheveigné & Kawahara, 2002).
// A note repeats its wave shape over and over; YIN slides a copy of the sound
// along itself and finds the smallest shift where the copy lines up again.
// That shift is one wave (the "period"), and frequency = 1 / period.
// It ignores overtones well, which matters for guitar strings.

#include <juce_core/juce_core.h>
#include <atomic>
#include <vector>

class PitchDetector
{
public:
    struct Reading
    {
        bool found = false;      // false: too quiet, or no clear note (e.g. strumming a chord)
        double frequency = 0.0;  // Hz, e.g. 110.0 for the A string
        float level = 0.0f;      // how loud (RMS, 0..1)
    };

    // Not on the audio thread (it reserves memory).
    void prepare (double sampleRate);

    // Audio thread: the mic's sound, as it arrives.
    void pushSamples (const float* samples, int numSamples) noexcept;

    // UI thread: the pitch of the latest sound.
    Reading analyse();

    // The detection itself, on any sound (used by analyse, and by TunerCheck).
    static Reading detect (const float* samples, int numSamples, double sampleRate);

    static constexpr double lowestFrequency = 60.0;    // below a low B on a 5-string... plenty for guitar (low E = 82 Hz)
    static constexpr double highestFrequency = 1200.0; // well above the high E string's 12th fret (659 Hz)

    // Musical helpers: 440 Hz = A4 = note 69. Cents: 100 per semitone.
    static double frequencyToNote (double frequency, double a4 = 440.0);
    static juce::String noteName (int noteNumber); // "E", "F#", ...

private:
    static constexpr int ringSize = 16384; // (a power of two, so wrapping is a cheap mask)
    std::vector<float> ring = std::vector<float> (ringSize, 0.0f);
    std::atomic<juce::uint32> writePosition { 0 };
    double sampleRate = 48000.0;
    std::vector<float> scratch; // (UI thread)
};
