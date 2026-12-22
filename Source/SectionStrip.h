#pragma once
// SectionStrip.h - the song's named parts, in a coloured strip above the ruler:
//
//   Song sections   [Intro][  Verse 1  ][  Chorus  ][  Verse 2  ][  Chorus  ] [+]
//
//  - click a part: select it on every track (and move the playhead there)
//  - drag it: move the whole part, on every track. Drag an edge: change how long it is
//  - right-click: copy, loop, rename or delete it. Double-click: rename
//  - + (or a click on an empty spot): add a part
//
// The strip only shows once a song has sections. Until then there's just a small
// "+ Sections" button next to "All tracks".

#include <juce_gui_basics/juce_gui_basics.h>
#include "TracksComponent.h"

class SectionStrip : public juce::Component,
                     public juce::SettableTooltipClient
{
public:
    static constexpr int preferredHeight = 28;

    SectionStrip (Transport& transportToUse, const TimelineView& viewToUse, TracksComponent& tracksToUse);

    // Asks what kind of part to add, after the last one (or at `start`, if that's given).
    void showAddMenu (juce::Rectangle<int> screenArea, std::optional<double> start = {});

    void refresh(); // redraws if something changed: call it regularly

    std::function<void (double beat)> onMovePlayhead;
    std::function<void()> onCycleChanged;
    std::function<void()> onSectionsChanged; // e.g. the first one was added: the strip needs room now

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& event) override;
    void mouseDrag (const juce::MouseEvent& event) override;
    void mouseUp (const juce::MouseEvent& event) override;
    void mouseDoubleClick (const juce::MouseEvent& event) override;
    void mouseMove (const juce::MouseEvent& event) override;
    void mouseExit (const juce::MouseEvent& event) override;

    static juce::Colour getColour (const juce::String& name); // verses are blue, choruses gold...

private:
    enum class Drag { none, press, move, start, end, empty };
    struct Hit { Drag drag = Drag::none; int id = 0; };
    Hit getHitAt (juce::Point<int> position) const;

    float beatToX (double beat) const { return (float) TrackLayout::laneLeft + view.beatToX (beat); }
    double xToBeat (float x) const    { return view.xToBeat (x - (float) TrackLayout::laneLeft); }
    juce::Rectangle<float> getBox (const SongSection& section) const;
    juce::Rectangle<int> getAddButton() const;
    double snap (const juce::MouseEvent& event) const; // the beat under the mouse, on the grid (Alt: exactly there)
    void showSectionMenu (int id, juce::Point<int> position);
    void add (const juce::String& name, double start);
    void startRenaming (int id);
    void finishRenaming (bool keepNewName);
    void changed();

    Transport& transport;
    const TimelineView& view;
    TracksComponent& tracks;

    Hit pressed;
    double pressedBeat = 0.0;
    SongSections::List listBeforeDrag;
    bool dragSavedUndo = false;
    float dragX = 0.0f;
    std::optional<double> dropTarget;
    int hoverId = 0;
    bool hoverOnAdd = false;

    juce::TextEditor nameEditor;
    int renamingId = 0;
    size_t drawnState = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SectionStrip)
};
