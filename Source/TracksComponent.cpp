#include "TracksComponent.h"

namespace
{
    const juce::Colour laneColour       { 0xff17181b };
    const juce::Colour gridColour       { 0xff26282d };
    const juce::Colour midiTrackColour  { 0xff5c9ded }; // blue = MIDI track
    const juce::Colour audioTrackColour { 0xffe0a030 }; // amber = audio track
    const juce::Colour recordingColour  { 0xffe53935 };
}

TracksComponent::TracksComponent (Transport& transportToUse, const TimelineView& viewToUse,
                                  AudioTrackList& audioTracksToUse, AudioRecorder& recorderToUse)
    : transport (transportToUse), view (viewToUse), audioTracks (audioTracksToUse), recorder (recorderToUse)
{
    addAndMakeVisible (pianoHeader);
    pianoHeader.setTrack ("Piano", "Simple Keys  -  MIDI track", midiTrackColour);

    for (int i = 0; i < AudioTrackList::maxTracks; ++i)
    {
        addChildComponent (audioHeaders[(size_t) i]); // hidden until the track exists
        audioHeaders[(size_t) i].onClick = [this, i] { setRecordTrack (i); };
        audioHeaders[(size_t) i].volumeSlider.onValueChange = [this, i]
        {
            audioTracks[i].volume = (float) audioHeaders[(size_t) i].volumeSlider.getValue();
            notifySongChanged();
        };
    }

    addAndMakeVisible (addTrackButton);
    addTrackButton.setWantsKeyboardFocus (false);
    addTrackButton.onClick = [this]
    {
        saveUndoState(); // so Ctrl+Z can remove the track again
        addAudioTrack();
    };

    addAudioTrack(); // start with one audio track
}

//==============================================================================
// Tracks

void TracksComponent::addAudioTrack()
{
    const int index = audioTracks.size();
    if (index >= AudioTrackList::maxTracks)
        return;

    // Set the track up FIRST, then increase the count, so the audio thread
    // never sees a half-ready track.
    auto& track = audioTracks[index];
    track.name = "Audio " + juce::String (index + 1);
    track.volume = 1.0f;
    track.setRegions ({});
    audioTracks.count = index + 1;

    auto& header = audioHeaders[(size_t) index];
    header.setTrack (track.name, "Audio track  -  click to record here", audioTrackColour);
    header.volumeSlider.setValue (1.0, juce::dontSendNotification);
    header.volumeSlider.setDoubleClickReturnValue (true, 1.0);
    header.setVisible (true);

    setRecordTrack (index); // a new track is usually where you want to record next
    addTrackButton.setEnabled (audioTracks.size() < AudioTrackList::maxTracks);
    updateLayout();
}

void TracksComponent::setRecordTrack (int audioTrackIndex)
{
    if (transport.isRecording)
        return; // can't switch tracks in the middle of a recording

    recordTrackIndex = audioTrackIndex;

    for (int i = 0; i < AudioTrackList::maxTracks; ++i)
        audioHeaders[(size_t) i].setRecordTarget (i == recordTrackIndex);

    repaint();
}

void TracksComponent::refreshTrackHeaders()
{
    for (int i = 0; i < AudioTrackList::maxTracks; ++i)
        audioHeaders[(size_t) i].setVisible (i < audioTracks.size());

    // If the record track was removed (by undo), pick the last track instead.
    if (recordTrackIndex >= audioTracks.size())
        setRecordTrack (audioTracks.size() - 1);

    addTrackButton.setEnabled (audioTracks.size() < AudioTrackList::maxTracks);
    updateLayout();
}

//==============================================================================
// Songs

std::vector<SongState::Track> TracksComponent::getSongTracks() const
{
    std::vector<SongState::Track> tracks;

    for (int i = 0; i < audioTracks.size(); ++i)
        tracks.push_back ({ audioTracks[i].name, audioTracks[i].volume.load(), audioTracks[i].getRegions() });

    return tracks;
}

void TracksComponent::setSongTracks (const std::vector<SongState::Track>& tracks)
{
    const int numTracks = juce::jlimit (1, (int) AudioTrackList::maxTracks, (int) tracks.size());

    // Hide all tracks from the audio thread while we swap them out.
    audioTracks.count = 0;

    for (int i = 0; i < AudioTrackList::maxTracks; ++i)
    {
        auto& track = audioTracks[i];
        auto& header = audioHeaders[(size_t) i];

        if (i < numTracks)
        {
            const auto& loaded = tracks[(size_t) i];
            track.name = loaded.name;
            track.volume = loaded.volume;
            track.setRegions (loaded.regions);

            header.setTrack (track.name, "Audio track  -  click to record here", audioTrackColour);
            header.volumeSlider.setValue (loaded.volume, juce::dontSendNotification);
            header.volumeSlider.setDoubleClickReturnValue (true, 1.0);
        }
        else
        {
            track.setRegions ({});
        }
    }

    audioTracks.count = numTracks;

    // A different song: the old undo history doesn't apply to it any more.
    undoStack.clear();
    redoStack.clear();
    selectedRegionId = 0;
    recordTrackIndex = 0;
    setRecordTrack (0);
    refreshTrackHeaders();
}

//==============================================================================
// Undo / redo
//
// Before each change we save a snapshot of all the tracks onto the "undo stack".
// Undo puts the current state on the "redo stack" and restores the latest
// snapshot. Redo does the opposite. Making a NEW change clears the redo stack
// (you can't redo something after you've gone a different way).

TracksComponent::Snapshot TracksComponent::takeSnapshot() const
{
    Snapshot snapshot;
    snapshot.numTracks = audioTracks.size();

    for (int track = 0; track < snapshot.numTracks; ++track)
        snapshot.regions[(size_t) track] = audioTracks[track].getRegions();

    return snapshot;
}

void TracksComponent::restoreSnapshot (const Snapshot& snapshot)
{
    // Tracks that exist in the snapshot get their regions back...
    for (int track = 0; track < snapshot.numTracks; ++track)
        audioTracks[track].setRegions (snapshot.regions[(size_t) track]);

    // ...and the track count goes back to what it was (undoing "+ Audio Track").
    // A removed track is emptied first, so it's silent if it comes back.
    for (int track = snapshot.numTracks; track < audioTracks.size(); ++track)
        audioTracks[track].setRegions ({});
    audioTracks.count = snapshot.numTracks;

    selectedRegionId = 0;
    refreshTrackHeaders();
    repaint();
}

void TracksComponent::saveUndoState()
{
    pushUndoSnapshot (takeSnapshot());
}

void TracksComponent::pushUndoSnapshot (Snapshot snapshot)
{
    undoStack.push_back (std::move (snapshot));
    redoStack.clear();

    if (undoStack.size() > maxUndoSteps)
        undoStack.erase (undoStack.begin()); // forget the oldest step

    notifySongChanged(); // every edit saves an undo step first, so this catches them all
}

void TracksComponent::undo()
{
    if (transport.isRecording || undoStack.empty())
        return;

    redoStack.push_back (takeSnapshot());
    restoreSnapshot (undoStack.back());
    notifySongChanged();
    undoStack.pop_back();
}

void TracksComponent::redo()
{
    if (transport.isRecording || redoStack.empty())
        return;

    undoStack.push_back (takeSnapshot());
    restoreSnapshot (redoStack.back());
    notifySongChanged();
    redoStack.pop_back();
}

int TracksComponent::getRequiredHeight() const
{
    // All the rows, plus room for the "+ Audio Track" button underneath.
    return TrackLayout::getRowTop (1 + audioTracks.size()) + 40;
}

void TracksComponent::updateLayout()
{
    setSize (getWidth(), getRequiredHeight()); // the Viewport scrolls if this is taller than the window
    resized();
}

void TracksComponent::resized()
{
    const auto headerFor = [] (int row)
    {
        return juce::Rectangle<int> (0, TrackLayout::getRowTop (row), TrackLayout::headerWidth, TrackLayout::trackHeight);
    };

    pianoHeader.setBounds (headerFor (0));

    for (int i = 0; i < audioTracks.size(); ++i)
        audioHeaders[(size_t) i].setBounds (headerFor (i + 1));

    addTrackButton.setBounds (0, TrackLayout::getRowTop (1 + audioTracks.size()), 150, 30);
}

//==============================================================================
// Geometry

juce::Rectangle<int> TracksComponent::getLaneArea (int row) const
{
    return { TrackLayout::laneLeft, TrackLayout::getRowTop (row),
             getWidth() - TrackLayout::laneLeft, TrackLayout::trackHeight };
}

int TracksComponent::getAudioTrackAt (int y) const
{
    for (int track = 0; track < audioTracks.size(); ++track)
    {
        const auto lane = getLaneArea (track + 1);
        if (y >= lane.getY() && y < lane.getBottom())
            return track;
    }

    return -1;
}

juce::Rectangle<float> TracksComponent::getRegionBounds (int track, const AudioRegion& region) const
{
    const auto lane = getLaneArea (track + 1);
    const double samplesPerBeat = transport.getSamplesPerBeat (region.clip->sampleRate);
    const float left = beatToX (region.startBeat);
    const float right = beatToX (region.getEndBeat (samplesPerBeat));

    return { left, (float) lane.getY() + 4.0f, right - left, (float) lane.getHeight() - 8.0f };
}

std::optional<TracksComponent::RegionHit> TracksComponent::findRegionAt (juce::Point<int> position) const
{
    const int track = getAudioTrackAt (position.y);
    if (track < 0)
        return std::nullopt;

    const auto regions = audioTracks[track].getRegions();

    // Search backwards: regions drawn last are on top, so they win.
    for (auto it = regions.rbegin(); it != regions.rend(); ++it)
        if (getRegionBounds (track, *it).contains (position.toFloat()))
            return RegionHit { track, *it };

    return std::nullopt; // "no region here"
}

TracksComponent::DragMode TracksComponent::getDragModeAt (int track, const AudioRegion& region, juce::Point<int> position) const
{
    // Grabbing within a few pixels of an edge trims; anywhere else in the box moves.
    // (On tiny regions the edge zones shrink, so there's always some middle left to grab.)
    const auto box = getRegionBounds (track, region);
    const float edgeZone = juce::jmin (6.0f, box.getWidth() / 4.0f);
    const auto x = (float) position.x;

    if (x < box.getX() + edgeZone)     return DragMode::trimStart;
    if (x > box.getRight() - edgeZone) return DragMode::trimEnd;
    return DragMode::move;
}

//==============================================================================
// Drawing

void TracksComponent::paint (juce::Graphics& g)
{
    const double beatsPerBar = transport.getQuarterNotesPerBar();
    const int numRows = 1 + audioTracks.size();

    // Lane backgrounds, with faint bar lines so you can see where bars fall.
    for (int row = 0; row < numRows; ++row)
    {
        const auto lane = getLaneArea (row);
        g.setColour (laneColour);
        g.fillRoundedRectangle (lane.toFloat(), 6.0f);

        g.setColour (gridColour);
        for (int bar = 1; beatToX (bar * beatsPerBar) < (float) lane.getRight(); ++bar)
            g.fillRect (beatToX (bar * beatsPerBar), (float) lane.getY(), 1.0f, (float) lane.getHeight());
    }

    // Row 0: Piano. It plays live for now.
    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText ("Live - play your keyboard", getLaneArea (0).reduced (12, 0), juce::Justification::centredLeft);

    // Audio tracks: their regions.
    for (int track = 0; track < audioTracks.size(); ++track)
    {
        const auto regions = audioTracks[track].getRegions();

        if (regions.empty() && track == recordTrackIndex && ! recorder.isRecording())
        {
            g.setColour (juce::Colours::grey);
            g.setFont (juce::FontOptions (14.0f));
            g.drawText ("Click the ruler to pick a start bar, then press R to record",
                        getLaneArea (track + 1).reduced (12, 0), juce::Justification::centredLeft);
        }

        for (const auto& region : regions)
            drawAudioRegion (g, track, region);
    }

    // The take being recorded, drawn on top.
    if (recorder.isRecording())
        drawRecordingRegion (g);

    // The playhead: a white line through all the lanes.
    const float playheadX = beatToX (transport.currentPosition.load());
    if (playheadX >= (float) TrackLayout::laneLeft && playheadX <= (float) getWidth())
    {
        g.setColour (juce::Colours::white);
        g.fillRect (playheadX - 0.75f, 0.0f, 1.5f, (float) (TrackLayout::getRowTop (numRows) - TrackLayout::trackGap));
    }
}

void TracksComponent::drawAudioRegion (juce::Graphics& g, int track, const AudioRegion& region)
{
    const double samplesPerBeat = transport.getSamplesPerBeat (region.clip->sampleRate);
    const auto box = getRegionBounds (track, region);
    const float left = box.getX();
    const float right = box.getRight();
    const bool selected = region.id == selectedRegionId;

    // The box: a translucent fill with a solid outline, like GarageBand.
    // The selected region is brighter, with a white outline.
    g.setColour (audioTrackColour.withAlpha (selected ? 0.5f : 0.25f));
    g.fillRoundedRectangle (box, 5.0f);
    g.setColour (selected ? juce::Colours::white : audioTrackColour);
    g.drawRoundedRectangle (box, 5.0f, selected ? 2.0f : 1.5f);

    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText (region.name, box.reduced (6.0f, 2.0f), juce::Justification::topLeft);

    // The waveform: one vertical line per pixel, as tall as the loudest sound there.
    g.setColour (audioTrackColour.brighter (selected ? 0.4f : 0.0f));
    const double samplesPerPixel = samplesPerBeat / view.pixelsPerBeat;
    const float centreY = box.getCentreY() + 5.0f; // a bit lower, to leave room for the name
    const float maxHalfHeight = box.getHeight() * 0.38f;

    for (float x = juce::jmax ((float) TrackLayout::laneLeft, left); x < juce::jmin (right, (float) getWidth()); x += 1.0f)
    {
        const auto first = region.clipOffset + (juce::int64) ((x - left) * samplesPerPixel);
        const auto last  = region.clipOffset + (juce::int64) ((x + 1.0f - left) * samplesPerPixel);
        const float halfHeight = juce::jmax (0.5f, juce::jmin (1.0f, region.clip->getPeakBetween (first, last)) * maxHalfHeight);
        g.fillRect (x, centreY - halfHeight, 1.0f, halfHeight * 2.0f);
    }
}

void TracksComponent::drawRecordingRegion (juce::Graphics& g)
{
    const auto lane = getLaneArea (recordTrackIndex + 1);
    const double samplesPerBeat = transport.getSamplesPerBeat (recorder.getSampleRate());
    const double startBeat = transport.recordStartPosition.load();
    const float left = beatToX (startBeat);
    const float right = beatToX (startBeat + recorder.getLengthInSamples() / samplesPerBeat);

    if (right <= left)
        return;

    const auto box = juce::Rectangle<float> (left, (float) lane.getY() + 4.0f, right - left, (float) lane.getHeight() - 8.0f);
    g.setColour (laneColour); // hide any older take underneath (it's about to be replaced there)
    g.fillRoundedRectangle (box, 5.0f);
    g.setColour (recordingColour.withAlpha (0.25f));
    g.fillRoundedRectangle (box, 5.0f);
    g.setColour (recordingColour);
    g.drawRoundedRectangle (box, 5.0f, 1.5f);

    const double samplesPerPixel = samplesPerBeat / view.pixelsPerBeat;
    const float maxHalfHeight = box.getHeight() * 0.4f;

    for (float x = left; x < juce::jmin (right, (float) getWidth()); x += 1.0f)
    {
        const auto first = (juce::int64) ((x - left) * samplesPerPixel);
        const auto last  = (juce::int64) ((x + 1.0f - left) * samplesPerPixel);
        const float halfHeight = juce::jmax (0.5f, juce::jmin (1.0f, recorder.getPeakBetween (first, last)) * maxHalfHeight);
        g.fillRect (x, box.getCentreY() - halfHeight, 1.0f, halfHeight * 2.0f);
    }
}

//==============================================================================
// Mouse

void TracksComponent::mouseDown (const juce::MouseEvent& event)
{
    if (transport.isRecording)
        return; // no editing in the middle of a recording

    if (const auto hit = findRegionAt (event.getPosition()))
    {
        // Clicked a region: select it, and get ready to move or trim it.
        selectedRegionId = hit->region.id;
        draggingTrack = hit->track;
        draggingRegionId = hit->region.id;
        dragMode = getDragModeAt (hit->track, hit->region, event.getPosition());
        regionBeforeDrag = hit->region;
        snapshotBeforeDrag = takeSnapshot(); // kept for undo, in case this click turns into a drag
        dragChangedSomething = false;
        setRecordTrack (hit->track);
    }
    else
    {
        // Clicked an empty spot: clear the selection. Clicking an audio lane also
        // makes that track the record track.
        selectedRegionId = 0;
        if (const int track = getAudioTrackAt (event.y); track >= 0)
            setRecordTrack (track);
    }

    repaint();
}

void TracksComponent::mouseDrag (const juce::MouseEvent& event)
{
    if (draggingTrack < 0)
        return;

    const auto& before = regionBeforeDrag;
    const double samplesPerBeat = transport.getSamplesPerBeat (before.clip->sampleRate);
    const auto minimumLength = (juce::int64) (samplesPerBeat / 8.0); // never shorter than a 32nd note
    const bool snap = ! event.mods.isAltDown();                       // hold Alt for fine adjustments

    // How far has the mouse moved since the click, in beats?
    const double dragBeats = event.getDistanceFromDragStartX() / view.pixelsPerBeat;

    AudioRegion changed = before;

    if (dragMode == DragMode::move)
    {
        double newStart = before.startBeat + dragBeats;
        if (snap)
            newStart = transport.snapToGrid (newStart);

        changed.startBeat = juce::jmax (0.0, newStart); // can't go before bar 1
    }
    else if (dragMode == DragMode::trimEnd)
    {
        // Move the right edge: just change how much of the clip we play.
        double newEnd = before.getEndBeat (samplesPerBeat) + dragBeats;
        if (snap)
            newEnd = transport.snapToGrid (newEnd);

        const auto newLength = (juce::int64) std::llround ((newEnd - before.startBeat) * samplesPerBeat);
        const auto longestAllowed = before.clip->getLength() - before.clipOffset; // can't go past the end of the recording
        changed.length = juce::jlimit (minimumLength, longestAllowed, newLength);
    }
    else if (dragMode == DragMode::trimStart)
    {
        // Move the left edge. The audio must stay where it is in time, so when the
        // start moves right by N samples, we also skip N more samples of the clip.
        double newStart = before.startBeat + dragBeats;
        if (snap)
            newStart = transport.snapToGrid (newStart);

        auto shift = (juce::int64) std::llround ((newStart - before.startBeat) * samplesPerBeat);

        const auto mostLeft = -juce::jmin (before.clipOffset,                                          // not before the recording began
                                           (juce::int64) std::floor (before.startBeat * samplesPerBeat)); // and not before bar 1
        const auto mostRight = before.length - minimumLength;
        shift = juce::jlimit (mostLeft, mostRight, shift);

        changed.startBeat = before.startBeat + shift / samplesPerBeat;
        changed.clipOffset = before.clipOffset + shift;
        changed.length = before.length - shift;
    }

    if (changed.startBeat != before.startBeat || changed.clipOffset != before.clipOffset || changed.length != before.length)
        dragChangedSomething = true;

    // Put the changed region back on its track. (The audio thread hears it on its next block.)
    auto regions = audioTracks[draggingTrack].getRegions();
    for (auto& region : regions)
        if (region.id == draggingRegionId)
            region = changed;

    audioTracks[draggingTrack].setRegions (std::move (regions));
    repaint();
}

void TracksComponent::mouseUp (const juce::MouseEvent&)
{
    if (draggingTrack >= 0 && dragChangedSomething)
    {
        // 1. Remember how things were before the drag, so Ctrl+Z can undo it.
        pushUndoSnapshot (snapshotBeforeDrag);

        // 2. Like a new recording, the region you dropped wins: any region it now
        //    overlaps is trimmed or split around it, so they never play at once.
        auto& track = audioTracks[draggingTrack];
        const auto regions = track.getRegions();

        for (const auto& region : regions)
            if (region.id == draggingRegionId)
            {
                track.setRegions (AudioTrack::placeOnTop (regions, region, transport.bpm));
                break;
            }
    }

    draggingTrack = -1; // drag finished; the zoom can adjust again
    draggingRegionId = 0;
    dragMode = DragMode::none;
    dragChangedSomething = false;
    repaint();
}

void TracksComponent::mouseMove (const juce::MouseEvent& event)
{
    // The pointer shows what a drag will do: <-> at the edges (trim), a hand in the middle (move).
    auto pointer = juce::MouseCursor::NormalCursor;

    if (const auto hit = findRegionAt (event.getPosition()))
        pointer = getDragModeAt (hit->track, hit->region, event.getPosition()) == DragMode::move
                      ? juce::MouseCursor::DraggingHandCursor
                      : juce::MouseCursor::LeftRightResizeCursor;

    setMouseCursor (pointer);
}

//==============================================================================
// Editing

void TracksComponent::splitAtPlayhead()
{
    if (transport.isRecording)
        return;

    const double playhead = transport.currentPosition.load();

    // Which region do we split? The selected one if the playhead crosses it,
    // otherwise the first region (top track first) that the playhead crosses.
    int targetTrack = -1;
    int targetIndex = -1;

    for (int track = 0; track < audioTracks.size(); ++track)
    {
        const auto regions = audioTracks[track].getRegions();

        for (int i = 0; i < (int) regions.size(); ++i)
        {
            const auto& region = regions[(size_t) i];
            const double samplesPerBeat = transport.getSamplesPerBeat (region.clip->sampleRate);
            const bool crossesPlayhead = region.startBeat < playhead && playhead < region.getEndBeat (samplesPerBeat);

            if (crossesPlayhead && (targetTrack < 0 || region.id == selectedRegionId))
            {
                targetTrack = track;
                targetIndex = i;
            }
        }
    }

    if (targetTrack < 0)
        return; // the playhead isn't over any region

    auto regions = audioTracks[targetTrack].getRegions();
    auto& region = regions[(size_t) targetIndex];
    const double samplesPerBeat = transport.getSamplesPerBeat (region.clip->sampleRate);

    // Where to cut, in samples from the start of the region.
    const auto cut = (juce::int64) std::llround ((playhead - region.startBeat) * samplesPerBeat);
    if (cut <= 0 || cut >= region.length)
        return;

    saveUndoState();

    // The right-hand piece: a NEW region playing the same clip, from the cut onwards.
    AudioRegion rightPiece = region;
    rightPiece.id = AudioRegion::makeNewId();
    rightPiece.startBeat = region.startBeat + cut / samplesPerBeat;
    rightPiece.clipOffset = region.clipOffset + cut;
    rightPiece.length = region.length - cut;

    // The left-hand piece: the original region, made shorter.
    region.length = cut;

    regions.insert (regions.begin() + targetIndex + 1, rightPiece);
    selectedRegionId = rightPiece.id; // select the right half, ready to move or delete

    audioTracks[targetTrack].setRegions (std::move (regions));
    repaint();
}

void TracksComponent::deleteSelectedRegion()
{
    if (transport.isRecording || selectedRegionId == 0)
        return;

    saveUndoState();

    for (int track = 0; track < audioTracks.size(); ++track)
    {
        auto regions = audioTracks[track].getRegions();
        const auto removed = std::erase_if (regions, [this] (const AudioRegion& region) { return region.id == selectedRegionId; });

        if (removed > 0)
            audioTracks[track].setRegions (std::move (regions));
    }

    selectedRegionId = 0;
    repaint();
}
