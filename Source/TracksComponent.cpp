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
                                  AudioTrackList& audioTracksToUse, AudioRecorder& recorderToUse,
                                  MidiTrack& pianoTrackToUse, MidiRecorder& midiRecorderToUse)
    : transport (transportToUse), view (viewToUse), audioTracks (audioTracksToUse), recorder (recorderToUse),
      pianoTrack (pianoTrackToUse), midiRecorder (midiRecorderToUse)
{
    addAndMakeVisible (pianoHeader);
    pianoHeader.setTrack ("Piano", "Simple Keys  -  MIDI track", midiTrackColour);
    pianoHeader.onClick = [this] { setRecordTrack (TrackLayout::pianoTrack); };
    pianoHeader.muteButton.onClick = [this] { pianoTrack.muted = pianoHeader.muteButton.getToggleState(); notifySongChanged(); };
    pianoHeader.soloButton.onClick = [this] { pianoTrack.soloed = pianoHeader.soloButton.getToggleState(); notifySongChanged(); };

    for (int i = 0; i < AudioTrackList::maxTracks; ++i)
    {
        auto& header = audioHeaders[(size_t) i];
        addChildComponent (header); // hidden until the track exists
        header.onClick = [this, i] { setRecordTrack (i); };
        header.volumeSlider.setDoubleClickReturnValue (true, 1.0);
        header.volumeSlider.onValueChange = [this, i]
        {
            audioTracks[i].volume = (float) audioHeaders[(size_t) i].volumeSlider.getValue();
            notifySongChanged();
        };
        header.muteButton.onClick = [this, i]
        {
            audioTracks[i].muted = audioHeaders[(size_t) i].muteButton.getToggleState();
            notifySongChanged();
        };
        header.soloButton.onClick = [this, i]
        {
            audioTracks[i].soloed = audioHeaders[(size_t) i].soloButton.getToggleState();
            notifySongChanged();
        };
        header.onRightClick = [this, i]
        {
            juce::PopupMenu menu;
            menu.addItem ("Delete Track", audioTracks.size() > 1 && ! transport.isRecording,
                          false, [this, i] { deleteAudioTrack (i); });
            menu.showMenuAsync (juce::PopupMenu::Options());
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

    TrackState fresh; // volume 1, not muted, knobs at normal, no regions
    fresh.id = nextTrackId++;
    fresh.name = makeNewTrackName();

    // Set the track up FIRST, then increase the count, so the audio thread
    // never sees a half-ready track.
    setTrackState (index, fresh);
    audioTracks.count = index + 1;
    audioHeaders[(size_t) index].setVisible (true);

    setRecordTrack (index); // a new track is usually where you want to record next
    refreshTrackHeaders();
}

void TracksComponent::deleteAudioTrack (int trackIndex)
{
    if (transport.isRecording || audioTracks.size() <= 1 || trackIndex < 0 || trackIndex >= audioTracks.size())
        return;

    saveUndoState(); // Ctrl+Z brings the track back, regions, knobs and all

    auto tracks = takeSnapshot().tracks;
    tracks.erase (tracks.begin() + trackIndex);
    setAllTracks (tracks); // the tracks below move up one row

    // Keep the same track selected (it may have moved up a row). If the deleted
    // track was the selected one, the track that took its place is selected.
    if (recordTrackIndex != TrackLayout::pianoTrack)
    {
        if (recordTrackIndex > trackIndex || recordTrackIndex >= audioTracks.size())
            --recordTrackIndex;
        setRecordTrack (juce::jmax (0, recordTrackIndex));
    }

    selectedRegionId = 0;
    refreshTrackHeaders();
    repaint();
}

juce::String TracksComponent::makeNewTrackName() const
{
    // The lowest number that isn't used yet: delete "Audio 2", and the next new track is "Audio 2" again.
    for (int number = 1;; ++number)
    {
        const auto name = "Audio " + juce::String (number);
        bool used = false;
        for (int i = 0; i < audioTracks.size(); ++i)
            used = used || audioTracks[i].name == name;
        if (! used)
            return name;
    }
}

TracksComponent::TrackState TracksComponent::getTrackState (int trackIndex) const
{
    const auto& track = audioTracks[trackIndex];
    return { track.id, track.name, track.volume.load(), track.muted.load(), track.soloed.load(),
             track.effects.getAllKnobs(), track.getRegions() };
}

void TracksComponent::setTrackState (int trackIndex, const TrackState& state)
{
    auto& track = audioTracks[trackIndex];
    track.id = state.id;
    track.name = state.name;
    track.volume = state.volume;
    track.muted = state.muted;
    track.soloed = state.soloed;
    track.effects.setAllKnobs (state.knobs);
    track.setRegions (state.regions);

    // dontSendNotification: we're SHOWING the settings, not changing them.
    auto& header = audioHeaders[(size_t) trackIndex];
    header.setTrack (state.name, "Audio track  -  click to record here", audioTrackColour);
    header.volumeSlider.setValue (state.volume, juce::dontSendNotification);
    header.muteButton.setToggleState (state.muted, juce::dontSendNotification);
    header.soloButton.setToggleState (state.soloed, juce::dontSendNotification);
}

void TracksComponent::setAllTracks (const std::vector<TrackState>& tracks)
{
    // Hide the tracks from the audio thread while they're rearranged, so it never
    // plays a track that's half moved. (At most one block of the tracks is skipped.)
    audioTracks.count = 0;

    const int numTracks = juce::jmin ((int) tracks.size(), (int) AudioTrackList::maxTracks);
    for (int i = 0; i < numTracks; ++i)
        setTrackState (i, tracks[(size_t) i]);
    for (int i = numTracks; i < AudioTrackList::maxTracks; ++i)
        audioTracks[i].setRegions ({}); // an unused slot stays silent

    audioTracks.count = numTracks;

    if (onTracksRearranged)
        onTracksRearranged();
}

void TracksComponent::setRecordTrack (int trackIndex)
{
    if (transport.isRecording)
        return; // can't switch tracks in the middle of a recording

    recordTrackIndex = trackIndex;

    pianoHeader.setRecordTarget (recordTrackIndex == TrackLayout::pianoTrack);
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
    {
        const auto state = getTrackState (i);
        tracks.push_back ({ state.name, state.volume, state.regions, state.knobs, state.muted, state.soloed });
    }

    return tracks;
}

void TracksComponent::setSongTracks (const SongState& song)
{
    pianoTrack.setRegions (song.pianoRegions);
    pianoTrack.muted = song.pianoMuted;
    pianoTrack.soloed = song.pianoSoloed;
    pianoHeader.muteButton.setToggleState (song.pianoMuted, juce::dontSendNotification);
    pianoHeader.soloButton.setToggleState (song.pianoSoloed, juce::dontSendNotification);

    std::vector<TrackState> tracks;
    nextTrackId = 1;
    for (const auto& loaded : song.tracks)
        tracks.push_back ({ nextTrackId++, loaded.name, loaded.volume, loaded.muted, loaded.soloed,
                            loaded.smartControls, loaded.regions });

    if (tracks.empty()) // (a song always has at least one audio track)
        tracks.push_back ({ nextTrackId++, "Audio 1" });

    setAllTracks (tracks);

    // A different song: the old undo history doesn't apply to it any more.
    undoStack.clear();
    redoStack.clear();
    selectedRegionId = 0;
    recordTrackIndex = 0;
    setRecordTrack (0);
    refreshTrackHeaders();
}

//==============================================================================
// Dropping audio files

bool TracksComponent::isInterestedInFileDrag (const juce::StringArray& files)
{
    if (transport.isRecording)
        return false;

    for (const auto& path : files)
        if (AudioImport::canImport (juce::File (path)))
            return true;

    return false;
}

std::optional<TracksComponent::DropTarget> TracksComponent::getDropTarget (int x, int y) const
{
    if (x < TrackLayout::laneLeft)
        return std::nullopt;

    // Which track? An audio lane, or anywhere below the last one = a new track.
    int track = getAudioTrackAt (y);
    if (track < 0 && y >= getLaneArea (audioTracks.size()).getBottom())
        track = audioTracks.size();
    if (track < 0 || track >= AudioTrackList::maxTracks)
        return std::nullopt; // the Piano lane (MIDI only), or no room for another track

    // Snap to the nearest beat.
    const double beat = juce::jmax (0.0, std::round (view.xToBeat ((float) (x - TrackLayout::laneLeft))));
    return DropTarget { track, beat };
}

void TracksComponent::fileDragMove (const juce::StringArray&, int x, int y)
{
    const auto target = getDropTarget (x, y);
    const bool changed = target.has_value() != dropHighlight.has_value()
                          || (target && (target->track != dropHighlight->track || target->beat != dropHighlight->beat));
    if (changed)
    {
        dropHighlight = target;
        repaint();
    }
}

void TracksComponent::fileDragExit (const juce::StringArray&)
{
    dropHighlight.reset();
    repaint();
}

void TracksComponent::filesDropped (const juce::StringArray& paths, int x, int y)
{
    const auto target = getDropTarget (x, y);
    dropHighlight.reset();
    repaint();

    juce::Array<juce::File> files;
    for (const auto& path : paths)
        if (AudioImport::canImport (juce::File (path)))
            files.add (juce::File (path));

    if (target && ! files.isEmpty() && onFilesDropped)
        onFilesDropped (files, target->track, target->beat);
}

void TracksComponent::addImportedClips (const std::vector<std::pair<juce::String, std::shared_ptr<const AudioClip>>>& clips,
                                        int trackIndex, double startBeat)
{
    if (clips.empty() || transport.isRecording)
        return;

    saveUndoState(); // one Ctrl+Z takes the whole drop back off (and any tracks it added)

    int track = juce::jmax (0, trackIndex);
    for (const auto& [name, clip] : clips)
    {
        while (track >= audioTracks.size() && audioTracks.size() < AudioTrackList::maxTracks)
            addAudioTrack();
        if (track >= audioTracks.size())
            break; // all 8 tracks are full

        AudioRegion region;
        region.name = name;
        region.clip = clip;
        region.startBeat = startBeat;
        region.length = clip->getLength();
        audioTracks[track].addRegionOnTop (region, transport.bpm);
        ++track;
    }

    setRecordTrack (juce::jmax (0, trackIndex) < audioTracks.size() ? juce::jmax (0, trackIndex) : 0);
    repaint();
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
    for (int track = 0; track < audioTracks.size(); ++track)
        snapshot.tracks.push_back (getTrackState (track));

    snapshot.pianoRegions = pianoTrack.getRegions();
    return snapshot;
}

void TracksComponent::restoreSnapshot (const Snapshot& snapshot)
{
    // Undo is for EDITS: regions, and adding or deleting tracks. Knobs, volume,
    // mute and solo aren't undo steps, so a track that still exists keeps its
    // current settings. Only a track that comes BACK (undoing a delete) gets the
    // settings it had in the snapshot.
    const auto current = takeSnapshot().tracks;
    auto tracks = snapshot.tracks;

    for (auto& track : tracks)
        for (const auto& now : current)
            if (now.id == track.id)
            {
                auto regions = std::move (track.regions);
                track = now;
                track.regions = std::move (regions);
            }

    setAllTracks (tracks);
    pianoTrack.setRegions (snapshot.pianoRegions);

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

juce::Rectangle<float> TracksComponent::getMidiRegionBounds (const MidiRegion& region) const
{
    const auto lane = getLaneArea (0); // the Piano track is row 0
    const float left = beatToX (region.startBeat);
    const float right = beatToX (region.getEndBeat());

    return { left, (float) lane.getY() + 4.0f, right - left, (float) lane.getHeight() - 8.0f };
}

std::optional<MidiRegion> TracksComponent::findMidiRegionAt (juce::Point<int> position) const
{
    const auto lane = getLaneArea (0);
    if (position.y < lane.getY() || position.y >= lane.getBottom())
        return std::nullopt;

    const auto regions = pianoTrack.getRegions();

    for (auto it = regions.rbegin(); it != regions.rend(); ++it)
        if (getMidiRegionBounds (*it).contains (position.toFloat()))
            return *it;

    return std::nullopt;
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

TracksComponent::DragMode TracksComponent::getDragModeAt (juce::Rectangle<float> box, juce::Point<int> position) const
{
    // Grabbing within a few pixels of an edge trims; anywhere else in the box moves.
    // (On tiny regions the edge zones shrink, so there's always some middle left to grab.)
    const float edgeZone = juce::jmin (6.0f, box.getWidth() / 4.0f);
    const auto x = (float) position.x;

    // The top-right corner (like GarageBand): drag it to loop the region.
    if (x > box.getRight() - juce::jmax (edgeZone, 10.0f) && (float) position.y < box.getY() + 14.0f)
        return DragMode::loop;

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

    // Row 0: the Piano track.
    const auto pianoRegions = pianoTrack.getRegions();

    if (pianoRegions.empty() && ! midiRecorder.isRecording())
    {
        g.setColour (juce::Colours::grey);
        g.setFont (juce::FontOptions (14.0f));
        g.drawText (recordTrackIndex == TrackLayout::pianoTrack
                        ? "Press R to record your keyboard here"
                        : "Your keyboard plays live  -  click here to record it",
                    getLaneArea (0).reduced (12, 0), juce::Justification::centredLeft);
    }

    for (const auto& region : pianoRegions)
        drawMidiRegion (g, region);

    if (midiRecorder.isRecording())
        drawMidiRecording (g);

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

    // Loop-dragging: outlines where the repeats will go.
    if (loopEndBeat)
    {
        const int row = draggingTrack == TrackLayout::pianoTrack ? 0 : draggingTrack + 1;
        const auto lane = getLaneArea (row).toFloat().reduced (0.0f, 4.0f);
        const double length = getDraggedRegionLengthInBeats();
        const auto colour = draggingTrack == TrackLayout::pianoTrack ? midiTrackColour : audioTrackColour;

        for (double start = getDraggedRegionEndBeat(); start < *loopEndBeat - 1.0e-6 && length > 0.0; start += length)
        {
            const float left = beatToX (start), right = beatToX (juce::jmin (start + length, *loopEndBeat));
            const auto box = juce::Rectangle<float> (left, lane.getY(), right - left, lane.getHeight()).reduced (1.0f, 0.0f);
            g.setColour (colour.withAlpha (0.15f));
            g.fillRoundedRectangle (box, 6.0f);
            g.setColour (colour.withAlpha (0.8f));
            g.drawRoundedRectangle (box, 6.0f, 1.5f);
        }
    }

    // Dragging files over the tracks: show where they'd land.
    if (dropHighlight)
    {
        const auto lane = getLaneArea (dropHighlight->track + 1).toFloat();
        g.setColour (audioTrackColour.withAlpha (0.25f));
        g.fillRect (lane.withLeft (beatToX (dropHighlight->beat)));
        g.setColour (audioTrackColour);
        g.drawRect (lane, 2.0f);
        g.fillRect (juce::Rectangle<float> (beatToX (dropHighlight->beat) - 1.0f, lane.getY(), 3.0f, lane.getHeight()));

        if (dropHighlight->track >= audioTracks.size())
        {
            g.setFont (juce::FontOptions (15.0f));
            g.drawText ("Drop here for a new track", lane.reduced (12.0f, 0.0f).withLeft (beatToX (dropHighlight->beat) + 12.0f),
                        juce::Justification::centredLeft);
        }
    }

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

    if (const auto midiHit = findMidiRegionAt (event.getPosition()))
    {
        // Clicked a Piano region: select it, and get ready to move or trim it.
        selectedRegionId = midiHit->id;
        isDraggingRegion = true;
        draggingTrack = TrackLayout::pianoTrack;
        draggingRegionId = midiHit->id;
        dragMode = getDragModeAt (getMidiRegionBounds (*midiHit), event.getPosition());
        midiRegionBeforeDrag = *midiHit;
        snapshotBeforeDrag = takeSnapshot(); // kept for undo, in case this click turns into a drag
        dragChangedSomething = false;
        setRecordTrack (TrackLayout::pianoTrack);
    }
    else if (const auto hit = findRegionAt (event.getPosition()))
    {
        // Clicked an audio region: the same.
        selectedRegionId = hit->region.id;
        isDraggingRegion = true;
        draggingTrack = hit->track;
        draggingRegionId = hit->region.id;
        dragMode = getDragModeAt (getRegionBounds (hit->track, hit->region), event.getPosition());
        regionBeforeDrag = hit->region;
        snapshotBeforeDrag = takeSnapshot();
        dragChangedSomething = false;
        setRecordTrack (hit->track);
    }
    else
    {
        // Clicked an empty spot: clear the selection. Clicking a lane also
        // makes that track the record track.
        selectedRegionId = 0;
        const auto pianoLane = getLaneArea (0);

        if (const int track = getAudioTrackAt (event.y); track >= 0)
            setRecordTrack (track);
        else if (event.y >= pianoLane.getY() && event.y < pianoLane.getBottom())
            setRecordTrack (TrackLayout::pianoTrack);
    }

    repaint();
}

void TracksComponent::mouseDrag (const juce::MouseEvent& event)
{
    if (! isDraggingRegion)
        return;

    if (dragMode == DragMode::loop)
    {
        // Don't change anything yet: just show where the repeats would go.
        const double dragBeats = event.getDistanceFromDragStartX() / view.pixelsPerBeat;
        double end = getDraggedRegionEndBeat() + dragBeats;
        if (! event.mods.isAltDown())
            end = transport.snapToGrid (end);

        if (end > getDraggedRegionEndBeat() + 1.0e-6)
            loopEndBeat = end;
        else
            loopEndBeat.reset();

        repaint();
        return;
    }

    if (draggingTrack == TrackLayout::pianoTrack)
        dragMidiRegion (event);
    else
        dragAudioRegion (event);
}

void TracksComponent::dragMidiRegion (const juce::MouseEvent& event)
{
    // The same three drags as audio (see dragAudioRegion), but simpler: MIDI
    // regions are measured in beats already, so there's no converting to samples.
    const auto& before = midiRegionBeforeDrag;
    constexpr double minimumLength = 1.0 / 8.0; // a 32nd note
    const bool snap = ! event.mods.isAltDown();
    const double dragBeats = event.getDistanceFromDragStartX() / view.pixelsPerBeat;
    const auto snapped = [&] (double beat) { return snap ? transport.snapToGrid (beat) : beat; };

    MidiRegion changed = before;

    if (dragMode == DragMode::move)
    {
        changed.startBeat = juce::jmax (0.0, snapped (before.startBeat + dragBeats));
    }
    else if (dragMode == DragMode::trimEnd)
    {
        // The right edge can go past the last note (you just get some empty space).
        changed.length = juce::jmax (minimumLength, snapped (before.getEndBeat() + dragBeats) - before.startBeat);
    }
    else if (dragMode == DragMode::trimStart)
    {
        // Move the left edge, keeping every note where it is in time.
        const double shift = juce::jlimit (-juce::jmin (before.contentOffset, before.startBeat), // not before the recording, or bar 1
                                           before.length - minimumLength,
                                           snapped (before.startBeat + dragBeats) - before.startBeat);
        changed.startBeat = before.startBeat + shift;
        changed.contentOffset = before.contentOffset + shift;
        changed.length = before.length - shift;
    }

    if (changed.startBeat != before.startBeat || changed.length != before.length)
        dragChangedSomething = true;

    auto regions = pianoTrack.getRegions();
    for (auto& region : regions)
        if (region.id == draggingRegionId)
            region = changed;

    pianoTrack.setRegions (std::move (regions));
    repaint();
}

void TracksComponent::dragAudioRegion (const juce::MouseEvent& event)
{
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
    if (isDraggingRegion && dragMode == DragMode::loop && loopEndBeat)
        placeLoopRepeats();
    loopEndBeat.reset();

    if (isDraggingRegion && dragChangedSomething)
    {
        // 1. Remember how things were before the drag, so Ctrl+Z can undo it.
        pushUndoSnapshot (snapshotBeforeDrag);

        // 2. Like a new recording, the region you dropped wins: any region it now
        //    overlaps is trimmed or split around it, so they never play at once.
        if (draggingTrack == TrackLayout::pianoTrack)
        {
            const auto regions = pianoTrack.getRegions();
            for (const auto& region : regions)
                if (region.id == draggingRegionId)
                    pianoTrack.setRegions (MidiTrack::placeOnTop (regions, region));
        }
    }

    if (isDraggingRegion && dragChangedSomething && draggingTrack != TrackLayout::pianoTrack)
    {
        auto& track = audioTracks[draggingTrack];
        const auto regions = track.getRegions();

        for (const auto& region : regions)
            if (region.id == draggingRegionId)
            {
                track.setRegions (AudioTrack::placeOnTop (regions, region, transport.bpm));
                break;
            }
    }

    isDraggingRegion = false; // drag finished; the zoom can adjust again
    draggingRegionId = 0;
    dragMode = DragMode::none;
    dragChangedSomething = false;
    repaint();
}

//==============================================================================
// Loop-dragging (the top-right corner of a region)

double TracksComponent::getDraggedRegionLengthInBeats() const
{
    if (draggingTrack == TrackLayout::pianoTrack)
        return midiRegionBeforeDrag.length;

    return (double) regionBeforeDrag.length / transport.getSamplesPerBeat (regionBeforeDrag.clip->sampleRate);
}

double TracksComponent::getDraggedRegionEndBeat() const
{
    if (draggingTrack == TrackLayout::pianoTrack)
        return midiRegionBeforeDrag.getEndBeat();

    return regionBeforeDrag.getEndBeat (transport.getSamplesPerBeat (regionBeforeDrag.clip->sampleRate));
}

void TracksComponent::placeLoopRepeats()
{
    // The repeats are ordinary copies placed back to back (they share the
    // original's audio or notes, so they cost nothing). The last one is cut
    // short where you let go. One Ctrl+Z removes them all.
    const double length = getDraggedRegionLengthInBeats();
    if (length <= 0.0)
        return;

    saveUndoState();

    for (double start = getDraggedRegionEndBeat(); start < *loopEndBeat - 1.0e-6; start += length)
    {
        const double thisLength = juce::jmin (length, *loopEndBeat - start);

        if (draggingTrack == TrackLayout::pianoTrack)
        {
            auto copy = midiRegionBeforeDrag;
            copy.id = AudioRegion::makeNewId();
            copy.startBeat = start;
            copy.length = thisLength;
            pianoTrack.addRegionOnTop (copy);
        }
        else
        {
            auto copy = regionBeforeDrag;
            copy.id = AudioRegion::makeNewId();
            copy.startBeat = start;
            copy.length = juce::jmin (regionBeforeDrag.length,
                                      (juce::int64) std::llround (thisLength * transport.getSamplesPerBeat (copy.clip->sampleRate)));
            audioTracks[draggingTrack].addRegionOnTop (copy, transport.bpm);
        }
    }
}

void TracksComponent::mouseMove (const juce::MouseEvent& event)
{
    // The pointer shows what a drag will do: <-> at the edges (trim), a hand in the middle (move).
    auto pointer = juce::MouseCursor::NormalCursor;

    std::optional<juce::Rectangle<float>> box;

    if (const auto midiHit = findMidiRegionAt (event.getPosition()))
        box = getMidiRegionBounds (*midiHit);
    else if (const auto hit = findRegionAt (event.getPosition()))
        box = getRegionBounds (hit->track, hit->region);

    if (box)
    {
        const auto mode = getDragModeAt (*box, event.getPosition());
        pointer = mode == DragMode::move ? juce::MouseCursor::DraggingHandCursor
                : mode == DragMode::loop ? juce::MouseCursor::CopyingCursor // the "+" pointer: repeat it
                                         : juce::MouseCursor::LeftRightResizeCursor;
    }

    setMouseCursor (pointer);
}

//==============================================================================
// Editing

void TracksComponent::splitAtPlayhead()
{
    if (transport.isRecording)
        return;

    const double playhead = transport.currentPosition.load();

    // A Piano region? (If one is selected and under the playhead, that's the one.)
    if (splitMidiRegionAtPlayhead (playhead))
        return;

    // Which audio region do we split? The selected one if the playhead crosses it,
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

void TracksComponent::copySelectedRegion()
{
    if (selectedRegionId == 0)
        return;

    if (const auto midi = getSelectedMidiRegion())
    {
        copiedMidiRegion = midi;
        copiedAudioRegion.reset();
        return;
    }

    for (int track = 0; track < audioTracks.size(); ++track)
        for (const auto& region : audioTracks[track].getRegions())
            if (region.id == selectedRegionId)
            {
                copiedAudioRegion = region;
                copiedMidiRegion.reset();
                return;
            }
}

void TracksComponent::placeCopy (int track, double startBeat)
{
    if (transport.isRecording)
        return;

    saveUndoState();

    if (copiedMidiRegion)
    {
        auto copy = *copiedMidiRegion;
        copy.id = AudioRegion::makeNewId(); // a copy is a new region with its own ID
        copy.startBeat = startBeat;
        pianoTrack.addRegionOnTop (copy);
        selectedRegionId = copy.id;
    }
    else if (copiedAudioRegion && track >= 0 && track < audioTracks.size())
    {
        auto copy = *copiedAudioRegion;
        copy.id = AudioRegion::makeNewId();
        copy.startBeat = startBeat;
        audioTracks[track].addRegionOnTop (copy, transport.bpm);
        selectedRegionId = copy.id;
    }

    repaint();
}

void TracksComponent::pasteAtPlayhead()
{
    if (! copiedAudioRegion && ! copiedMidiRegion)
        return;

    // Audio goes onto the selected audio track (or track 1 if the Piano is selected).
    const int track = recordTrackIndex == TrackLayout::pianoTrack ? 0 : recordTrackIndex;
    placeCopy (track, transport.currentPosition.load());
}

void TracksComponent::duplicateSelectedRegion()
{
    if (selectedRegionId == 0)
        return;

    // Remember what was on the clipboard, so Duplicate doesn't replace your copy.
    const auto savedAudio = copiedAudioRegion;
    const auto savedMidi = copiedMidiRegion;
    copySelectedRegion();

    if (copiedMidiRegion)
    {
        placeCopy (TrackLayout::pianoTrack, copiedMidiRegion->getEndBeat());
    }
    else if (copiedAudioRegion)
    {
        const double samplesPerBeat = copiedAudioRegion->clip->sampleRate * 60.0 / transport.bpm;
        for (int track = 0; track < audioTracks.size(); ++track)
            for (const auto& region : audioTracks[track].getRegions())
                if (region.id == copiedAudioRegion->id)
                {
                    placeCopy (track, region.getEndBeat (samplesPerBeat));
                    track = audioTracks.size(); // done
                    break;
                }
    }

    copiedAudioRegion = savedAudio;
    copiedMidiRegion = savedMidi;
}

void TracksComponent::deleteSelectedRegion()
{
    if (transport.isRecording || selectedRegionId == 0)
        return;

    saveUndoState();

    auto pianoRegions = pianoTrack.getRegions();
    if (std::erase_if (pianoRegions, [this] (const MidiRegion& region) { return region.id == selectedRegionId; }) > 0)
        pianoTrack.setRegions (std::move (pianoRegions));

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

bool TracksComponent::splitMidiRegionAtPlayhead (double playhead)
{
    auto regions = pianoTrack.getRegions();

    // If the SELECTED region is an audio region under the playhead, it wins:
    // leave it to the audio code.
    for (int track = 0; track < audioTracks.size(); ++track)
        for (const auto& audioRegion : audioTracks[track].getRegions())
            if (audioRegion.id == selectedRegionId && audioRegion.startBeat < playhead
                 && playhead < audioRegion.getEndBeat (transport.getSamplesPerBeat (audioRegion.clip->sampleRate)))
                return false;

    // Otherwise: the selected Piano region if the playhead crosses it, or else
    // the first Piano region it crosses.
    int target = -1;

    for (int i = 0; i < (int) regions.size(); ++i)
    {
        const auto& region = regions[(size_t) i];
        if (region.startBeat < playhead && playhead < region.getEndBeat()
             && (target < 0 || region.id == selectedRegionId))
            target = i;
    }

    if (target < 0)
        return false;

    saveUndoState();

    auto& region = regions[(size_t) target];
    const double cut = playhead - region.startBeat;

    MidiRegion rightPiece = region;
    rightPiece.id = AudioRegion::makeNewId();
    rightPiece.startBeat = playhead;
    rightPiece.contentOffset = region.contentOffset + cut;
    rightPiece.length = region.length - cut;
    region.length = cut;

    regions.insert (regions.begin() + target + 1, rightPiece);
    selectedRegionId = rightPiece.id;

    pianoTrack.setRegions (std::move (regions));
    repaint();
    return true;
}

//==============================================================================
// Drawing MIDI

void TracksComponent::drawMidiRegion (juce::Graphics& g, const MidiRegion& region)
{
    const auto box = getMidiRegionBounds (region);
    const bool selected = region.id == selectedRegionId;

    g.setColour (midiTrackColour.withAlpha (selected ? 0.5f : 0.25f));
    g.fillRoundedRectangle (box, 5.0f);
    g.setColour (selected ? juce::Colours::white : midiTrackColour);
    g.drawRoundedRectangle (box, 5.0f, selected ? 2.0f : 1.5f);

    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText (region.name, box.reduced (6.0f, 2.0f), juce::Justification::topLeft);

    drawNotes (g, box, region, midiTrackColour.brighter (selected ? 0.6f : 0.3f));
}

void TracksComponent::drawMidiRecording (juce::Graphics& g)
{
    const auto lane = getLaneArea (0);
    const double startBeat = midiRecorder.getStartBeat();
    const double endBeat = midiRecorder.getEndBeat();
    const float left = beatToX (startBeat);
    const float right = beatToX (endBeat);

    if (right <= left)
        return;

    const auto box = juce::Rectangle<float> (left, (float) lane.getY() + 4.0f, right - left, (float) lane.getHeight() - 8.0f);
    g.setColour (laneColour); // hide what's underneath (it's about to be replaced)
    g.fillRoundedRectangle (box, 5.0f);
    g.setColour (recordingColour.withAlpha (0.25f));
    g.fillRoundedRectangle (box, 5.0f);
    g.setColour (recordingColour);
    g.drawRoundedRectangle (box, 5.0f, 1.5f);

    // Show the notes so far, as a temporary region.
    MidiRegion recording;
    recording.notes = std::make_shared<const MidiNotes> (midiRecorder.getNotes());
    recording.startBeat = startBeat;
    recording.length = endBeat - startBeat;
    drawNotes (g, box, recording, recordingColour.brighter (0.3f));
}

void TracksComponent::drawNotes (juce::Graphics& g, juce::Rectangle<float> box, const MidiRegion& region, juce::Colour colour)
{
    // A mini piano roll: one small bar per note. Higher notes are drawn higher up,
    // scaled so the lowest and highest notes in view fit the box.
    const auto isInRegion = [&region] (const MidiNote& note)
    {
        return note.startBeat >= region.contentOffset && note.startBeat < region.contentOffset + region.length;
    };

    int lowest = 127, highest = 0;
    for (const auto& note : *region.notes)
        if (isInRegion (note) && ! note.isPedal())
        {
            lowest = juce::jmin (lowest, note.noteNumber);
            highest = juce::jmax (highest, note.noteNumber);
        }

    // Show at least an octave, so a few notes don't look huge.
    const int range = juce::jmax (12, highest - lowest + 1);
    lowest = juce::jmax (0, (lowest + highest) / 2 - range / 2);

    const auto area = box.reduced (4.0f).withTrimmedTop (12.0f).withTrimmedBottom (3.0f); // room for the name and pedal line
    const float rowHeight = area.getHeight() / (float) range;

    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (box.toNearestInt()); // nothing draws outside the region

    for (const auto& note : *region.notes)
    {
        if (! isInRegion (note))
            continue;

        const float x = beatToX (region.getNoteStart (note)); // where it PLAYS (after quantize)
        const float width = juce::jmax (2.0f, (float) (note.lengthInBeats * view.pixelsPerBeat));

        if (note.isPedal())
        {
            // Sustain pedal: a thin line along the bottom while it's held down.
            g.setColour (colour.withAlpha (0.6f));
            g.fillRect (x, box.getBottom() - 4.0f, width, 2.0f);
            continue;
        }

        const float y = area.getBottom() - (float) (note.noteNumber - lowest + 1) * rowHeight;
        g.setColour (colour);
        g.fillRect (x, y, width, juce::jmax (1.5f, rowHeight - 1.0f));
    }
}

//==============================================================================
// Quantize

std::optional<MidiRegion> TracksComponent::getSelectedMidiRegion() const
{
    for (const auto& region : pianoTrack.getRegions())
        if (region.id == selectedRegionId)
            return region;

    return std::nullopt;
}

void TracksComponent::setSelectedRegionQuantize (double grid, float strength)
{
    const auto selected = getSelectedMidiRegion();
    if (transport.isRecording || ! selected
         || (selected->quantizeGrid == grid && selected->quantizeStrength == strength))
        return;

    saveUndoState();

    // Only the region's SETTINGS change. Its notes stay exactly as you played
    // them, which is why switching from 1/8 to 1/16 (or back to Off) is lossless.
    auto regions = pianoTrack.getRegions();
    for (auto& region : regions)
        if (region.id == selectedRegionId)
        {
            region.quantizeGrid = grid;
            region.quantizeStrength = strength;
        }

    pianoTrack.setRegions (std::move (regions));
    repaint();
}
