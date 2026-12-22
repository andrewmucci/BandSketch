#pragma once
// LeadIn.h - "Silence before the song" for exports: some quiet before the first
// note, for songs that start right away. Only the exported file gets it; nothing
// in the song moves.

#include <juce_audio_basics/juce_audio_basics.h>

namespace LeadIn
{
    constexpr int choices[] = { 0, 1, 2, 3, 4, 5, 10 }; // seconds, for the export window
    constexpr int maxSeconds = 10;

    // Puts `seconds` of silence in front of the audio. (Throws std::bad_alloc if
    // there isn't enough memory for the longer song.)
    inline void add (juce::AudioBuffer<float>& audio, double sampleRate, int seconds)
    {
        const int silence = juce::roundToInt (sampleRate * seconds);
        if (silence <= 0)
            return;

        const int length = audio.getNumSamples();
        juce::AudioBuffer<float> longer (audio.getNumChannels(), silence + length);
        for (int ch = 0; ch < audio.getNumChannels(); ++ch)
        {
            longer.clear (ch, 0, silence);
            longer.copyFrom (ch, silence, audio, ch, 0, length);
        }
        audio = std::move (longer);
    }
}
