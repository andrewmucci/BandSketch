#include "PianoRollComponent.h"

namespace
{
    const juce::Colour backgroundColour { 0xff1e1f22 };
    const juce::Colour blackKeyRowColour { 0xff191a1c };
    const juce::Colour noteColour { 0xff5c9ded }; // the instrument tracks' blue

    bool isBlackKey (int noteNumber)
    {
        switch (noteNumber % 12)
        {
            case 1: case 3: case 6: case 8: case 10: return true;
            default: return false;
        }
    }
}

PianoRollComponent::PianoRollComponent (Transport& transportToUse) : transport (transportToUse)
{
    addAndMakeVisible (closeButton);
    closeButton.setTooltip ("Close the Piano Roll");
    closeButton.onClick = [this] { if (onCloseClicked) onCloseClicked(); };
    setWantsKeyboardFocus (true); // for the Delete key
}

void PianoRollComponent::showRegion (MidiTrack& track, int regionId, const juce::String& name)
{
    midiTrack = &track;
    shownRegionId = regionId;
    trackName = name;
    selectedNote.reset();

    if (const auto region = findRegion())
    {
        // Fit the whole region, with a little room either side.
        viewStartBeat = region->startBeat;
        viewLengthBeats = juce::jmax (1.0, region->length);
        scrollToNotes (*region);
    }
    repaint();
}

void PianoRollComponent::close()
{
    previewKey (-1, 0);
    selectedNote.reset();
    midiTrack = nullptr;
    shownRegionId = 0;
}

std::optional<MidiRegion> PianoRollComponent::findRegion() const
{
    if (midiTrack == nullptr)
        return {};

    for (const auto& region : midiTrack->getRegions())
        if (region.id == shownRegionId)
            return region;

    return {}; // it's been deleted (or the track has)
}

void PianoRollComponent::scrollToNotes (const MidiRegion& region)
{
    // Centre the view on the notes you played (ignoring the pedal).
    int lowest = 127, highest = 0;
    for (const auto& note : *region.notes)
        if (! note.isPedal())
        {
            lowest = juce::jmin (lowest, note.noteNumber);
            highest = juce::jmax (highest, note.noteNumber);
        }

    const int middle = lowest <= highest ? (lowest + highest) / 2 : 60;
    const int rowsShown = juce::jmax (1, getGridArea().getHeight() / rowHeight);
    topKey = juce::jlimit (rowsShown - 1, 127, middle + rowsShown / 2);
}

juce::Rectangle<int> PianoRollComponent::getGridArea() const
{
    return getLocalBounds().withTrimmedTop (headerHeight).withTrimmedLeft (keyboardWidth);
}

int PianoRollComponent::lowestKeyShown() const
{
    return topKey - getGridArea().getHeight() / rowHeight;
}

float PianoRollComponent::keyToY (int noteNumber) const
{
    return (float) (getGridArea().getY() + (topKey - noteNumber) * rowHeight);
}

float PianoRollComponent::beatToX (double beat) const
{
    const auto grid = getGridArea();
    return (float) (grid.getX() + (beat - viewStartBeat) / viewLengthBeats * grid.getWidth());
}

void PianoRollComponent::resized()
{
    closeButton.setBounds (getWidth() - 30, 3, 26, headerHeight - 6);
}

void PianoRollComponent::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    // Scroll up and down the keyboard.
    const int rowsShown = juce::jmax (1, getGridArea().getHeight() / rowHeight);
    const int step = wheel.deltaY > 0 ? 3 : wheel.deltaY < 0 ? -3 : 0;
    topKey = juce::jlimit (rowsShown - 1, 127, topKey + step);
    repaint();
}

void PianoRollComponent::paint (juce::Graphics& g)
{
    g.fillAll (backgroundColour);
    const auto region = findRegion();

    // --- Title bar ---
    auto header = getLocalBounds().removeFromTop (headerHeight);
    g.setColour (juce::Colour (0xff2b2d31));
    g.fillRect (header);
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawText ("Piano Roll" + (region ? "  -  " + region->name + "  (" + trackName + ")" : juce::String()),
                header.withTrimmedLeft (10).withTrimmedRight (40), juce::Justification::centredLeft);

    if (! region)
    {
        g.setColour (juce::Colours::grey);
        g.setFont (juce::FontOptions (15.0f));
        g.drawText ("This region was deleted. Double-click a MIDI region to edit it.",
                    getLocalBounds().withTrimmedTop (headerHeight), juce::Justification::centred);
        return;
    }

    const auto grid = getGridArea();
    const int bottomKey = juce::jmax (0, lowestKeyShown());

    // --- Rows: one per key (black keys' rows a bit darker, a line under every B) ---
    for (int key = bottomKey; key <= topKey; ++key)
    {
        const float y = keyToY (key);
        if (isBlackKey (key))
        {
            g.setColour (blackKeyRowColour);
            g.fillRect ((float) grid.getX(), y, (float) grid.getWidth(), (float) rowHeight);
        }
        if (key % 12 == 0) // C: a stronger line between octaves
        {
            g.setColour (juce::Colour (0xff3a3c40));
            g.drawHorizontalLine ((int) (y + rowHeight), (float) grid.getX(), (float) grid.getRight());
        }
    }

    // --- Columns: bars (bright), beats (dim), 1/16 notes (faint) ---
    const double beatsPerBar = transport.getQuarterNotesPerBar();
    const double pixelsPerBeat = grid.getWidth() / viewLengthBeats;
    const double step = pixelsPerBeat > 60.0 ? 0.25 : 1.0; // show 1/16s only when zoomed in enough
    for (double beat = std::floor (viewStartBeat / step) * step; beat <= viewStartBeat + viewLengthBeats; beat += step)
    {
        const float x = beatToX (beat);
        if (x < grid.getX())
            continue;

        const bool isBar = std::abs (std::remainder (beat, beatsPerBar)) < 0.001;
        const bool isBeat = std::abs (std::remainder (beat, 1.0)) < 0.001;
        g.setColour (isBar ? juce::Colour (0xff55585e) : isBeat ? juce::Colour (0xff35373b) : juce::Colour (0xff27292c));
        g.drawVerticalLine ((int) x, (float) grid.getY(), (float) grid.getBottom());

        if (isBar) // bar number, at the top
        {
            g.setColour (juce::Colours::grey);
            g.setFont (juce::FontOptions (11.0f));
            g.drawText (juce::String ((int) std::round (beat / beatsPerBar) + 1), (int) x + 3, grid.getY(), 30, 14,
                        juce::Justification::centredLeft);
        }
    }

    // --- The region's edges (notes outside them don't play) ---
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    const float regionLeft = beatToX (region->startBeat), regionRight = beatToX (region->getEndBeat());
    if (regionLeft > grid.getX())
        g.fillRect ((float) grid.getX(), (float) grid.getY(), regionLeft - grid.getX(), (float) grid.getHeight());
    if (regionRight < grid.getRight())
        g.fillRect (regionRight, (float) grid.getY(), grid.getRight() - regionRight, (float) grid.getHeight());

    // --- The notes ---
    {
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (grid);

        for (const auto& note : *region->notes)
        {
            if (note.isPedal() || note.startBeat < region->contentOffset
                || note.noteNumber < bottomKey || note.noteNumber > topKey)
                continue;

            if (region->getNoteStart (note) >= region->getEndBeat())
                continue;

            const auto box = getNoteBounds (*region, note);
            const bool selected = isSelected (note);

            // Brighter = played harder. The selected note is drawn in orange.
            const float brightness = 0.45f + 0.55f * (float) note.velocity / 127.0f;
            g.setColour ((selected ? juce::Colour (0xfff0a030) : noteColour).withMultipliedBrightness (brightness));
            g.fillRoundedRectangle (box, 2.0f);
            g.setColour (selected ? juce::Colours::white : juce::Colours::white.withAlpha (0.5f));
            g.drawRoundedRectangle (box, 2.0f, selected ? 1.5f : 1.0f);
        }

        // --- The playhead ---
        const float playheadX = beatToX (transport.currentPosition.load());
        if (playheadX >= grid.getX() && playheadX <= grid.getRight())
        {
            g.setColour (juce::Colours::red);
            g.drawVerticalLine ((int) playheadX, (float) grid.getY(), (float) grid.getBottom());
        }
    }

    // --- The keyboard down the left ---
    const auto keyboard = getLocalBounds().withTrimmedTop (headerHeight).removeFromLeft (keyboardWidth);
    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (keyboard);
    g.setColour (juce::Colour (0xffe8e8e8)); // white behind the black keys
    g.fillRect (keyboard);
    for (int key = bottomKey; key <= topKey; ++key)
    {
        const juce::Rectangle<float> keyBox ((float) keyboard.getX(), keyToY (key), (float) keyboardWidth, (float) rowHeight);
        if (isBlackKey (key))
        {
            g.setColour (juce::Colour (0xff202020));
            g.fillRect (keyBox.withWidth (keyboardWidth * 0.6f));
        }
        else
        {
            g.setColour (juce::Colour (0xffe8e8e8));
            g.fillRect (keyBox);
            g.setColour (juce::Colour (0xff999999));
            g.drawHorizontalLine ((int) keyBox.getBottom(), keyBox.getX(), keyBox.getRight());
        }

        if (key % 12 == 0) // label every C: "C3" = middle C (60), like GarageBand
        {
            g.setColour (juce::Colours::black);
            g.setFont (juce::FontOptions (10.0f));
            g.drawText ("C" + juce::String (key / 12 - 2), keyBox.withTrimmedRight (3), juce::Justification::centredRight);
        }
    }
}

//==============================================================================
// Editing

int PianoRollComponent::yToKey (float y) const
{
    return topKey - (int) std::floor ((y - (float) getGridArea().getY()) / (float) rowHeight);
}

double PianoRollComponent::xToBeat (float x) const
{
    const auto grid = getGridArea();
    return viewStartBeat + (x - (float) grid.getX()) / (float) grid.getWidth() * viewLengthBeats;
}

double PianoRollComponent::getGridStep (const MidiRegion& region)
{
    // If the region is quantized, edits snap to its grid (so they stay put when
    // quantize is applied on top). Otherwise to 1/16 notes.
    return region.quantizeGrid > 0.0 ? region.quantizeGrid : 0.25;
}

juce::Rectangle<float> PianoRollComponent::getNoteBounds (const MidiRegion& region, const MidiNote& note) const
{
    const double start = region.getNoteStart (note); // where it plays (after quantize)
    const double end = juce::jmin (start + note.lengthInBeats, region.getEndBeat()); // never past the region's end
    return { beatToX (start), keyToY (note.noteNumber) + 1.0f,
             juce::jmax (4.0f, beatToX (end) - beatToX (start) - 1.0f), (float) rowHeight - 2.0f };
}

std::optional<MidiNote> PianoRollComponent::findNoteAt (const MidiRegion& region, juce::Point<float> position) const
{
    // Search backwards, so overlapping notes pick the one drawn on top.
    for (auto it = region.notes->rbegin(); it != region.notes->rend(); ++it)
        if (! it->isPedal() && it->startBeat >= region.contentOffset
            && getNoteBounds (region, *it).expanded (0.0f, 1.0f).contains (position))
            return *it;

    return {};
}

static bool sameNote (const MidiNote& a, const MidiNote& b)
{
    return a.noteNumber == b.noteNumber && a.velocity == b.velocity
        && a.startBeat == b.startBeat && a.lengthInBeats == b.lengthInBeats;
}

bool PianoRollComponent::isSelected (const MidiNote& note) const
{
    return selectedNote.has_value() && sameNote (*selectedNote, note);
}

void PianoRollComponent::replaceNotes (const MidiRegion& region, MidiNotes newNotes, std::optional<MidiNote> newSelection)
{
    std::stable_sort (newNotes.begin(), newNotes.end(),
                      [] (const MidiNote& a, const MidiNote& b) { return a.startBeat < b.startBeat; });

    // A new list of notes in a copy of the region, swapped in. (Other copies of
    // this region, from copy/paste or loop-dragging, keep their own notes.)
    auto regions = midiTrack->getRegions();
    for (auto& r : regions)
        if (r.id == region.id)
            r.notes = std::make_shared<const MidiNotes> (std::move (newNotes));

    midiTrack->setRegions (std::move (regions));
    selectedNote = newSelection;

    if (onEdited)
        onEdited();
    repaint();
}

void PianoRollComponent::previewKey (int noteNumber, int velocity)
{
    if (! onPreviewNote)
        return;

    if (soundingKey >= 0) // let go of the last one first
        onPreviewNote (soundingKey, 0);

    soundingKey = velocity > 0 ? noteNumber : -1;
    if (velocity > 0)
        onPreviewNote (noteNumber, velocity);
}

void PianoRollComponent::mouseMove (const juce::MouseEvent& event)
{
    // Show a "resize" arrow over the right end of a note.
    auto shape = juce::MouseCursor::NormalCursor;
    if (const auto region = findRegion())
        if (const auto note = findNoteAt (*region, event.position))
            shape = event.position.x > getNoteBounds (*region, *note).getRight() - 6.0f
                         ? juce::MouseCursor::LeftRightResizeCursor
                         : juce::MouseCursor::DraggingHandCursor;
    setMouseCursor (shape);
}

void PianoRollComponent::mouseDown (const juce::MouseEvent& event)
{
    grabKeyboardFocus();
    dragMode = DragMode::none;
    undoSaved = false;

    const auto region = findRegion();
    if (! region || ! getGridArea().contains (event.getPosition()))
        return;

    if (const auto note = findNoteAt (*region, event.position))
    {
        selectedNote = note;
        noteBeforeDrag = *note;
        dragNoteStart = region->getNoteStart (*note);
        dragMode = event.position.x > getNoteBounds (*region, *note).getRight() - 6.0f ? DragMode::resize : DragMode::move;
        previewKey (note->noteNumber, note->velocity);
    }
    else
    {
        selectedNote.reset(); // clicked empty space
    }
    repaint();
}

void PianoRollComponent::mouseDrag (const juce::MouseEvent& event)
{
    const auto region = findRegion();
    if (dragMode == DragMode::none || ! region || ! selectedNote || event.mouseWasClicked())
        return;

    const double step = getGridStep (*region);
    const double deltaBeats = xToBeat (event.position.x) - xToBeat (event.mouseDownPosition.x);
    MidiNote moved = noteBeforeDrag;

    if (dragMode == DragMode::move)
    {
        // Time: snap to the grid, and stay inside the region.
        const double latestStart = juce::jmax (region->startBeat, region->getEndBeat() - step);
        const double newStart = juce::jlimit (region->startBeat, latestStart,
                                              std::round ((dragNoteStart + deltaBeats) / step) * step);
        moved.startBeat = newStart - region->startBeat + region->contentOffset; // (notes are stored relative to the region)

        // Pitch: one key per row.
        const int keyDelta = yToKey (event.position.y) - yToKey (event.mouseDownPosition.y);
        moved.noteNumber = juce::jlimit (0, 127, noteBeforeDrag.noteNumber + keyDelta);
    }
    else
    {
        // Length: the end snaps to the grid; at least one grid step long.
        const double newEnd = std::round ((dragNoteStart + noteBeforeDrag.lengthInBeats + deltaBeats) / step) * step;
        moved.lengthInBeats = juce::jmax (step, newEnd - dragNoteStart);
        // (Keep the start where you hear it, in case the region is quantized.)
        moved.startBeat = dragNoteStart - region->startBeat + region->contentOffset;
    }

    if (sameNote (moved, *selectedNote))
        return; // nothing changed since the last drag event

    if (! undoSaved && onBeforeEdit)
    {
        onBeforeEdit(); // one undo step for the whole drag
        undoSaved = true;
    }

    // Swap the old version of the note for the moved one.
    MidiNotes notes = *region->notes;
    for (auto& note : notes)
        if (sameNote (note, *selectedNote))
        {
            note = moved;
            break;
        }

    if (moved.noteNumber != selectedNote->noteNumber)
        previewKey (moved.noteNumber, moved.velocity); // hear the new pitch

    replaceNotes (*region, std::move (notes), moved);
}

void PianoRollComponent::mouseUp (const juce::MouseEvent&)
{
    dragMode = DragMode::none;
    previewKey (-1, 0); // let go of the preview
}

void PianoRollComponent::mouseDoubleClick (const juce::MouseEvent& event)
{
    const auto region = findRegion();
    if (! region || ! getGridArea().contains (event.getPosition()) || findNoteAt (*region, event.position))
        return;

    // Add a note: one grid step long, in the square you clicked (inside the region).
    const double step = getGridStep (*region);
    const double beat = std::floor (xToBeat (event.position.x) / step) * step;
    if (beat < region->startBeat || beat >= region->getEndBeat())
        return;

    MidiNote note;
    note.noteNumber = juce::jlimit (0, 127, yToKey (event.position.y));
    note.velocity = 100;
    note.startBeat = beat - region->startBeat + region->contentOffset;
    note.lengthInBeats = step;

    if (onBeforeEdit)
        onBeforeEdit();

    MidiNotes notes = *region->notes;
    notes.push_back (note);
    replaceNotes (*region, std::move (notes), note);

    previewKey (note.noteNumber, note.velocity);
    juce::Timer::callAfterDelay (250, [safe = juce::Component::SafePointer<PianoRollComponent> (this)]
    {
        if (safe != nullptr)
            safe->previewKey (-1, 0);
    });
}

bool PianoRollComponent::keyPressed (const juce::KeyPress& key)
{
    if (key != juce::KeyPress::deleteKey && key != juce::KeyPress::backspaceKey)
        return false; // not ours: let the main window have it (Space, Ctrl+Z, ...)

    const auto region = findRegion();
    if (region && selectedNote)
    {
        if (onBeforeEdit)
            onBeforeEdit();

        MidiNotes notes = *region->notes;
        for (auto it = notes.begin(); it != notes.end(); ++it)
            if (sameNote (*it, *selectedNote))
            {
                notes.erase (it);
                break;
            }

        replaceNotes (*region, std::move (notes), std::nullopt);
    }
    return true; // (even with nothing selected: don't delete the whole region by accident)
}
