#pragma once
// PianoRollComponent.h - the Piano Roll: a close-up of one MIDI region.
//
//   Left:   a piano keyboard, standing on its side (low notes at the bottom).
//   Right:  a grid. Each row is one key, each column is time (bars and beats).
//           Every note you played is a bar: where it starts, how long you held
//           it, and how hard you hit it (brighter = harder).
//
// Editing:
//   click a note             select it (and hear it)
//   Ctrl+click a note        add it to (or take it out of) the selection
//   drag on empty grid       draw a box: selects the notes it touches
//   Ctrl+A                   select every note
//   drag a note              move the selected notes in time (snaps to the grid) or pitch
//   drag a note's right end  make the selected notes longer or shorter
//   double-click empty grid  add a note
//   Up / Down arrow          move the selected notes up or down a semitone
//   Shift + Up / Down        ...an octave
//   Delete                   remove the selected notes
//   Ctrl+C / Ctrl+X / Ctrl+V copy / cut / paste notes (pasted at the playhead)
//   Velocity slider          how hard the selected notes are played
//   ruler (along the top)    click or drag to move the playhead
//   Ctrl+wheel / Shift+wheel zoom in and out / scroll left and right
//
// Hovering or dragging a note shows a label: its key, where it is, how long.
//
// It doesn't keep its own copy of the notes: every time it draws, it asks the
// track for the region (by its id). So undo, quantize, moving the region, etc.
// all show up here straight away, and if the region is deleted we notice.
// An edit makes a NEW list of notes and swaps it into the region, the same
// way recording does, so the audio thread is never disturbed.

#include <optional>
#include <juce_gui_basics/juce_gui_basics.h>
#include "MidiTrack.h"
#include "Transport.h"

class PianoRollComponent : public juce::Component
{
public:
    explicit PianoRollComponent (Transport& transportToUse);

    // Show this region (of this track). The view zooms to fit the region and
    // scrolls up/down to where its notes are.
    void showRegion (MidiTrack& track, int regionId, const juce::String& trackName);
    void close();
    bool isShowingRegion() const { return midiTrack != nullptr; }
    MidiTrack* getShownTrack() const { return midiTrack; }
    int getShownRegionId() const { return shownRegionId; }
    const juce::String& getTrackName() const { return trackName; }

    std::function<void()> onCloseClicked;
    std::function<void()> onSwitchToStepSequencer;
    std::function<void()> onBeforeEdit; // about to change the notes (save an undo step)
    std::function<void()> onEdited;     // the notes changed (the song needs saving)
    std::function<void (int noteNumber, int velocity)> onPreviewNote; // play a key so you hear it (velocity 0 = let go)

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseWheelMove (const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;
    void mouseDown (const juce::MouseEvent& event) override;
    void mouseDrag (const juce::MouseEvent& event) override;
    void mouseUp (const juce::MouseEvent& event) override;
    void mouseMove (const juce::MouseEvent& event) override;
    void mouseDoubleClick (const juce::MouseEvent& event) override;
    void mouseExit (const juce::MouseEvent& event) override;
    bool keyPressed (const juce::KeyPress& key) override;

private:
    static constexpr int keyboardWidth = 60;
    static constexpr int headerHeight = 30; // the title bar: "Take 3 - Piano"   Velocity [----o--]  [x]
    static constexpr int rulerHeight = 22;  // bar numbers (click to move the playhead)
    static constexpr int rowHeight = 12;    // the height of one key's row

    std::optional<MidiRegion> findRegion() const;
    juce::Rectangle<int> getGridArea() const;

    int lowestKeyShown() const;             // the key at the bottom edge of the grid
    float keyToY (int noteNumber) const;    // the top of that key's row
    int yToKey (float y) const;
    float beatToX (double beat) const;      // beat on the song timeline -> x in the grid
    double xToBeat (float x) const;
    void scrollToNotes (const MidiRegion& region);

    // --- Editing ---
    static double getGridStep (const MidiRegion& region); // what notes snap to: the region's quantize, or 1/16
    juce::Rectangle<float> getNoteBounds (const MidiRegion& region, const MidiNote& note) const;
    std::optional<MidiNote> findNoteAt (const MidiRegion& region, juce::Point<float> position) const;
    bool isSelected (const MidiNote& note) const;
    juce::String describeNote (const MidiRegion& region, const MidiNote& note) const; // "D5   Bar 5.2.1   Length 1/16"
    void selectNotesInBox (const MidiRegion& region, juce::Rectangle<float> box, bool addToSelection);

    // Puts `newNotes` into the region (sorted), and selects `newSelection`.
    void replaceNotes (const MidiRegion& region, MidiNotes newNotes, std::vector<MidiNote> newSelection);
    void previewKey (int noteNumber, int velocity);
    void transposeSelection (int semitones); // the Up/Down arrow keys

    void selectionChanged();               // updates the velocity slider
    void setSelectedVelocity (int velocity);
    void copySelection();
    void pasteNotes();
    void deleteSelection();
    void movePlayheadTo (float x);

    Transport& transport;
    MidiTrack* midiTrack = nullptr;
    int shownRegionId = 0;
    juce::String trackName;

    double viewStartBeat = 0.0, viewLengthBeats = 4.0; // what's visible left to right
    int topKey = 84;                                    // the key at the top edge of the grid

    std::vector<MidiNote> selectedNotes; // the notes as they're stored in the region

    enum class DragMode { none, move, resize, box, ruler };
    DragMode dragMode = DragMode::none;

    // When a drag starts we remember the region's notes, which of them are
    // selected, and where each played. Every drag step starts again from these,
    // so nothing drifts.
    MidiNotes notesBeforeDrag;
    std::vector<size_t> draggedIndexes;   // (into notesBeforeDrag)
    std::vector<double> draggedStarts;    // where each played on the timeline
    size_t clickedIndex = 0;              // the note you grabbed (the others follow it)
    std::vector<MidiNote> selectionBeforeBox;
    juce::Rectangle<float> selectionBox;
    bool undoSaved = false;               // (one undo step per drag)

    std::optional<MidiNote> labelNote;    // the note the label describes (hovered or dragged)
    juce::Point<float> labelPosition;
    int soundingKey = -1;             // the key we're previewing (-1 = none)

    juce::TextButton closeButton { "x" };
    juce::TextButton stepSequencerButton { "Step Sequencer" };
    juce::Label velocityLabel { {}, "Velocity" };
    juce::Slider velocitySlider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    bool velocityUndoSaved = false;

    // Copied notes: start times counted from the first one. (Kept for the whole
    // session, so you can copy from one region and paste into another.)
    static inline MidiNotes copiedNotes;
};
