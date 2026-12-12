#pragma once
// TimelineView.h - shared sizes and the zoom level, used by the ruler, the
// track headers and the track lanes so they all line up.

namespace TrackLayout
{
    constexpr int headerWidth = 300;              // track headers on the left
    constexpr int laneLeft    = headerWidth + 8;  // where the lanes (and the ruler) start
    constexpr int rulerHeight = 28;
    constexpr int trackHeight = 84;
    constexpr int trackGap    = 12;               // space between track rows

    constexpr int getRowTop (int row) { return row * (trackHeight + trackGap); }

    // How tracks are numbered in the code:
    //   audio tracks:      0, 1, 2...
    //   instrument tracks: -1, -2, -3...  (instrument track k is -(k + 1))
    // So "track < 0" means an instrument track.
    constexpr bool isInstrumentTrack (int track) { return track < 0; }
    constexpr int instrumentIndex (int track)    { return -track - 1; } // -1 -> 0, -2 -> 1...
    constexpr int instrumentTrack (int index)    { return -index - 1; } // 0 -> -1, 1 -> -2...
    constexpr int pianoTrack = -1;                                      // instrument track 0
}

// The zoom level: how many pixels wide one beat is. x = 0 is the start of bar 1.
// MainComponent recalculates it (auto-zoom) and everything else reads it.
struct TimelineView
{
    double pixelsPerBeat = 20.0;

    float beatToX (double beat) const { return (float) (beat * pixelsPerBeat); }
    double xToBeat (float x) const    { return x / pixelsPerBeat; }
};
