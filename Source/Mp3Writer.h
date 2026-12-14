#pragma once
// Mp3Writer.h - saves audio as an MP3 file, using the MP3 encoder built into
// Windows (Media Foundation). Nothing extra to install, and no licence fees:
// Windows already includes it.
//
// MP3 only allows 32, 44.1 or 48 kHz, so other sample rates (e.g. 96 kHz) are
// converted to 48 kHz first.

#include <juce_audio_basics/juce_audio_basics.h>

namespace Mp3Writer
{
    constexpr int bitRateKbps = 320; // the best MP3 quality (about 2.4 MB per minute)

    // Is Windows' MP3 encoder on this PC? (It's part of Windows 8 and later,
    // but some editions, e.g. "N" editions, leave the media features out.)
    bool isAvailable();

    // Writes stereo audio as an MP3. `progress` (0..1) is called as it goes;
    // return false from it to stop. Returns an error message, or "" if it worked.
    juce::String write (const juce::AudioBuffer<float>& audio, double sampleRate, const juce::File& file,
                        const std::function<bool (double)>& progress = {});
}
