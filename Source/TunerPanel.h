#pragma once
// TunerPanel.h - the tuner: shown at the bottom (in place of Smart Controls)
// when you press the Tuner button (or T).
//
//   TUNER                     E          [----------|--o-------]
//   Play one string           82.6 Hz     flat   In tune   sharp     [Done]
//
// It listens to the microphone (input 1), finds the nearest note, and shows
// how far off you are in cents (100 cents = one semitone). Green = in tune.
// Any tuning works (standard, drop D...): it always shows the nearest note.

#include <juce_gui_basics/juce_gui_basics.h>
#include "PitchDetector.h"

class TunerPanel : public juce::Component, private juce::Timer
{
public:
    explicit TunerPanel (PitchDetector& detector);

    std::function<void()> onClose; // "Done"

    static constexpr int preferredHeight = 150;
    static constexpr double inTuneCents = 5.0; // within this many cents counts as in tune

    void paint (juce::Graphics& g) override;
    void resized() override;
    void visibilityChanged() override;

private:
    void timerCallback() override;

    PitchDetector& detector;
    juce::TextButton doneButton { "Done" };

    // What's showing (smoothed, so the needle doesn't jitter).
    bool hasNote = false;
    int note = 0;                 // e.g. 40 = E2, the low E string
    double cents = 0.0;           // shown needle position, -50..+50
    double frequency = 0.0;       // Hz
    int framesSinceHeard = 1000;  // timer ticks since the last clear note
    std::vector<double> recent;   // the last few readings (in notes), for a steady median
};
