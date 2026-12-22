#pragma once
// StepSequencerComponent.h - the Step Sequencer: build a drum pattern by
// clicking squares instead of playing it.
//
//   Rows    = drum sounds (hats at the top, kick at the bottom), using the same
//             keys as the 808 Drum Machine (C1 kick, D1 snare, ...).
//   Columns = 1/16 notes ("steps"): 16 per bar of 4/4.
//
//   click a square         turn that step on or off
//   right-click a square   change how hard it hits: normal -> accent -> soft
//   drag across squares    paint (or erase) several in one go
//   Bars menu              make the pattern 1, 2 or 4 bars long
//
// Like the Piano Roll, it edits the notes of one MIDI region (so the pattern
// is an ordinary region: you can move it, loop-drag it, open it in the Piano
// Roll, and it saves with the song).

#include <optional>
#include <juce_gui_basics/juce_gui_basics.h>
#include "DrumPictures.h"
#include "MidiTrack.h"
#include "Transport.h"

class StepSequencerComponent : public juce::Component
{
public:
    explicit StepSequencerComponent (Transport& transportToUse);

    void showRegion (MidiTrack& track, int regionId, const juce::String& trackName);
    void close();
    MidiTrack* getShownTrack() const { return midiTrack; }
    int getShownRegionId() const { return shownRegionId; }
    const juce::String& getTrackName() const { return trackName; }

    // The recorded Acoustic Kit has a second snare where the electronic kits have a clap.
    void setAcousticKit (bool isAcoustic) { acousticKit = isAcoustic; }

    std::function<void()> onCloseClicked;
    std::function<void()> onSwitchToPianoRoll;
    std::function<void()> onBeforeEdit; // about to change the notes (save an undo step)
    std::function<void()> onEdited;     // the notes changed
    std::function<void (int noteNumber, int velocity)> onPreviewNote; // velocity 0 = let go

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& event) override;
    void mouseDrag (const juce::MouseEvent& event) override;
    void mouseUp (const juce::MouseEvent& event) override;

    static constexpr double stepLength = 0.25; // a 1/16 note, in beats

private:
    struct Row { const char* name; int noteNumber; DrumPicture picture; };
    static const std::array<Row, 11> rows;

    static constexpr int headerHeight = 30;
    static constexpr int nameWidth = 140; // the drum names down the left

    std::optional<MidiRegion> findRegion() const;
    juce::Rectangle<int> getGridArea() const;
    int getNumSteps (const MidiRegion& region) const;
    juce::Rectangle<float> getCellBounds (int row, int step, int numSteps) const;
    std::optional<std::pair<int, int>> findCellAt (juce::Point<float> position, int numSteps) const; // row, step

    // The note on this row that starts in this step (where it plays), if any.
    std::optional<MidiNote> findNoteInStep (const MidiRegion& region, int row, int step) const;
    void setStep (const MidiRegion& region, int row, int step, int velocity); // velocity 0 = off
    void setNumberOfBars (int bars);
    void previewDrum (int noteNumber, int velocity);

    Transport& transport;
    MidiTrack* midiTrack = nullptr;
    int shownRegionId = 0;
    juce::String trackName;
    bool acousticKit = false;

    // Painting: the first click decides whether the drag turns steps on or off.
    bool paintingOn = true;
    bool isPainting = false;
    std::optional<std::pair<int, int>> lastPaintedCell;

    juce::TextButton closeButton { "x" };
    juce::TextButton pianoRollButton { "Piano Roll" };
    juce::ComboBox barsMenu;
};
