#pragma once
// Loudness.h - "Make it louder" for exports.
//
// Streaming services measure how loud a song FEELS in "LUFS" (the standard way,
// ITU-R BS.1770: it weights the sound the way ears hear it, and ignores the
// quiet gaps). Most released songs are around -14 LUFS; a home demo is often
// -20 or quieter, so it sounds weak next to them.
//
// makeLouder() turns the whole song up to the target, and a "limiter" gently
// catches the loudest peaks so nothing goes over the ceiling (no distortion).
// It only ever turns UP: a song that's already loud is left at its level (its
// peaks are still caught, so it can't clip).

#include <juce_audio_basics/juce_audio_basics.h>

namespace Loudness
{
    constexpr double targetLufs = -14.0;   // like Spotify, YouTube, Apple Music
    constexpr float ceilingDb = -1.0f;     // the loudest a peak may be (a little headroom for MP3)

    // How loud the audio feels, in LUFS (-70 or lower means silence).
    double measureLufs (const juce::AudioBuffer<float>& audio, double sampleRate);

    struct Result
    {
        double lufsBefore = 0.0, lufsAfter = 0.0;
        double gainDb = 0.0;          // how much it was turned up
    };

    // Changes `audio` in place.
    Result makeLouder (juce::AudioBuffer<float>& audio, double sampleRate, double target = targetLufs);

    // Only the limiter: keeps every peak at or under `ceilingGain` (used by makeLouder).
    void limit (juce::AudioBuffer<float>& audio, double sampleRate, float ceilingGain);
}
