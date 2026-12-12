#pragma once
// SongFile.h - saving and opening songs.
//
// A song is a FOLDER, so you can copy, back up or zip it as one thing:
//
//   Documents\BandSketch\Songs\My Song\
//       My Song.bandsketch     <- small XML text file: tempo, tracks, regions
//       Audio\                 <- the WAV files the regions play
//           Take 1.wav
//           Take 2.wav
//
// The .bandsketch file stores each WAV's path RELATIVE to the song folder
// ("Audio/Take 1.wav"), so the song still works after you move or rename the folder.

#include <vector>
#include "AudioTrack.h"

// Everything in a song, in plain form. MainComponent fills one of these in to
// save, and reads one back after opening.
struct SongState
{
    struct Track
    {
        juce::String name;
        float volume = 1.0f;
        std::vector<AudioRegion> regions;
    };

    double bpm = 120.0;
    int timeSigNumerator = 4;
    int timeSigDenominator = 4;
    float pianoVolume = 0.8f;
    std::vector<Track> tracks;
};

namespace SongFile
{
    inline const juce::String fileExtension = ".bandsketch";

    // Where songs go by default: Documents\BandSketch\Songs
    juce::File getDefaultSongsFolder();

    // Writes the song file. Any audio that isn't in this song's Audio folder yet
    // (new takes, or every take after a "Save As") is copied there first.
    juce::Result save (const SongState& song, const juce::File& songFile);

    // Reads a song file. If some WAV files are missing, the song still opens
    // without those regions, and `warnings` says which files couldn't be found.
    juce::Result load (const juce::File& songFile, SongState& song, juce::StringArray& warnings);
}
