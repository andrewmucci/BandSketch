#include "PianoRollComponent.h"
#include "Theme.h"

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
    addAndMakeVisible (stepSequencerButton);
    stepSequencerButton.setTooltip ("Edit this region as a drum pattern on a grid of steps");
    stepSequencerButton.setWantsKeyboardFocus (false);
    stepSequencerButton.onClick = [this] { if (onSwitchToStepSequencer) onSwitchToStepSequencer(); };
    setWantsKeyboardFocus (true); // for the Delete key

    // Velocity: how hard the selected notes are played (1-127).
    addAndMakeVisible (velocityLabel);
    velocityLabel.setFont (juce::FontOptions (Theme::textBody));
    velocityLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    velocityLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (velocitySlider);
    velocitySlider.setRange (1.0, 127.0, 1.0);
    velocitySlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 40, 20);
    velocitySlider.setTooltip ("How hard the selected notes are played (select notes first)");
    velocitySlider.setWantsKeyboardFocus (false);
    velocitySlider.onDragStart = [this] { velocityUndoSaved = false; };
    velocitySlider.onValueChange = [this] { setSelectedVelocity ((int) velocitySlider.getValue()); };
    velocitySlider.setEnabled (false);
}

void PianoRollComponent::showRegion (MidiTrack& track, int regionId, const juce::String& name)
{
    previewKey (-1, 0); // let go of any preview on the last track
    midiTrack = &track;
    shownRegionId = regionId;
    trackName = name;
    selectedNotes.clear();
    labelNote.reset();
    selectionChanged();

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
    selectedNotes.clear();
    labelNote.reset();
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
    return getLocalBounds().withTrimmedTop (headerHeight + rulerHeight).withTrimmedLeft (keyboardWidth);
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
    closeButton.setBounds (getWidth() - 30, 4, 26, headerHeight - 8);
    velocitySlider.setBounds (getWidth() - 40 - 220, 4, 220, headerHeight - 8);
    velocityLabel.setBounds (velocitySlider.getX() - 70, 4, 66, headerHeight - 8);
    stepSequencerButton.setBounds (velocityLabel.getX() - 130, 4, 120, headerHeight - 8);
}

void PianoRollComponent::mouseWheelMove (const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
    const auto grid = getGridArea();

    if (event.mods.isCommandDown()) // Ctrl+wheel: zoom in/out, keeping the beat under the mouse in place
    {
        const double anchor = xToBeat (event.position.x);
        const double fraction = (event.position.x - grid.getX()) / (double) juce::jmax (1, grid.getWidth());
        viewLengthBeats = juce::jlimit (0.5, 512.0, viewLengthBeats * (wheel.deltaY > 0 ? 0.8 : 1.25));
        viewStartBeat = juce::jmax (0.0, anchor - fraction * viewLengthBeats);
        repaint();
        return;
    }

    if (event.mods.isShiftDown() || wheel.deltaX != 0.0f) // Shift+wheel (or a sideways swipe): scroll left/right
    {
        const float delta = wheel.deltaX != 0.0f ? wheel.deltaX : wheel.deltaY;
        viewStartBeat = juce::jmax (0.0, viewStartBeat - delta * viewLengthBeats * 0.5);
        repaint();
        return;
    }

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
    g.setFont (juce::FontOptions (Theme::textLabel, juce::Font::bold));
    g.drawText ("Piano Roll" + (region ? "  -  " + region->name + "  (" + trackName + ")" : juce::String()),
                header.withTrimmedLeft (10).withTrimmedRight (470), juce::Justification::centredLeft);

    if (! region)
    {
        g.setColour (Theme::textMuted);
        g.setFont (juce::FontOptions (Theme::textControl));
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

    }

    // --- The ruler: bar numbers and beat ticks (click to move the playhead) ---
    {
        const juce::Rectangle<int> ruler (grid.getX(), headerHeight, grid.getWidth(), rulerHeight);
        g.setColour (juce::Colour (0xff26282b));
        g.fillRect (ruler);
        g.setColour (juce::Colour (0xff3a3c40));
        g.drawHorizontalLine (ruler.getBottom() - 1, (float) ruler.getX(), (float) ruler.getRight());

        // Ticks every beat (every 1/16 when zoomed in), numbers on every bar
        // (every few bars when zoomed far out, so they don't overlap).
        const int barsPerNumber = pixelsPerBeat * beatsPerBar < 30.0 ? 4 : 1;
        for (double beat = std::floor (viewStartBeat / step) * step; beat <= viewStartBeat + viewLengthBeats; beat += step)
        {
            const float x = beatToX (beat);
            if (x < ruler.getX())
                continue;

            const bool isBar = std::abs (std::remainder (beat, beatsPerBar)) < 0.001;
            const bool isBeat = std::abs (std::remainder (beat, 1.0)) < 0.001;
            const float tick = isBar ? (float) rulerHeight : isBeat ? 7.0f : 4.0f;
            g.setColour (isBar ? juce::Colour (0xff8a8d93) : juce::Colour (0xff55585e));
            g.drawVerticalLine ((int) x, (float) ruler.getBottom() - tick, (float) ruler.getBottom());

            const int barIndex = (int) std::round (beat / beatsPerBar);
            if (isBar && barIndex % barsPerNumber == 0)
            {
                g.setColour (juce::Colours::lightgrey);
                g.setFont (juce::FontOptions (Theme::textSmall));
                g.drawText (juce::String (barIndex + 1), (int) x + 4, ruler.getY() + 2, 40, 14, juce::Justification::centredLeft);
            }
        }

        // The playhead's triangle.
        const float playheadX = beatToX (transport.currentPosition.load());
        if (playheadX >= ruler.getX() && playheadX <= ruler.getRight())
        {
            juce::Path triangle;
            triangle.addTriangle (playheadX - 6.0f, (float) ruler.getY() + 6.0f, playheadX + 6.0f, (float) ruler.getY() + 6.0f,
                                  playheadX, (float) ruler.getBottom());
            g.setColour (juce::Colours::red);
            g.fillPath (triangle);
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

            // Brighter = played harder. Selected notes are drawn in orange.
            const float brightness = 0.45f + 0.55f * (float) note.velocity / 127.0f;
            g.setColour ((selected ? juce::Colour (0xfff0a030) : noteColour).withMultipliedBrightness (brightness));
            g.fillRoundedRectangle (box, 2.0f);
            g.setColour (selected ? juce::Colours::white : juce::Colours::white.withAlpha (0.5f));
            g.drawRoundedRectangle (box, 2.0f, selected ? 1.5f : 1.0f);
        }

        // --- The selection box ---
        if (dragMode == DragMode::box)
        {
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.fillRect (selectionBox);
            g.setColour (juce::Colours::white.withAlpha (0.6f));
            g.drawRect (selectionBox, 1.0f);
        }

        // --- The playhead ---
        const float playheadX = beatToX (transport.currentPosition.load());
        if (playheadX >= grid.getX() && playheadX <= grid.getRight())
        {
            g.setColour (juce::Colours::red);
            g.drawVerticalLine ((int) playheadX, (float) grid.getY(), (float) grid.getBottom());
        }

        // --- The label: "D5   Bar 5.2.1   Length 1/16", just below the mouse ---
        if (labelNote)
        {
            const auto text = describeNote (*region, *labelNote);
            const juce::FontOptions font (13.0f);
            const float width = juce::GlyphArrangement::getStringWidth (juce::Font (font), text) + 14.0f;
            auto box = juce::Rectangle<float> (labelPosition.x + 12.0f, labelPosition.y + 16.0f, width, 20.0f);
            box = box.constrainedWithin (grid.toFloat());
            g.setColour (juce::Colour (0xfffff8c4)); // pale yellow, like a tooltip
            g.fillRoundedRectangle (box, 3.0f);
            g.setColour (juce::Colours::black);
            g.setFont (font);
            g.drawText (text, box, juce::Justification::centred);
        }
    }

    // --- The keyboard down the left ---
    const auto keyboard = getLocalBounds().withTrimmedTop (headerHeight + rulerHeight).removeFromLeft (keyboardWidth);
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
            g.setFont (juce::FontOptions (Theme::textCaption));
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
    for (const auto& selected : selectedNotes)
        if (sameNote (selected, note))
            return true;
    return false;
}

juce::String PianoRollComponent::describeNote (const MidiRegion& region, const MidiNote& note) const
{
    // Key: "C3" is middle C, like GarageBand.
    const auto name = juce::MidiMessage::getMidiNoteName (note.noteNumber, true, true, 3);

    // Where: bar.beat.sixteenth (all counting from 1), like "5.2.1".
    const double start = region.getNoteStart (note);
    const double beatsPerBar = transport.getQuarterNotesPerBar();
    const int bar = (int) std::floor (start / beatsPerBar + 1.0e-6);
    const double inBar = start - bar * beatsPerBar;
    const int beat = (int) std::floor (inBar + 1.0e-6);
    const int sixteenth = (int) std::floor ((inBar - beat) * 4.0 + 1.0e-6);
    const auto where = juce::String (bar + 1) + "." + juce::String (beat + 1) + "." + juce::String (sixteenth + 1);

    // Length, as a note value when it is one.
    const double length = note.lengthInBeats;
    juce::String howLong;
    const std::pair<double, const char*> names[] = { { 0.125, "1/32" }, { 0.25, "1/16" }, { 0.5, "1/8" }, { 0.75, "dotted 1/8" },
                                                     { 1.0, "1/4" }, { 1.5, "dotted 1/4" }, { 2.0, "1/2" }, { 3.0, "dotted 1/2" } };
    for (const auto& [beats, noteName] : names)
        if (std::abs (length - beats) < 0.001)
            howLong = noteName;
    if (howLong.isEmpty())
        howLong = std::abs (length - beatsPerBar) < 0.001 ? juce::String ("1 bar") : juce::String (length, 2) + " beats";

    return name + "    Bar " + where + "    Length " + howLong + "    Velocity " + juce::String (note.velocity);
}

void PianoRollComponent::selectNotesInBox (const MidiRegion& region, juce::Rectangle<float> box, bool addToSelection)
{
    selectedNotes = addToSelection ? selectionBeforeBox : std::vector<MidiNote>();
    for (const auto& note : *region.notes)
        if (! note.isPedal() && note.startBeat >= region.contentOffset
            && region.getNoteStart (note) < region.getEndBeat()
            && getNoteBounds (region, note).intersects (box) && ! isSelected (note))
            selectedNotes.push_back (note);
}

void PianoRollComponent::replaceNotes (const MidiRegion& region, MidiNotes newNotes, std::vector<MidiNote> newSelection)
{
    std::stable_sort (newNotes.begin(), newNotes.end(),
                      [] (const MidiNote& a, const MidiNote& b) { return a.startBeat < b.startBeat; });

    // A new list of notes in a copy of the region, swapped in. (Other copies of
    // this region, from copy/paste or loop-dragging, keep their own notes.)
    auto regions = midiTrack->getRegions();
    for (auto& r : regions)
        if (r.id == region.id)
        {
            r.notes = std::make_shared<const MidiNotes> (std::move (newNotes));
            r.byDrummer = false; // you've changed it: it's yours now
        }

    midiTrack->setRegions (std::move (regions));
    selectedNotes = std::move (newSelection);
    selectionChanged();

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
    // Show a "resize" arrow over the right end of a note, and the label.
    auto shape = juce::MouseCursor::NormalCursor;
    std::optional<MidiNote> hovered;

    if (const auto region = findRegion())
    {
        hovered = findNoteAt (*region, event.position);
        if (hovered)
            shape = event.position.x > getNoteBounds (*region, *hovered).getRight() - 6.0f
                        ? juce::MouseCursor::LeftRightResizeCursor
                        : juce::MouseCursor::DraggingHandCursor;
    }

    setMouseCursor (shape);

    const bool hadLabel = labelNote.has_value();
    labelNote = hovered;
    labelPosition = event.position;
    if (hadLabel || labelNote)
        repaint();
}

void PianoRollComponent::mouseExit (const juce::MouseEvent&)
{
    if (dragMode == DragMode::none && labelNote)
    {
        labelNote.reset();
        repaint();
    }
}

void PianoRollComponent::mouseDown (const juce::MouseEvent& event)
{
    grabKeyboardFocus();
    dragMode = DragMode::none;
    undoSaved = false;

    const auto region = findRegion();
    if (region && event.y >= headerHeight && event.y < headerHeight + rulerHeight && event.x >= keyboardWidth)
    {
        dragMode = DragMode::ruler; // the ruler: move the playhead (drag to scrub)
        movePlayheadTo (event.position.x);
        return;
    }

    if (! region || ! getGridArea().contains (event.getPosition()))
        return;

    const bool ctrl = event.mods.isCommandDown();

    if (const auto note = findNoteAt (*region, event.position))
    {
        if (ctrl) // Ctrl+click: add to / take out of the selection (no dragging)
        {
            if (isSelected (*note))
                selectedNotes.erase (std::remove_if (selectedNotes.begin(), selectedNotes.end(),
                                                     [&] (const MidiNote& n) { return sameNote (n, *note); }),
                                     selectedNotes.end());
            else
                selectedNotes.push_back (*note);

            previewKey (note->noteNumber, note->velocity);
            selectionChanged();
            repaint();
            return;
        }

        if (! isSelected (*note))
            selectedNotes = { *note }; // a new selection (clicking a selected note keeps the group, to drag it)

        // Remember everything as it is now; each drag step works from this.
        notesBeforeDrag = *region->notes;
        draggedIndexes.clear();
        draggedStarts.clear();
        bool foundClicked = false;
        for (size_t i = 0; i < notesBeforeDrag.size(); ++i)
            if (isSelected (notesBeforeDrag[i]))
            {
                if (! foundClicked && sameNote (notesBeforeDrag[i], *note))
                {
                    clickedIndex = draggedIndexes.size();
                    foundClicked = true;
                }
                draggedIndexes.push_back (i);
                draggedStarts.push_back (region->getNoteStart (notesBeforeDrag[i]));
            }

        dragMode = event.position.x > getNoteBounds (*region, *note).getRight() - 6.0f ? DragMode::resize : DragMode::move;
        labelNote = note;
        labelPosition = event.position;
        previewKey (note->noteNumber, note->velocity);
    }
    else
    {
        // Empty space: start a selection box. (Ctrl keeps what's already selected.)
        selectionBeforeBox = ctrl ? selectedNotes : std::vector<MidiNote>();
        if (! ctrl)
            selectedNotes.clear();
        dragMode = DragMode::box;
        selectionBox = { event.position, event.position };
    }
    selectionChanged();
    repaint();
}

void PianoRollComponent::mouseDrag (const juce::MouseEvent& event)
{
    const auto region = findRegion();
    if (dragMode == DragMode::none || ! region)
        return;

    if (dragMode == DragMode::ruler)
    {
        movePlayheadTo (event.position.x);
        return;
    }

    if (dragMode == DragMode::box)
    {
        selectionBox = juce::Rectangle<float> (event.mouseDownPosition, event.position);
        selectNotesInBox (*region, selectionBox, event.mods.isCommandDown());
        selectionChanged();
        repaint();
        return;
    }

    if (event.mouseWasClicked() || draggedIndexes.empty())
        return; // (not moved far enough to count as a drag yet)

    const double step = getGridStep (*region);
    const double deltaBeats = xToBeat (event.position.x) - xToBeat (event.mouseDownPosition.x);
    const MidiNote clicked = notesBeforeDrag[draggedIndexes[clickedIndex]];
    const double clickedStart = draggedStarts[clickedIndex];

    MidiNotes notes = notesBeforeDrag;
    std::vector<MidiNote> moved;
    const int soundingBefore = labelNote ? labelNote->noteNumber : clicked.noteNumber;

    if (dragMode == DragMode::move)
    {
        // The note you grabbed snaps to the grid; the others move by the same amount
        // (so a chord or a riff keeps its shape). Everything stays inside the region
        // and on the keyboard.
        double offset = std::round ((clickedStart + deltaBeats) / step) * step - clickedStart;
        int keyOffset = yToKey (event.position.y) - yToKey (event.mouseDownPosition.y);

        double earliest = clickedStart, latest = clickedStart;
        int lowestKey = clicked.noteNumber, highestKey = clicked.noteNumber;
        for (size_t i = 0; i < draggedIndexes.size(); ++i)
        {
            earliest = juce::jmin (earliest, draggedStarts[i]);
            latest = juce::jmax (latest, draggedStarts[i]);
            lowestKey = juce::jmin (lowestKey, notesBeforeDrag[draggedIndexes[i]].noteNumber);
            highestKey = juce::jmax (highestKey, notesBeforeDrag[draggedIndexes[i]].noteNumber);
        }
        offset = juce::jlimit (region->startBeat - earliest, juce::jmax (region->startBeat - earliest, region->getEndBeat() - step - latest), offset);
        keyOffset = juce::jlimit (-lowestKey, 127 - highestKey, keyOffset);

        for (size_t i = 0; i < draggedIndexes.size(); ++i)
        {
            auto& note = notes[draggedIndexes[i]];
            note.startBeat = draggedStarts[i] + offset - region->startBeat + region->contentOffset; // (stored relative to the region)
            note.noteNumber += keyOffset;
            moved.push_back (note);
        }
    }
    else
    {
        // Length: the grabbed note's end snaps to the grid; the others change by the same amount.
        const double newEnd = std::round ((clickedStart + clicked.lengthInBeats + deltaBeats) / step) * step;
        const double lengthChange = juce::jmax (step, newEnd - clickedStart) - clicked.lengthInBeats;

        for (size_t i = 0; i < draggedIndexes.size(); ++i)
        {
            auto& note = notes[draggedIndexes[i]];
            note.lengthInBeats = juce::jmax (step, note.lengthInBeats + lengthChange);
            note.startBeat = draggedStarts[i] - region->startBeat + region->contentOffset; // keep it where you hear it
            moved.push_back (note);
        }
    }

    labelNote = moved[clickedIndex];
    labelPosition = event.position;

    // Nothing changed since the last drag step?
    bool same = moved.size() == selectedNotes.size();
    for (size_t i = 0; same && i < moved.size(); ++i)
        same = isSelected (moved[i]);
    if (same)
    {
        repaint(); // (the label follows the mouse)
        return;
    }

    if (! undoSaved && onBeforeEdit)
    {
        onBeforeEdit(); // one undo step for the whole drag
        undoSaved = true;
    }

    if (labelNote->noteNumber != soundingBefore)
        previewKey (labelNote->noteNumber, labelNote->velocity); // hear the new pitch

    replaceNotes (*region, std::move (notes), std::move (moved));
}

void PianoRollComponent::mouseUp (const juce::MouseEvent&)
{
    if (dragMode == DragMode::box)
        repaint(); // hide the box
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
    replaceNotes (*region, std::move (notes), { note });

    previewKey (note.noteNumber, note.velocity);
    juce::Timer::callAfterDelay (250, [safe = juce::Component::SafePointer<PianoRollComponent> (this)]
    {
        if (safe != nullptr)
            safe->previewKey (-1, 0);
    });
}

bool PianoRollComponent::keyPressed (const juce::KeyPress& key)
{
    const auto region = findRegion();
    const auto ctrlKey = [&key] (char c) { return key == juce::KeyPress (c, juce::ModifierKeys::commandModifier, 0); };

    if (ctrlKey ('a')) // select every note in the region
    {
        if (region)
        {
            selectionBeforeBox.clear();
            selectNotesInBox (*region, { -1.0e6f, -1.0e6f, 2.0e6f, 2.0e6f }, false);
            selectionChanged();
            repaint();
        }
        return true;
    }

    if (ctrlKey ('c')) { copySelection(); return true; }
    if (ctrlKey ('x')) { copySelection(); deleteSelection(); return true; }
    if (ctrlKey ('v')) { pasteNotes(); return true; }

    // Up/Down: move the selected notes a semitone (Shift: an octave). Ctrl or Alt
    // with the arrows does the same, for fingers used to other music apps.
    if (key.getKeyCode() == juce::KeyPress::upKey || key.getKeyCode() == juce::KeyPress::downKey)
    {
        const int direction = key.getKeyCode() == juce::KeyPress::upKey ? 1 : -1;
        transposeSelection (direction * (key.getModifiers().isShiftDown() ? 12 : 1));
        return true;
    }

    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
    {
        deleteSelection();
        return true; // (even with nothing selected: don't delete the whole region by accident)
    }

    return false; // not ours: let the main window have it (Space, Ctrl+Z, ...)
}

void PianoRollComponent::deleteSelection()
{
    const auto region = findRegion();
    if (! region || selectedNotes.empty())
        return;

    if (onBeforeEdit)
        onBeforeEdit();

    MidiNotes notes;
    for (const auto& note : *region->notes)
        if (! isSelected (note))
            notes.push_back (note);

    labelNote.reset();
    replaceNotes (*region, std::move (notes), {});
}

void PianoRollComponent::copySelection()
{
    const auto region = findRegion();
    if (! region || selectedNotes.empty())
        return;

    // Store each note's start counted from the earliest one (where they play,
    // after quantize), so pasting keeps their timing.
    double earliest = std::numeric_limits<double>::max();
    for (const auto& note : selectedNotes)
        earliest = juce::jmin (earliest, region->getNoteStart (note));

    copiedNotes.clear();
    for (const auto& note : *region->notes)
        if (isSelected (note))
        {
            auto copy = note;
            copy.startBeat = region->getNoteStart (note) - earliest;
            copiedNotes.push_back (copy);
        }
}

void PianoRollComponent::pasteNotes()
{
    const auto region = findRegion();
    if (! region || copiedNotes.empty())
        return;

    // Paste at the playhead (snapped to the grid), like GarageBand. If the
    // playhead isn't inside this region, paste at the region's start.
    const double step = getGridStep (*region);
    double pasteAt = std::round (transport.currentPosition.load() / step) * step;
    if (pasteAt < region->startBeat || pasteAt >= region->getEndBeat())
        pasteAt = region->startBeat;

    MidiNotes notes = *region->notes;
    std::vector<MidiNote> pasted;
    for (auto note : copiedNotes)
    {
        const double start = pasteAt + note.startBeat;
        if (start >= region->getEndBeat())
            continue; // would land past the region's end

        note.startBeat = start - region->startBeat + region->contentOffset;
        notes.push_back (note);
        pasted.push_back (note);
    }

    if (pasted.empty())
        return;

    if (onBeforeEdit)
        onBeforeEdit();

    labelNote.reset();
    replaceNotes (*region, std::move (notes), std::move (pasted)); // the pasted notes end up selected, ready to drag
}

void PianoRollComponent::selectionChanged()
{
    // The velocity slider shows the first selected note's velocity (and is
    // greyed out with nothing selected).
    velocitySlider.setEnabled (! selectedNotes.empty());
    if (! selectedNotes.empty())
        velocitySlider.setValue (selectedNotes.front().velocity, juce::dontSendNotification);
}

void PianoRollComponent::setSelectedVelocity (int velocity)
{
    const auto region = findRegion();
    if (! region || selectedNotes.empty())
        return;

    if (! velocityUndoSaved && onBeforeEdit)
    {
        onBeforeEdit(); // one undo step per slider drag
        velocityUndoSaved = true;
    }

    MidiNotes notes = *region->notes;
    std::vector<MidiNote> changed;
    for (auto& note : notes)
        if (isSelected (note))
        {
            note.velocity = velocity;
            changed.push_back (note);
        }

    labelNote.reset();
    replaceNotes (*region, std::move (notes), std::move (changed));
}

void PianoRollComponent::transposeSelection (int semitones)
{
    const auto region = findRegion();
    if (! region || selectedNotes.empty() || semitones == 0)
        return;

    // Not past the lowest or highest key: if any note would go off the end, nothing moves.
    for (const auto& note : selectedNotes)
        if (! note.isPedal() && (note.noteNumber + semitones < 0 || note.noteNumber + semitones > 127))
            return;

    if (onBeforeEdit)
        onBeforeEdit(); // (each press is one undo step)

    MidiNotes notes = *region->notes;
    std::vector<MidiNote> moved;
    for (auto& note : notes)
        if (isSelected (note) && ! note.isPedal())
        {
            note.noteNumber += semitones;
            moved.push_back (note);
        }

    if (moved.empty())
        return;

    // Hear where they landed (the highest one), and keep them in view.
    const auto highest = *std::max_element (moved.begin(), moved.end(),
                                            [] (const MidiNote& a, const MidiNote& b) { return a.noteNumber < b.noteNumber; });
    const int lowestMoved = std::min_element (moved.begin(), moved.end(),
                                              [] (const MidiNote& a, const MidiNote& b) { return a.noteNumber < b.noteNumber; })->noteNumber;
    const int rowsShown = juce::jmax (1, getGridArea().getHeight() / rowHeight);
    if (highest.noteNumber > topKey)
        topKey = juce::jmin (127, highest.noteNumber + 1);
    else if (lowestMoved <= lowestKeyShown())
        topKey = juce::jlimit (rowsShown - 1, 127, lowestMoved + rowsShown - 2);

    labelNote.reset();
    replaceNotes (*region, std::move (notes), std::move (moved));
    previewKey (highest.noteNumber, highest.velocity);

    // A short blip (there's no mouse-up to let go of it): released after a moment,
    // unless another key has started sounding since.
    juce::Timer::callAfterDelay (250, [safeThis = juce::Component::SafePointer<PianoRollComponent> (this), key = highest.noteNumber]
    {
        if (safeThis != nullptr && safeThis->soundingKey == key)
            safeThis->previewKey (key, 0);
    });
}

void PianoRollComponent::movePlayheadTo (float x)
{
    if (transport.isRecording)
        return; // don't move the playhead in the middle of a recording

    const double beat = juce::jmax (0.0, transport.snapToGrid (xToBeat (x)));
    transport.startPosition = beat;

    if (transport.isPlaying)
        transport.jumpRequest = beat; // the audio thread jumps there on its next block
    else
        transport.currentPosition = beat;

    repaint();
}
