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
#include "AudioImport.h"

class TracksComponent : public juce::Component,
                        public juce::FileDragAndDropTarget // audio files can be dropped onto the tracks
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

    // Dropping audio files from File Explorer.
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray& files, int x, int y) override { fileDragMove (files, x, y); }
    void fileDragMove (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    // Called with the dropped files, the track they go on (== number of tracks
    // means "a new track") and the beat they start at.
    std::function<void (juce::Array<juce::File> files, int trackIndex, double startBeat)> onFilesDropped;

    // Puts imported clips on the timeline as ONE undo step: the first on
    // `trackIndex`, the next on the track below, and so on (new tracks are added as needed).
    void addImportedClips (const std::vector<std::pair<juce::String, std::shared_ptr<const AudioClip>>>& clips,
                           int trackIndex, double startBeat);

    // Tracks
    void addAudioTrack();
    void deleteAudioTrack (int trackIndex); // undoable (right-click a track header)
    int getRecordTrackIndex() const { return recordTrackIndex; }
    void setRecordTrack (int trackIndex); // an audio track, or TrackLayout::pianoTrack
    int getRequiredHeight() const;
    TrackHeaderComponent& getPianoHeader()                 { return pianoHeader; }
    TrackHeaderComponent& getAudioHeader (int trackIndex)  { return audioHeaders[(size_t) trackIndex]; }

    // Editing (called by MainComponent's keyboard shortcuts)
    void splitAtPlayhead();      // Ctrl+T / S
    void deleteSelectedRegion(); // Delete / Backspace
    void copySelectedRegion();      // Ctrl+C
    void pasteAtPlayhead();         // Ctrl+V: onto the selected track (Piano regions: onto the Piano)
    void duplicateSelectedRegion(); // Ctrl+D: a copy straight after the original
    bool isDragging() const { return isDraggingRegion; } // the zoom holds still while you drag

    // Quantize (for the selected Piano region, if there is one)
    std::optional<MidiRegion> getSelectedMidiRegion() const;
    void setSelectedRegionQuantize (double grid, float strength); // undoable

    // Songs: read out every track, or replace them all (after New or Open).
    // (Also the Piano's regions, mute and solo.)
    std::vector<SongState::Track> getSongTracks() const;
    void setSongTracks (const SongState& song);

    // Called whenever the song changes (an edit, a recording, undo, a volume...),
    // so MainComponent can show the "unsaved changes" dot.
    std::function<void()> onSongChanged;

    // Called when tracks are added, deleted or moved (so the Smart Controls can follow).
    std::function<void()> onTracksRearranged;

    // Undo / redo
    void saveUndoState(); // call this just BEFORE making a change
    void undo();          // Ctrl+Z
    void redo();          // Ctrl+Y

private:
    // A snapshot of every track: everything undo needs to put things back.
    // It's cheap: regions only point at clips (shared_ptr), so no audio is copied.
    struct TrackState
    {
        int id = 0;
        juce::String name;
        float volume = 1.0f;
        bool muted = false, soloed = false;
        TrackEffects::KnobValues knobs = TrackEffects::getDefaults();
        std::vector<AudioRegion> regions;
    };

    struct Snapshot
    {
        std::vector<TrackState> tracks;
        std::vector<MidiRegion> pianoRegions;
    };

    TrackState getTrackState (int trackIndex) const;
    void setTrackState (int trackIndex, const TrackState& state); // also updates the header
    void setAllTracks (const std::vector<TrackState>& tracks);
    juce::String makeNewTrackName() const; // "Audio 3", or whichever number is free

    Snapshot takeSnapshot() const;
    void restoreSnapshot (const Snapshot& snapshot);
    void pushUndoSnapshot (Snapshot snapshot);
    void notifySongChanged() { if (onSongChanged) onSongChanged(); }
    void refreshTrackHeaders(); // show/hide headers to match the number of tracks

    std::vector<Snapshot> undoStack, redoStack;
    static constexpr size_t maxUndoSteps = 200;

    // What a mouse drag on a region is doing.
    enum class DragMode { none, move, trimStart, trimEnd, loop }; // loop = the top-right corner: repeat the region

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
    int nextTrackId = 1;

    // The copied region (only one kind at a time). Copies share the audio/notes, so copying is instant.
    std::optional<AudioRegion> copiedAudioRegion;
    std::optional<MidiRegion> copiedMidiRegion;
    void placeCopy (int track, double startBeat); // puts the copied region down (one undo step)

    // Where a file being dragged over would land (shown as a highlight).
    struct DropTarget { int track = -1; double beat = 0.0; };
    std::optional<DropTarget> getDropTarget (int x, int y) const;
    std::optional<DropTarget> dropHighlight;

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

    // Loop-dragging: where the repeats would end (shown as outlines until you let go).
    std::optional<double> loopEndBeat;
    double getDraggedRegionLengthInBeats() const;
    double getDraggedRegionEndBeat() const;
    void placeLoopRepeats();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TracksComponent)
};
