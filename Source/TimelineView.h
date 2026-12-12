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
}

// The zoom level: how many pixels wide one beat is. x = 0 is the start of bar 1.
// MainComponent recalculates it (auto-zoom) and everything else reads it.
struct TimelineView
{
    double pixelsPerBeat = 20.0;

    float beatToX (double beat) const { return (float) (beat * pixelsPerBeat); }
    double xToBeat (float x) const    { return x / pixelsPerBeat; }
};
