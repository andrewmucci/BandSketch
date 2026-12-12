#pragma once
// AudioImport.h - bringing audio files (WAV, MP3, FLAC, AIFF, Ogg) into a song.
//
// An imported file is decoded, converted to the song's sample rate (so a 44.1 kHz
// MP3 plays at the right speed in a 48 kHz session), and saved as a WAV copy next
// to your recordings. From then on it's treated exactly like a take: the copy
// moves into the song's folder when you save, so the song never depends on the
// original file.

#include <juce_audio_formats/juce_audio_formats.h>
#include "AudioTrack.h"

namespace AudioImport
{
    bool canImport (const juce::File& file); // judged by the file extension

    struct Result
    {
        std::shared_ptr<const AudioClip> clip; // nullptr if it failed
        juce::String error;                    // why it failed
    };

    // Slow (it reads the whole file), so call it on a background thread.
    // `progress` gets 0.0 to 1.0 and returns false to cancel.
    Result importFile (const juce::File& source, double targetSampleRate, const juce::File& saveFolder,
                       const std::function<bool (double)>& progress);
}
