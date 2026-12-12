#pragma once
// PianoRollComponent.h - the Piano Roll: a close-up of one MIDI region.
//
//   Left:   a piano keyboard, standing on its side (low notes at the bottom).
//   Right:  a grid. Each row is one key, each column is time (bars and beats).
//           Every note you played is a bar: where it starts, how long you held
//           it, and how hard you hit it (brighter = harder).
//
// Part 1 just SHOWS the notes (and the playhead). Editing comes in part 2.
//
// It doesn't keep its own copy of the notes: every time it draws, it asks the
// track for the region (by its id). So undo, quantize, moving the region, etc.
// all show up here straight away, and if the region is deleted we notice.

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

    std::function<void()> onCloseClicked;

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseWheelMove (const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;

private:
    static constexpr int keyboardWidth = 60;
    static constexpr int headerHeight = 26; // the title bar: "Take 3 - Piano"  [x]
    static constexpr int rowHeight = 12;    // the height of one key's row

    std::optional<MidiRegion> findRegion() const;
    juce::Rectangle<int> getGridArea() const;

    int lowestKeyShown() const;             // the key at the bottom edge of the grid
    float keyToY (int noteNumber) const;    // the top of that key's row
    float beatToX (double beat) const;      // beat on the song timeline -> x in the grid
    void scrollToNotes (const MidiRegion& region);

    Transport& transport;
    MidiTrack* midiTrack = nullptr;
    int shownRegionId = 0;
    juce::String trackName;

    double viewStartBeat = 0.0, viewLengthBeats = 4.0; // what's visible left to right
    int topKey = 84;                                    // the key at the top edge of the grid

    juce::TextButton closeButton { "x" };
};
