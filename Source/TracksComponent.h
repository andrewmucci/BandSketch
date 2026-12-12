#pragma once
// TracksComponent.h - all the track rows: a header on the left of each row and
// a lane with regions on the right, plus the "+ Audio Track" button.
// It sits inside a Viewport (in MainComponent), so it scrolls up and down when
// there are more tracks than fit in the window.
//
// Row 0 is the Piano (MIDI) track. Rows 1, 2, 3... are audio tracks 0, 1, 2...
// (In code, the Piano track's number is TrackLayout::pianoTrack.)

#include <optional>
#include <juce_gui_basics/juce_gui_basics.h>
#include "Transport.h"
#include "TimelineView.h"
#include "AudioTrack.h"
#include "AudioRecorder.h"
#include "MidiTrack.h"
#include "TrackHeaderComponent.h"
#include "SongFile.h"

class TracksComponent : public juce::Component
{
public:
    TracksComponent (Transport& transportToUse, const TimelineView& viewToUse,
                     AudioTrackList& audioTracksToUse, AudioRecorder& recorderToUse,
                     MidiTrack& pianoTrackToUse, MidiRecorder& midiRecorderToUse);

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& event) override;
    void mouseDrag (const juce::MouseEvent& event) override;
    void mouseUp (const juce::MouseEvent& event) override;
    void mouseMove (const juce::MouseEvent& event) override;

    // Tracks
    void addAudioTrack();
    int getRecordTrackIndex() const { return recordTrackIndex; }
    void setRecordTrack (int trackIndex); // an audio track, or TrackLayout::pianoTrack
    int getRequiredHeight() const;
    TrackHeaderComponent& getPianoHeader()                 { return pianoHeader; }
    TrackHeaderComponent& getAudioHeader (int trackIndex)  { return audioHeaders[(size_t) trackIndex]; }

    // Editing (called by MainComponent's keyboard shortcuts)
    void splitAtPlayhead();      // Ctrl+T / S
    void deleteSelectedRegion(); // Delete / Backspace
    bool isDragging() const { return isDraggingRegion; } // the zoom holds still while you drag

    // Quantize (for the selected Piano region, if there is one)
    std::optional<MidiRegion> getSelectedMidiRegion() const;
    void setSelectedRegionQuantize (double grid, float strength); // undoable

    // Songs: read out every track, or replace them all (after New or Open).
    std::vector<SongState::Track> getSongTracks() const;
    void setSongTracks (const std::vector<SongState::Track>& tracks, const std::vector<MidiRegion>& pianoRegions);

    // Called whenever the song changes (an edit, a recording, undo, a volume...),
    // so MainComponent can show the "unsaved changes" dot.
    std::function<void()> onSongChanged;

    // Called when "+ Audio Track" sets up a track, so its effects can start fresh.
    std::function<void (int trackIndex)> onAudioTrackAdded;

    // Undo / redo
    void saveUndoState(); // call this just BEFORE making a change
    void undo();          // Ctrl+Z
    void redo();          // Ctrl+Y

private:
    // A snapshot of every track's regions: everything undo needs to put things back.
    // It's cheap: regions only point at clips (shared_ptr), so no audio is copied.
    struct Snapshot
    {
        int numTracks = 0;
        std::array<std::vector<AudioRegion>, AudioTrackList::maxTracks> regions;
        std::vector<MidiRegion> pianoRegions;
    };

    Snapshot takeSnapshot() const;
    void restoreSnapshot (const Snapshot& snapshot);
    void pushUndoSnapshot (Snapshot snapshot);
    void notifySongChanged() { if (onSongChanged) onSongChanged(); }
    void refreshTrackHeaders(); // show/hide headers to match the number of tracks

    std::vector<Snapshot> undoStack, redoStack;
    static constexpr size_t maxUndoSteps = 200;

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
    juce::Rectangle<float> getMidiRegionBounds (const MidiRegion& region) const;
    std::optional<RegionHit> findRegionAt (juce::Point<int> position) const;
    std::optional<MidiRegion> findMidiRegionAt (juce::Point<int> position) const;
    DragMode getDragModeAt (juce::Rectangle<float> regionBox, juce::Point<int> position) const;

    void dragAudioRegion (const juce::MouseEvent& event);
    void dragMidiRegion (const juce::MouseEvent& event);
    bool splitMidiRegionAtPlayhead (double playhead);

    void drawAudioRegion (juce::Graphics& g, int track, const AudioRegion& region);
    void drawRecordingRegion (juce::Graphics& g);
    void drawMidiRegion (juce::Graphics& g, const MidiRegion& region);
    void drawMidiRecording (juce::Graphics& g);
    void drawNotes (juce::Graphics& g, juce::Rectangle<float> box, const MidiRegion& region, juce::Colour colour);
    void updateLayout();

    Transport& transport;
    const TimelineView& view;
    AudioTrackList& audioTracks;
    AudioRecorder& recorder;
    MidiTrack& pianoTrack;
    MidiRecorder& midiRecorder;

    TrackHeaderComponent pianoHeader;
    std::array<TrackHeaderComponent, AudioTrackList::maxTracks> audioHeaders;
    juce::TextButton addTrackButton { "+ Audio Track" };
    int recordTrackIndex = 0;

    // Selecting and dragging regions
    int selectedRegionId = 0;            // 0 = none
    bool isDraggingRegion = false;
    int draggingTrack = 0;               // an audio track, or TrackLayout::pianoTrack
    int draggingRegionId = 0;
    DragMode dragMode = DragMode::none;
    AudioRegion regionBeforeDrag;        // the region as it was when the drag began
    MidiRegion midiRegionBeforeDrag;     // (the same, when dragging a Piano region)
    Snapshot snapshotBeforeDrag;         // saved to the undo history only if the drag changes something
    bool dragChangedSomething = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TracksComponent)
};
