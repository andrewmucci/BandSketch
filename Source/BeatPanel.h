#pragma once
// BeatPanel.h - the big beat numbers at the bottom of the window, to follow with your
// eyes when you can't hear the click. BeatNumbers.h decides when they show.
//
//   RECORDING      +-----+ +-----+ +=====+ +-----+
//   Lead Vocal     |  1  | |  2  | |  3  | |  4  |
//   Bar 3          +-----+ +-----+ +=====+ +-----+

#include <juce_gui_basics/juce_gui_basics.h>
#include "Transport.h"

class BeatPanel : public juce::Component
{
public:
    explicit BeatPanel (const Transport& transport);

    void setTrackName (const juce::String& name) { trackName = name; }

    static constexpr int preferredHeight = 130; // (the same as Smart Controls, so the tracks don't jump)

    void paint (juce::Graphics& g) override;

private:
    const Transport& transport;
    juce::String trackName;

    // Draws in step with the screen (not our usual 30 times a second), so each number
    // lights up as close to its beat as it can.
    juce::VBlankAttachment onEveryFrame;
};
