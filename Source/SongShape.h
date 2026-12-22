#pragma once
// SongShape.h - works out the outline of the whole song (how loud each moment
// is) for the song strip above the mixer. It's worked out from the recordings'
// waveforms, the notes and the faders, without playing anything, so it's quick:
// a picture to find your way by, not an exact measurement.

#include <vector>
#include "AudioTrack.h"
#include "MidiTrack.h"

namespace SongShape
{
    struct Track
    {
        std::vector<AudioRegion> recordings;
        std::vector<MidiRegion> notes;
        AutomationPoints automation;
        float volume = 1.0f;
        bool muted = false; // (solo doesn't change the shape: it's only for listening)
    };

    // The beat where the last part ends (0 = an empty song).
    double getEndBeat (const std::vector<Track>& tracks, double bpm);

    // The song from beat 0 to lengthInBeats, in `columns` equal slices. Each is
    // 0 (silent) to 1 (as loud as the song's loud parts).
    std::vector<float> compute (const std::vector<Track>& tracks, double lengthInBeats, double bpm, int columns);

    // A number that changes whenever the shape would (so it's only redone when needed).
    juce::uint64 getFingerprint (const std::vector<Track>& tracks, double lengthInBeats, double bpm, int columns);
}
