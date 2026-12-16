#pragma once
#include <cmath>
#include <juce_core/juce_core.h>
// TimelineView.h - shared sizes and the zoom level, used by the ruler, the
// track headers and the track lanes so they all line up.

namespace TrackLayout
{
    constexpr int headerWidth = 300;              // track headers on the left
    constexpr int laneLeft    = headerWidth + 8;  // where the lanes (and the ruler) start
    constexpr int rulerHeight = 28;
    constexpr int trackHeight = 84;
    constexpr int foldedHeight = 42;              // a folded track (half height)
    constexpr int trackGap    = 6;                // space between track rows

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

// The zoom and scroll position: how many pixels wide one beat is, and which beat
// is at the left edge (0 = the start of bar 1). MainComponent sets them (zoom to
// fit, or your own zoom) and everything else reads them.
struct TimelineView
{
    double pixelsPerBeat = 20.0;
    double scrollBeat = 0.0; // the beat at the left edge

    float beatToX (double beat) const       { return (float) ((beat - scrollBeat) * pixelsPerBeat); }
    double xToBeat (float x) const          { return x / pixelsPerBeat + scrollBeat; }
    float beatsToWidth (double beats) const { return (float) (beats * pixelsPerBeat); } // a length, not a position

    double firstVisibleBar (double beatsPerBar) const { return std::floor (juce::jmax (0.0, scrollBeat) / beatsPerBar); }

    // The snap grid follows the zoom: whole beats when zoomed out, then halves,
    // quarters... (1/8, 1/16, 1/32 notes in 4/4) as you zoom in, so you can always
    // place things as precisely as you can see. (Hold Alt while dragging: no snapping.)
    double gridBeats (double beatsPerClick) const
    {
        constexpr float minimumGap = 18.0f;     // pixels between grid lines
        constexpr double finest = 1.0 / 8.0;     // a 1/32 note
        double grid = beatsPerClick;
        while (grid / 2.0 >= finest - 1.0e-9 && beatsToWidth (grid / 2.0) >= minimumGap)
            grid /= 2.0;
        return grid;
    }

    double snap (double beat, double beatsPerClick) const
    {
        const double grid = gridBeats (beatsPerClick);
        return std::round (beat / grid) * grid;
    }
};
