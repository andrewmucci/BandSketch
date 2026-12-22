#include "StepSequencerComponent.h"
#include "Theme.h"

namespace
{
    const juce::Colour backgroundColour { 0xff1e1f22 };
    const juce::Colour stepOnColour { 0xfff0a030 }; // amber, like a drum machine's lights

    // How hard a step hits: right-click goes normal -> accent -> soft -> normal.
    constexpr int normalVelocity = 100, accentVelocity = 127, softVelocity = 60;

    int nextVelocity (int velocity)
    {
        if (velocity >= accentVelocity) return softVelocity;
        if (velocity <= softVelocity)   return normalVelocity;
        return accentVelocity;
    }
}

// Top to bottom, like most drum machines: cymbals and hats up top, kick at the bottom.
// (The keys are the General MIDI drum keys the 808 Drum Machine plays.)
const std::array<StepSequencerComponent::Row, 11> StepSequencerComponent::rows {{
    { "Cymbal",     49, DrumPicture::crash },
    { "Open Hat",   46, DrumPicture::openHat },
    { "Closed Hat", 42, DrumPicture::closedHat },
    { "Cowbell",    56, DrumPicture::cowbell },
    { "High Tom",   50, DrumPicture::highTom },
    { "Mid Tom",    47, DrumPicture::midTom },
    { "Low Tom",    43, DrumPicture::lowTom },
    { "Rim Shot",   37, DrumPicture::rimShot },
    { "Clap",       39, DrumPicture::clap },
    { "Snare",      38, DrumPicture::snare },
    { "Kick",       36, DrumPicture::kick },
}};

StepSequencerComponent::StepSequencerComponent (Transport& transportToUse) : transport (transportToUse)
{
    addAndMakeVisible (closeButton);
    closeButton.setTooltip ("Close the Step Sequencer");
    closeButton.onClick = [this] { if (onCloseClicked) onCloseClicked(); };

    addAndMakeVisible (pianoRollButton);
    pianoRollButton.setTooltip ("Edit this region in the Piano Roll instead");
    pianoRollButton.onClick = [this] { if (onSwitchToPianoRoll) onSwitchToPianoRoll(); };

    addAndMakeVisible (barsMenu);
    barsMenu.addItem ("1 bar", 1);
    barsMenu.addItem ("2 bars", 2);
    barsMenu.addItem ("4 bars", 4);
    barsMenu.setTooltip ("How long the pattern is");
    barsMenu.onChange = [this] { setNumberOfBars (barsMenu.getSelectedId()); };
}

void StepSequencerComponent::showRegion (MidiTrack& track, int regionId, const juce::String& name)
{
    previewDrum (-1, 0);
    midiTrack = &track;
    shownRegionId = regionId;
    trackName = name;
    repaint();
}

void StepSequencerComponent::close()
{
    midiTrack = nullptr;
    shownRegionId = 0;
}

std::optional<MidiRegion> StepSequencerComponent::findRegion() const
{
    if (midiTrack == nullptr)
        return {};

    for (const auto& region : midiTrack->getRegions())
        if (region.id == shownRegionId)
            return region;

    return {};
}

juce::Rectangle<int> StepSequencerComponent::getGridArea() const
{
    return getLocalBounds().withTrimmedTop (headerHeight + 6).withTrimmedLeft (nameWidth).reduced (0, 2).withTrimmedRight (8);
}

int StepSequencerComponent::getNumSteps (const MidiRegion& region) const
{
    return juce::jlimit (1, 256, (int) std::round (region.length / stepLength));
}

juce::Rectangle<float> StepSequencerComponent::getCellBounds (int row, int step, int numSteps) const
{
    const auto grid = getGridArea().toFloat();
    const float cellWidth = grid.getWidth() / (float) numSteps;
    const float cellHeight = grid.getHeight() / (float) rows.size();
    return { grid.getX() + step * cellWidth, grid.getY() + row * cellHeight, cellWidth, cellHeight };
}

std::optional<std::pair<int, int>> StepSequencerComponent::findCellAt (juce::Point<float> position, int numSteps) const
{
    const auto grid = getGridArea().toFloat();
    if (! grid.contains (position))
        return {};

    const int step = juce::jlimit (0, numSteps - 1, (int) ((position.x - grid.getX()) / grid.getWidth() * numSteps));
    const int row = juce::jlimit (0, (int) rows.size() - 1, (int) ((position.y - grid.getY()) / grid.getHeight() * (float) rows.size()));
    return std::make_pair (row, step);
}

std::optional<MidiNote> StepSequencerComponent::findNoteInStep (const MidiRegion& region, int row, int step) const
{
    const double stepStart = region.startBeat + step * stepLength;
    for (const auto& note : *region.notes)
    {
        if (note.noteNumber != rows[(size_t) row].noteNumber || note.startBeat < region.contentOffset)
            continue;

        const double start = region.getNoteStart (note); // (where it plays, after quantize)
        if (start >= stepStart - 1.0e-6 && start < stepStart + stepLength - 1.0e-6)
            return note;
    }
    return {};
}

void StepSequencerComponent::setStep (const MidiRegion& region, int row, int step, int velocity)
{
    const int key = rows[(size_t) row].noteNumber;
    const double stepStart = region.startBeat + step * stepLength;

    // Take out whatever is in this step on this row...
    MidiNotes notes;
    for (const auto& note : *region.notes)
    {
        const double start = region.getNoteStart (note);
        const bool inThisStep = note.noteNumber == key && note.startBeat >= region.contentOffset
                             && start >= stepStart - 1.0e-6 && start < stepStart + stepLength - 1.0e-6;
        if (! inThisStep)
            notes.push_back (note);
    }

    // ...and put in a new hit (a 1/16 note).
    if (velocity > 0)
    {
        MidiNote note;
        note.noteNumber = key;
        note.velocity = velocity;
        note.startBeat = stepStart - region.startBeat + region.contentOffset; // (stored relative to the region)
        note.lengthInBeats = stepLength;
        notes.push_back (note);
    }

    std::stable_sort (notes.begin(), notes.end(), [] (const MidiNote& a, const MidiNote& b) { return a.startBeat < b.startBeat; });

    auto regions = midiTrack->getRegions();
    for (auto& r : regions)
        if (r.id == region.id)
        {
            r.notes = std::make_shared<const MidiNotes> (std::move (notes));
            r.byDrummer = false; // you've changed it: it's yours now
        }
    midiTrack->setRegions (std::move (regions));

    if (onEdited)
        onEdited();
    repaint();
}

void StepSequencerComponent::setNumberOfBars (int bars)
{
    auto region = findRegion();
    const double newLength = bars * transport.getQuarterNotesPerBar();
    if (! region || bars <= 0 || std::abs (region->length - newLength) < 1.0e-6)
        return;

    if (onBeforeEdit)
        onBeforeEdit();

    // Longer or shorter. Anything the longer pattern now covers gets trimmed out of the way.
    region->length = newLength;
    midiTrack->addRegionOnTop (*region);

    if (onEdited)
        onEdited();
    repaint();
}

void StepSequencerComponent::previewDrum (int noteNumber, int velocity)
{
    // Drums are one-shots: a quick "key down, key up" is enough to hear them.
    if (onPreviewNote && velocity > 0)
    {
        onPreviewNote (noteNumber, velocity);
        onPreviewNote (noteNumber, 0);
    }
}

void StepSequencerComponent::resized()
{
    closeButton.setBounds (getWidth() - 30, 4, 26, headerHeight - 8);
    pianoRollButton.setBounds (closeButton.getX() - 100, 4, 92, headerHeight - 8);
    barsMenu.setBounds (pianoRollButton.getX() - 100, 4, 90, headerHeight - 8);
}

void StepSequencerComponent::mouseDown (const juce::MouseEvent& event)
{
    const auto region = findRegion();
    if (! region)
        return;

    const auto cell = findCellAt (event.position, getNumSteps (*region));
    if (! cell)
        return;

    const auto [row, step] = *cell;
    const auto existing = findNoteInStep (*region, row, step);

    if (onBeforeEdit)
        onBeforeEdit(); // one undo step per click (or per drag)

    if (event.mods.isPopupMenu())
    {
        // Right-click: change how hard it hits (turning it on first if it's off).
        const int velocity = existing ? nextVelocity (existing->velocity) : normalVelocity;
        setStep (*region, row, step, velocity);
        previewDrum (rows[(size_t) row].noteNumber, velocity);
        return;
    }

    // Left-click: on <-> off. Dragging carries on doing the same thing.
    paintingOn = ! existing.has_value();
    isPainting = true;
    lastPaintedCell = cell;
    setStep (*region, row, step, paintingOn ? normalVelocity : 0);
    if (paintingOn)
        previewDrum (rows[(size_t) row].noteNumber, normalVelocity);
}

void StepSequencerComponent::mouseDrag (const juce::MouseEvent& event)
{
    const auto region = findRegion();
    if (! isPainting || ! region)
        return;

    const auto cell = findCellAt (event.position, getNumSteps (*region));
    if (! cell || cell == lastPaintedCell)
        return;

    lastPaintedCell = cell;
    const auto [row, step] = *cell;
    const auto existing = findNoteInStep (*region, row, step);

    if (paintingOn && ! existing)
    {
        setStep (*region, row, step, normalVelocity);
        previewDrum (rows[(size_t) row].noteNumber, normalVelocity);
    }
    else if (! paintingOn && existing)
    {
        setStep (*region, row, step, 0);
    }
}

void StepSequencerComponent::mouseUp (const juce::MouseEvent&)
{
    isPainting = false;
    lastPaintedCell.reset();
}

void StepSequencerComponent::paint (juce::Graphics& g)
{
    g.fillAll (backgroundColour);
    const auto region = findRegion();

    // --- Title bar ---
    auto header = getLocalBounds().removeFromTop (headerHeight);
    g.setColour (juce::Colour (0xff2b2d31));
    g.fillRect (header);
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (Theme::textLabel, juce::Font::bold));
    g.drawText ("Step Sequencer" + (region ? "  -  " + region->name + "  (" + trackName + ")" : juce::String()),
                header.withTrimmedLeft (10).withTrimmedRight (330), juce::Justification::centredLeft);

    if (! region)
    {
        g.setColour (Theme::textMuted);
        g.setFont (juce::FontOptions (Theme::textControl));
        g.drawText ("This pattern was deleted.", getLocalBounds().withTrimmedTop (headerHeight), juce::Justification::centred);
        return;
    }

    // Keep the Bars menu in step with the region (it can be resized on the timeline too).
    const double beatsPerBar = transport.getQuarterNotesPerBar();
    const double bars = region->length / beatsPerBar;
    const int barsId = std::abs (bars - std::round (bars)) < 1.0e-6 ? (int) std::round (bars) : 0;
    if (barsMenu.getSelectedId() != barsId)
        barsMenu.setSelectedId (barsId, juce::dontSendNotification);

    const int numSteps = getNumSteps (*region);
    const int stepsPerBeat = (int) std::round (1.0 / stepLength);
    const int stepsPerBar = juce::jmax (1, (int) std::round (beatsPerBar / stepLength));

    // Which step is playing right now (if the playhead is inside this pattern).
    const double position = transport.currentPosition.load();
    const int playingStep = position >= region->startBeat && position < region->getEndBeat()
                                ? (int) ((position - region->startBeat) / stepLength) : -1;

    // --- Drum names ---
    g.setFont (juce::FontOptions (Theme::textBody));
    for (size_t row = 0; row < rows.size(); ++row)
    {
        const auto cell = getCellBounds ((int) row, 0, numSteps);
        const bool isSnare2 = acousticKit && rows[row].picture == DrumPicture::clap;
        auto label = juce::Rectangle<float> (8.0f, cell.getY(), (float) nameWidth - 14.0f, cell.getHeight());
        drawDrumPicture (g, isSnare2 ? DrumPicture::snare2 : rows[row].picture, label.removeFromLeft (30.0f).reduced (0.0f, 1.0f));
        label.removeFromLeft (8.0f);
        g.setColour (juce::Colours::lightgrey);
        g.drawText (isSnare2 ? "Snare 2" : rows[row].name, label, juce::Justification::centredLeft);
    }

    // --- The squares ---
    for (int step = 0; step < numSteps; ++step)
    {
        // Every other beat a bit lighter, so you can count along (1 e & a, 2 e & a, ...).
        const bool evenBeat = (step / stepsPerBeat) % 2 == 0;

        for (size_t row = 0; row < rows.size(); ++row)
        {
            const auto cell = getCellBounds ((int) row, step, numSteps).reduced (1.5f);
            const auto note = findNoteInStep (*region, (int) row, step);

            if (note)
            {
                // On: amber; brighter = harder (accent), dimmer = soft.
                const float brightness = 0.55f + 0.45f * (float) note->velocity / 127.0f;
                g.setColour (stepOnColour.withMultipliedBrightness (brightness));
                g.fillRoundedRectangle (cell, 3.0f);
                if (note->velocity >= accentVelocity)
                {
                    g.setColour (juce::Colours::white);
                    g.drawRoundedRectangle (cell, 3.0f, 1.5f); // accents get a white outline
                }
            }
            else
            {
                g.setColour (evenBeat ? juce::Colour (0xff34373c) : juce::Colour (0xff2a2c30));
                g.fillRoundedRectangle (cell, 3.0f);
            }

            if (step == playingStep)
            {
                g.setColour (juce::Colours::white.withAlpha (0.18f));
                g.fillRoundedRectangle (cell, 3.0f);
            }
        }

        // A line at the start of each bar, with its number.
        if (step % stepsPerBar == 0 && step > 0)
        {
            const auto cell = getCellBounds (0, step, numSteps);
            g.setColour (juce::Colour (0xff8a8d93));
            g.drawVerticalLine ((int) cell.getX(), (float) getGridArea().getY(), (float) getGridArea().getBottom());
        }
    }
}
