#include "TimelineComponent.h"

namespace
{
    const juce::Colour rulerColour      { 0xff2b2d33 };
    const juce::Colour laneColour       { 0xff17181b };
    const juce::Colour gridColour       { 0xff26282d };
    const juce::Colour audioRegionColour{ 0xffe0a030 }; // amber, matching the Microphone track stripe
    const juce::Colour recordingColour  { 0xffe53935 };
}

TimelineComponent::TimelineComponent (Transport& transportToUse, AudioTrack& micTrackToUse, AudioRecorder& recorderToUse)
    : transport (transportToUse), micTrack (micTrackToUse), recorder (recorderToUse)
{
}

//==============================================================================
// Beats <-> pixels

double TimelineComponent::getPixelsPerBeat() const
{
    // Auto-zoom: show at least 8 bars, and zoom out as the song gets longer
    // (so everything always fits; scrolling and zooming come later).
    const double samplesPerBeat = transport.getSamplesPerBeat (recorder.getSampleRate());
    double contentEnd = transport.currentPosition.load();

    for (const auto& region : micTrack.getRegions())
        contentEnd = juce::jmax (contentEnd, region.getEndBeat (samplesPerBeat));

    if (recorder.isRecording())
        contentEnd = juce::jmax (contentEnd, transport.recordStartPosition.load()
                                                 + recorder.getLengthInSamples() / samplesPerBeat);

    const double beatsPerBar = transport.getQuarterNotesPerBar();
    const double visibleBars = juce::jmax (8.0, std::ceil (contentEnd / beatsPerBar) + 2.0);

    return juce::jmax (1, getWidth()) / (visibleBars * beatsPerBar);
}

// These use the zoom level worked out at the start of the last paint(), so
// clicks match exactly what's on screen.
float TimelineComponent::beatToX (double beat) const  { return (float) (beat * pixelsPerBeat); }
double TimelineComponent::xToBeat (float x) const     { return x / pixelsPerBeat; }

juce::Rectangle<int> TimelineComponent::getRulerArea() const
{
    return getLocalBounds().withHeight (TrackLayout::rulerHeight);
}

juce::Rectangle<int> TimelineComponent::getLaneArea (int trackIndex) const
{
    return { 0, TrackLayout::getTrackTop (trackIndex), getWidth(), TrackLayout::trackHeight };
}

//==============================================================================
// Drawing

void TimelineComponent::paint (juce::Graphics& g)
{
    // Work out the zoom once per redraw. While you're dragging a region we keep
    // the zoom still, otherwise the timeline would shift under your mouse.
    if (draggingRegionId == 0)
        pixelsPerBeat = getPixelsPerBeat();

    drawRuler (g);
    drawLanes (g);
    drawPlayhead (g);
}

void TimelineComponent::drawRuler (juce::Graphics& g)
{
    const auto ruler = getRulerArea();
    g.setColour (rulerColour);
    g.fillRoundedRectangle (ruler.toFloat(), 6.0f);

    const double beatsPerBar = transport.getQuarterNotesPerBar();
    const double beatsPerClick = transport.getQuarterNotesPerClick();
    const float barWidth = beatToX (beatsPerBar);

    // If bars are narrow, only number every 2nd or 4th bar so the labels don't overlap.
    const int labelEvery = barWidth >= 28.0f ? 1 : (barWidth >= 14.0f ? 2 : 4);

    g.setFont (juce::FontOptions (13.0f));

    for (int bar = 0; ; ++bar)
    {
        const float x = beatToX (bar * beatsPerBar);
        if (x > getWidth())
            break;

        // Bar line + number.
        g.setColour (juce::Colours::grey);
        g.fillRect (x, (float) ruler.getY() + 8.0f, 1.0f, (float) ruler.getHeight() - 8.0f);

        if (bar % labelEvery == 0)
        {
            g.setColour (juce::Colours::lightgrey);
            g.drawText (juce::String (bar + 1), juce::Rectangle<float> (x + 4.0f, 0.0f, 40.0f, (float) ruler.getHeight()),
                        juce::Justification::centredLeft);
        }

        // Small ticks for each beat (click) inside the bar, if there's room.
        if (beatToX (beatsPerClick) >= 6.0f)
        {
            g.setColour (juce::Colour (0xff55585f));
            for (int click = 1; click < transport.timeSigNumerator.load(); ++click)
            {
                const float tickX = beatToX (bar * beatsPerBar + click * beatsPerClick);
                g.fillRect (tickX, (float) ruler.getBottom() - 6.0f, 1.0f, 6.0f);
            }
        }
    }
}

void TimelineComponent::drawLanes (juce::Graphics& g)
{
    const double beatsPerBar = transport.getQuarterNotesPerBar();

    for (int track = 0; track < TrackLayout::numTracks; ++track)
    {
        const auto lane = getLaneArea (track);

        g.setColour (laneColour);
        g.fillRoundedRectangle (lane.toFloat(), 6.0f);

        // Faint bar lines, so you can see where bars fall.
        g.setColour (gridColour);
        for (int bar = 1; beatToX (bar * beatsPerBar) < getWidth(); ++bar)
            g.fillRect (beatToX (bar * beatsPerBar), (float) lane.getY(), 1.0f, (float) lane.getHeight());
    }

    // Track 0: Piano. It plays live for now.
    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText ("Live - play your keyboard", getLaneArea (0).reduced (12, 0), juce::Justification::centredLeft);

    // Track 1: Microphone. Its regions, or the one being recorded right now.
    const auto micLane = getLaneArea (1);

    if (recorder.isRecording())
    {
        drawRecordingRegion (g, micLane);
    }
    else
    {
        const auto regions = micTrack.getRegions();

        if (regions.empty())
        {
            g.setColour (juce::Colours::grey);
            g.drawText ("Click the ruler to pick a start bar, then press R to record",
                        micLane.reduced (12, 0), juce::Justification::centredLeft);
        }

        for (const auto& region : regions)
            drawAudioRegion (g, region, micLane);
    }
}

void TimelineComponent::drawAudioRegion (juce::Graphics& g, const AudioRegion& region, juce::Rectangle<int> lane)
{
    juce::ignoreUnused (lane);
    const double samplesPerBeat = transport.getSamplesPerBeat (region.clip->sampleRate);
    const auto box = getRegionBounds (region);
    const float left = box.getX();
    const float right = box.getRight();
    const bool selected = region.id == selectedRegionId;

    // The box: a translucent fill with a solid outline, like GarageBand.
    // The selected region is brighter, with a white outline.
    g.setColour (audioRegionColour.withAlpha (selected ? 0.5f : 0.25f));
    g.fillRoundedRectangle (box, 5.0f);
    g.setColour (selected ? juce::Colours::white : audioRegionColour);
    g.drawRoundedRectangle (box, 5.0f, selected ? 2.0f : 1.5f);

    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ("Microphone", box.reduced (6.0f, 2.0f), juce::Justification::topLeft);
    g.setColour (audioRegionColour.brighter (selected ? 0.4f : 0.0f));

    // The waveform: one vertical line per pixel, as tall as the loudest sound there.
    const double samplesPerPixel = samplesPerBeat / pixelsPerBeat;
    const float centreY = box.getCentreY() + 5.0f; // a bit lower, to leave room for the name
    const float maxHalfHeight = box.getHeight() * 0.38f;

    for (float x = juce::jmax (0.0f, left); x < juce::jmin (right, (float) getWidth()); x += 1.0f)
    {
        const auto first = region.clipOffset + (juce::int64) ((x - left) * samplesPerPixel);
        const auto last  = region.clipOffset + (juce::int64) ((x + 1.0f - left) * samplesPerPixel);
        const float halfHeight = juce::jmax (0.5f, juce::jmin (1.0f, region.clip->getPeakBetween (first, last)) * maxHalfHeight);
        g.fillRect (x, centreY - halfHeight, 1.0f, halfHeight * 2.0f);
    }
}

void TimelineComponent::drawRecordingRegion (juce::Graphics& g, juce::Rectangle<int> lane)
{
    const double samplesPerBeat = transport.getSamplesPerBeat (recorder.getSampleRate());
    const double startBeat = transport.recordStartPosition.load();
    const auto length = recorder.getLengthInSamples();
    const float left = beatToX (startBeat);
    const float right = beatToX (startBeat + length / samplesPerBeat);

    if (right <= left)
        return;

    const auto box = juce::Rectangle<float> (left, (float) lane.getY() + 4.0f,
                                             right - left, (float) lane.getHeight() - 8.0f);
    g.setColour (recordingColour.withAlpha (0.25f));
    g.fillRoundedRectangle (box, 5.0f);
    g.setColour (recordingColour);
    g.drawRoundedRectangle (box, 5.0f, 1.5f);

    const double samplesPerPixel = samplesPerBeat / pixelsPerBeat;
    const float maxHalfHeight = box.getHeight() * 0.4f;

    for (float x = left; x < juce::jmin (right, (float) getWidth()); x += 1.0f)
    {
        const auto first = (juce::int64) ((x - left) * samplesPerPixel);
        const auto last  = (juce::int64) ((x + 1.0f - left) * samplesPerPixel);
        const float halfHeight = juce::jmax (0.5f, juce::jmin (1.0f, recorder.getPeakBetween (first, last)) * maxHalfHeight);
        g.fillRect (x, box.getCentreY() - halfHeight, 1.0f, halfHeight * 2.0f);
    }
}

void TimelineComponent::drawPlayhead (juce::Graphics& g)
{
    const float x = beatToX (transport.currentPosition.load());
    if (x < 0.0f || x > (float) getWidth())
        return; // e.g. during the count-in, before bar 1

    // A white line through all the lanes, with a small triangle "handle" in the ruler.
    g.setColour (juce::Colours::white);
    g.fillRect (x - 0.75f, (float) TrackLayout::rulerHeight, 1.5f, (float) (getHeight() - TrackLayout::rulerHeight));

    juce::Path handle;
    handle.addTriangle (x - 6.0f, 14.0f, x + 6.0f, 14.0f, x, (float) TrackLayout::rulerHeight);
    g.fillPath (handle);
}

//==============================================================================
// Regions on screen

juce::Rectangle<float> TimelineComponent::getRegionBounds (const AudioRegion& region) const
{
    const auto lane = getLaneArea (1); // the Microphone lane
    const double samplesPerBeat = transport.getSamplesPerBeat (region.clip->sampleRate);
    const float left = beatToX (region.startBeat);
    const float right = beatToX (region.getEndBeat (samplesPerBeat));

    return { left, (float) lane.getY() + 4.0f, right - left, (float) lane.getHeight() - 8.0f };
}

std::optional<AudioRegion> TimelineComponent::findRegionAt (juce::Point<int> position) const
{
    const auto regions = micTrack.getRegions();

    // Search backwards: regions drawn last are on top, so they win.
    for (auto it = regions.rbegin(); it != regions.rend(); ++it)
        if (getRegionBounds (*it).contains (position.toFloat()))
            return *it;

    return std::nullopt; // "no region here"
}

double TimelineComponent::snapToGrid (double beat) const
{
    // Round to the nearest beat (click): quarter notes in x/4, eighth notes in x/8.
    const double beatsPerClick = transport.getQuarterNotesPerClick();
    return std::round (beat / beatsPerClick) * beatsPerClick;
}

//==============================================================================
// Mouse

void TimelineComponent::mouseDown (const juce::MouseEvent& event)
{
    // Ruler: move the playhead.
    if (getRulerArea().contains (event.getPosition()))
    {
        movePlayheadTo ((float) event.x);
        return;
    }

    if (transport.isRecording)
        return; // no editing in the middle of a recording

    // Lanes: select the region you clicked on (and get ready to drag it),
    // or clear the selection if you clicked an empty spot.
    if (const auto region = findRegionAt (event.getPosition()))
    {
        selectedRegionId = region->id;
        draggingRegionId = region->id;
        dragStartBeat = region->startBeat;
    }
    else
    {
        selectedRegionId = 0;
    }

    repaint();
}

void TimelineComponent::mouseDrag (const juce::MouseEvent& event)
{
    // Dragging along the ruler "scrubs" the playhead.
    if (getRulerArea().contains (event.getMouseDownPosition()))
    {
        movePlayheadTo ((float) event.x);
        return;
    }

    if (draggingRegionId == 0)
        return;

    // How far has the mouse moved since the click, in beats?
    double newStart = dragStartBeat + event.getDistanceFromDragStartX() / pixelsPerBeat;

    // Snap to the beat grid, unless you're holding Alt (for fine adjustments).
    if (! event.mods.isAltDown())
        newStart = snapToGrid (newStart);

    newStart = juce::jmax (0.0, newStart); // can't go before bar 1

    // Update the region on the track. (The audio thread hears the change on its next block.)
    auto regions = micTrack.getRegions();
    for (auto& region : regions)
        if (region.id == draggingRegionId)
            region.startBeat = newStart;

    micTrack.setRegions (std::move (regions));
    repaint();
}

void TimelineComponent::mouseUp (const juce::MouseEvent&)
{
    draggingRegionId = 0; // drag finished; the zoom can adjust again
    repaint();
}

void TimelineComponent::mouseMove (const juce::MouseEvent& event)
{
    // A hand over regions tells you "you can drag this".
    setMouseCursor (findRegionAt (event.getPosition()) ? juce::MouseCursor::DraggingHandCursor
                                                        : juce::MouseCursor::NormalCursor);
}

void TimelineComponent::movePlayheadTo (float x)
{
    if (transport.isRecording)
        return; // don't move the playhead in the middle of a recording

    // Snap to the nearest beat, so takes always start neatly on the grid.
    const double beat = juce::jmax (0.0, snapToGrid (xToBeat (x)));

    transport.startPosition = beat;

    if (transport.isPlaying)
        transport.jumpRequest = beat;   // the audio thread will jump there on its next block
    else
        transport.currentPosition = beat;

    repaint();
}
