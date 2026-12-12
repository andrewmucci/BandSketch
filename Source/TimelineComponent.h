#pragma once
// TimelineComponent.h - the right-hand part of the window: the bar ruler, the
// track lanes with their regions, and the playhead.
//
// It doesn't make any sound. It just DRAWS what's in the Transport and the
// tracks, and changes the Transport when you click the ruler.

#include <juce_gui_basics/juce_gui_basics.h>
#include "Transport.h"
#include "AudioTrack.h"
#include "AudioRecorder.h"

// Sizes shared by the track headers (in MainComponent) and the lanes (here),
// so they line up.
namespace TrackLayout
{
    constexpr int headerWidth = 300;
    constexpr int rulerHeight = 28;
    constexpr int rulerGap    = 8;   // space between the ruler and the first track
    constexpr int trackHeight = 84;
    constexpr int trackGap    = 12;  // space between tracks
    constexpr int numTracks   = 2;   // 0 = Piano, 1 = Microphone

    constexpr int getTrackTop (int trackIndex) { return rulerHeight + rulerGap + trackIndex * (trackHeight + trackGap); }
    constexpr int totalHeight = getTrackTop (numTracks) - trackGap;
}

class TimelineComponent : public juce::Component
{
public:
    TimelineComponent (Transport& transportToUse, AudioTrack& micTrackToUse, AudioRecorder& recorderToUse);

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& event) override;
    void mouseDrag (const juce::MouseEvent& event) override;

private:
    // Converting between beats (song position) and pixels (screen position).
    double getPixelsPerBeat() const;
    float beatToX (double beat) const;
    double xToBeat (float x) const;

    juce::Rectangle<int> getRulerArea() const;
    juce::Rectangle<int> getLaneArea (int trackIndex) const;

    void drawRuler (juce::Graphics& g);
    void drawLanes (juce::Graphics& g);
    void drawAudioRegion (juce::Graphics& g, const AudioRegion& region, juce::Rectangle<int> lane);
    void drawRecordingRegion (juce::Graphics& g, juce::Rectangle<int> lane);
    void drawPlayhead (juce::Graphics& g);

    void movePlayheadTo (float x);

    Transport& transport;
    AudioTrack& micTrack;
    AudioRecorder& recorder;

    double pixelsPerBeat = 20.0; // the current zoom level

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TimelineComponent)
};
