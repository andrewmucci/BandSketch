#pragma once
// Transport.h - the shared "tape machine" state: playing? recording? tempo?
// Where's the playhead?
//
// The UI thread, the audio thread and the timeline all read and write these,
// so every value is std::atomic (safe to share between threads).
//
// POSITIONS are measured in quarter notes, which we call "beats":
//   0.0 = the start of bar 1. In 4/4, bar 2 starts at 4.0. In 3/4, at 3.0.

#include <atomic>
#include <cmath>

struct Transport
{
    std::atomic<bool> isPlaying { false };
    std::atomic<bool> isRecording { false };
    std::atomic<bool> clickEnabled { true };
    std::atomic<bool> countInEnabled { true }; // a bar of clicks before recording starts

    std::atomic<double> bpm { 120.0 };
    std::atomic<int> timeSigNumerator { 4 };   // top number: clicks per bar
    std::atomic<int> timeSigDenominator { 4 }; // bottom number: 4 = quarter-note clicks, 8 = eighth-note clicks
    std::atomic<int> songKey { -1 };           // the song's key: -1 = not set (see SongKey in KeyFinder.h)

    std::atomic<double> startPosition { 0.0 };       // where Play starts (set by clicking the ruler)
    std::atomic<double> recordStartPosition { 0.0 }; // where the current recording begins
    std::atomic<double> currentPosition { 0.0 };     // where the song is right now (written by the audio thread)
    std::atomic<double> jumpRequest { -1.0 };        // "please jump here" while playing (-1 = no request)

    // Cycle: playback loops between cycleStart and cycleEnd (in beats) while it's on.
    std::atomic<bool> cycleEnabled { false };
    std::atomic<double> cycleStart { 0.0 }, cycleEnd { 0.0 }; // cycleEnd <= cycleStart = no cycle set yet

    // Loop recording: recording with the cycle on keeps going round the cycle;
    // every pass becomes a take. loopPass counts the passes (0 = the first).
    // layering: on an instrument track, every pass ADDS to the loop instead (see LayerRecording.h).
    std::atomic<bool> loopRecording { false };
    std::atomic<int> loopPass { 0 };
    std::atomic<bool> layering { false };

    double getQuarterNotesPerBar() const   { return timeSigNumerator.load() * 4.0 / timeSigDenominator.load(); }
    double getQuarterNotesPerClick() const { return 4.0 / timeSigDenominator.load(); }
    double getSamplesPerBeat (double sampleRate) const { return sampleRate * 60.0 / bpm.load(); }

    // Moves the playhead (while it's playing, the audio thread jumps on its next block).
    void moveTo (double beat)
    {
        if (isRecording)
            return; // never in the middle of a recording
        beat = beat > 0.0 ? beat : 0.0;
        startPosition = beat;
        if (isPlaying)
            jumpRequest = beat;
        else
            currentPosition = beat;
    }

    // The arrow keys: the start of the next bar, or of this one (or of the bar before,
    // if you're already at its start; while playing, "at its start" is its first half second).
    double getNextBar (double beat) const
    {
        const double bar = getQuarterNotesPerBar();
        return (std::floor (beat / bar + 1.0e-6) + 1.0) * bar;
    }
    double getPreviousBar (double beat, bool playing) const
    {
        const double bar = getQuarterNotesPerBar();
        const double thisBar = std::floor (beat / bar + 1.0e-6) * bar;
        const double closeEnough = playing ? std::fmin (bar / 2.0, 0.5 * bpm.load() / 60.0) : 1.0e-3;
        const double target = beat - thisBar <= closeEnough ? thisBar - bar : thisBar;
        return target > 0.0 ? target : 0.0;
    }

    // Round a position to the nearest beat (click): quarter notes in x/4, eighth notes in x/8.
    double snapToGrid (double beat) const
    {
        const double beatsPerClick = getQuarterNotesPerClick();
        return std::round (beat / beatsPerClick) * beatsPerClick;
    }
};
