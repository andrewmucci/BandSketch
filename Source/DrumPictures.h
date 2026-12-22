#pragma once
// DrumPictures.h - a small picture of each drum, so you can find the kick without
// reading. Used on the computer keyboard's pads and in the Step Sequencer.
//
// The shape says which one (toms get smaller as they get higher, the two hi-hat
// cymbals are together or apart); the colour says what kind: coral = drums, gold = cymbals.

#include <juce_graphics/juce_graphics.h>

enum class DrumPicture { none, kick, kick2, snare, snare2, rimShot, clap, cowbell,
                         lowTom, lowMidTom, midTom, highTom, closedHat, openHat,
                         crash, crash2, ride, ride2, rideBell, china };

// Draws it as big as fits in the area, in the middle.
void drawDrumPicture (juce::Graphics& g, DrumPicture picture, juce::Rectangle<float> area);
