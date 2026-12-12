#pragma once
// TracksComponent.h - all the track rows: a header on the left of each row and
// a lane with regions on the right, plus the "+ Audio Track" button.
// It sits inside a Viewport (in MainComponent), so it scrolls up and down when
// there are more tracks than fit in the window.
//
// Row 0 is the Piano (MIDI) track. Rows 1, 2, 3... are audio tracks 0, 1, 2...

#include <optional>
#include <juce_gui_basics/juce_gui_basics.h>
#include "Transport.h"
#include "TimelineView.h"
#include "AudioTrack.h"
#include "AudioRecorder.h"
#include "TrackHeaderComponent.h"

class TracksComponent : public juce::Component
{
public:
    TracksComponent (Transport& transportToUse, const TimelineView& viewToUse,
                     AudioTrackList& audioTracksToUse, AudioRecorder& recorderToUse);

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& event) override;
    void mouseDrag (const juce::MouseEvent& event) override;
    void mouseUp (const juce::MouseEvent& event) override;
    void mouseMove (const juce::MouseEvent& event) override;

    // Tracks
    void addAudioTrack();
    int getRecordTrackIndex() const { return recordTrackIndex; }
    void setRecordTrack (int audioTrackIndex);
    int getRequiredHeight() const;
    TrackHeaderComponent& getPianoHeader()                 { return pianoHeader; }
    TrackHeaderComponent& getAudioHeader (int trackIndex)  { return audioHeaders[(size_t) trackIndex]; }

    // Editing (called by MainComponent's keyboard shortcuts)
    void splitAtPlayhead();      // Ctrl+T / S
    void deleteSelectedRegion(); // Delete / Backspace
    bool isDragging() const { return draggingTrack >= 0; } // the zoom holds still while you drag

private:
    // What a mouse drag on a region is doing.
    enum class DragMode { none, move, trimStart, trimEnd };

    // "The region under the mouse, and which track it's on."
    struct RegionHit
    {
        int track;
        AudioRegion region;
    };

    juce::Rectangle<int> getLaneArea (int row) const;
    float beatToX (double beat) const { return (float) TrackLayout::laneLeft + view.beatToX (beat); }
    int getAudioTrackAt (int y) const; // -1 if not over an audio lane

    juce::Rectangle<float> getRegionBounds (int track, const AudioRegion& region) const;
    std::optional<RegionHit> findRegionAt (juce::Point<int> position) const;
    DragMode getDragModeAt (int track, const AudioRegion& region, juce::Point<int> position) const;

    void drawAudioRegion (juce::Graphics& g, int track, const AudioRegion& region);
    void drawRecordingRegion (juce::Graphics& g);
    void updateLayout();

    Transport& transport;
    const TimelineView& view;
    AudioTrackList& audioTracks;
    AudioRecorder& recorder;

    TrackHeaderComponent pianoHeader;
    std::array<TrackHeaderComponent, AudioTrackList::maxTracks> audioHeaders;
    juce::TextButton addTrackButton { "+ Audio Track" };
    int recordTrackIndex = 0;

    // Selecting and dragging regions
    int selectedRegionId = 0;            // 0 = none
    int draggingTrack = -1;              // -1 = not dragging
    int draggingRegionId = 0;
    DragMode dragMode = DragMode::none;
    AudioRegion regionBeforeDrag;        // the region as it was when the drag began

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TracksComponent)
};
