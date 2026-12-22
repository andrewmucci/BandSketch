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
#include "MidiTrack.h"
#include "TrackEffects.h"
#include "InstrumentTrack.h"
#include "SongSections.h"

// Everything in a song, in plain form. MainComponent fills one of these in to
// save, and reads one back after opening.
struct SongState
{
    struct Track
    {
        juce::String name;
        float volume = 1.0f;
        std::vector<AudioRegion> regions;
        TrackEffects::KnobValues smartControls = TrackEffects::getDefaults();
        bool muted = false, soloed = false;
        juce::Colour colour { 0xffe0a030 };
        float pan = 0.0f; // -1 = left, +1 = right
        AutomationPoints volumeAutomation;
        int inputChannel = 0; // which input it records from: 0 = Input 1, 1 = Input 2
        bool folded = false;  // shown at half height
        float pitchCorrection = 0.0f; // the Pitch Correction knob: 0 = off ... 1 = snap to the note
        bool pitchLimitToKey = true;  // ...only to notes in the song's key (when it has one)
        juce::StringArray mixCheckOnPurpose; // Check My Mix findings you said are fine (see MixCheck::getTopicName)
    };

    double bpm = 120.0;
    int timeSigNumerator = 4;
    int key = -1; // the song's key: -1 = not set (see SongKey in KeyFinder.h)
    int timeSigDenominator = 4;
    std::vector<Track> tracks;
    std::vector<int> trackOrder; // top to bottom: audio track i = i, instrument track k = -(k + 1) (empty = instruments first)

    // Instrument (MIDI) tracks: Piano, drums, 808...
    struct InstrumentTrack
    {
        juce::String name = "Piano";
        float volume = 0.8f;
        juce::String instrument; // an .sfz file (see SongFile::instrumentToText), or empty = Simple Keys
        std::vector<MidiRegion> regions;
        TrackEffects::KnobValues smartControls = TrackEffects::getDefaults();
        bool muted = false, soloed = false;
        juce::Colour colour { 0xff5c9ded };
        float pan = 0.0f;
        AutomationPoints volumeAutomation;
        DrumGrooveSettings drummer; // the Drummer's settings (Drums tracks)
        bool folded = false;        // shown at half height
        juce::StringArray mixCheckOnPurpose;
    };
    std::vector<InstrumentTrack> instrumentTracks;
    bool cycleEnabled = false;
    double cycleStart = 0.0, cycleEnd = 0.0; // in beats (end <= start = no cycle)
    SongSections::List sections; // the named parts: Intro, Verse 1, Chorus...
    float masterVolume = 1.0f; // the mixer's Master fader
    int exportSilenceBefore = 0; // seconds of silence before the song, in exports only (see LeadIn.h)
    juce::StringArray mixCheckOnPurpose; // ...and the findings about the whole song
};

namespace SongFile
{
    inline const juce::String fileExtension = ".bandsketch";

    // Where songs go by default: Documents\BandSketch\Songs
    juce::File getDefaultSongsFolder();

    // Where takes go while a song has never been saved: Documents\BandSketch\Recordings
    juce::File getRecordingsFolder();

    // Where SFZ instruments live: Documents\BandSketch\Instruments
    juce::File getInstrumentsFolder();

    // Instruments are stored in songs relative to the Instruments folder
    // ("LivingRoom Upright/Piano.sfz"), so songs still work on another PC.
    juce::String instrumentToText (const juce::File& sfzFile);
    juce::File instrumentFromText (const juce::String& text);

    // What saving tidied up, so we can tell you.
    struct CleanupReport
    {
        int filesRecycled = 0;
        juce::int64 bytesRecycled = 0;
    };

    // Writes the song file, and keeps your disk tidy:
    //  - Takes waiting in Recordings are MOVED into this song's Audio folder.
    //    (Takes from another song, after a "Save As", are copied: that song still needs them.)
    //  - WAV files in this song's Audio folder that no region uses any more, and
    //    leftover takes in Recordings, go to the Windows Recycle Bin (not deleted
    //    for good: you can restore them from there).
    juce::Result save (const SongState& song, const juce::File& songFile, CleanupReport& cleanup);

    // Autosave: writes a RECOVERY copy of the song (see MainComponent's autosave).
    // Unlike save(), it never moves, copies or tidies away any of your audio: it
    // just points at each WAV file where it already is. (Audio that isn't in a file
    // yet is written next to the recovery copy, in its Audio folder.)
    juce::Result saveRecoveryCopy (const SongState& song, const juce::File& recoveryFile);

    // Reads a song file. If some WAV files are missing, the song still opens
    // without those regions, and `warnings` says which files couldn't be found.
    juce::Result load (const juce::File& songFile, SongState& song, juce::StringArray& warnings);
}
