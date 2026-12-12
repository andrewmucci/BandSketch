#pragma once
// TimelineComponent.h - the right-hand part of the window: the bar ruler, the
// track lanes with their regions, and the playhead.
//
// It doesn't make any sound. It just DRAWS what's in the Transport and the
// tracks, and changes the Transport when you click the ruler.

#include <optional>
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
    void mouseUp (const juce::MouseEvent& event) override;
    void mouseMove (const juce::MouseEvent& event) override; // changes the pointer over regions

    int getSelectedRegionId() const { return selectedRegionId; } // 0 = nothing selected

    // Editing (called by MainComponent's keyboard shortcuts)
    void splitAtPlayhead();      // Ctrl+T / S
    void deleteSelectedRegion(); // Delete / Backspace

private:
    // What a mouse drag on a region is doing.
    enum class DragMode { none, move, trimStart, trimEnd };
    DragMode getDragModeAt (const AudioRegion& region, juce::Point<int> position) const;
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

    // Regions on screen
    juce::Rectangle<float> getRegionBounds (const AudioRegion& region) const;
    std::optional<AudioRegion> findRegionAt (juce::Point<int> position) const;
    double snapToGrid (double beat) const;

    Transport& transport;
    AudioTrack& micTrack;
    AudioRecorder& recorder;

    double pixelsPerBeat = 20.0; // the current zoom level

    // Selecting and dragging regions
    int selectedRegionId = 0;            // 0 = none
    int draggingRegionId = 0;            // 0 = not dragging
    DragMode dragMode = DragMode::none;
    AudioRegion regionBeforeDrag;        // the region as it was when the drag began

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TimelineComponent)
};
