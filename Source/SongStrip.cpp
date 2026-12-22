#include "SongStrip.h"
#include "Theme.h"

namespace
{
    constexpr int barWidth = 2, barGap = 1; // the shape is drawn as thin upright bars
}

SongStrip::SongStrip (Transport& transportToUse) : transport (transportToUse)
{
    setTitle ("Song position");
    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
}

void SongStrip::setSong (const std::vector<SongShape::Track>& tracks, int selectedTrack,
                         const juce::String& selectedName, juce::Colour selectedColour)
{
    const double bpm = transport.bpm, beatsPerBar = transport.getQuarterNotesPerBar();
    double end = SongShape::getEndBeat (tracks, bpm);
    const bool nowEmpty = end <= 0.0;
    if (transport.isRecording)
        end = juce::jmax (end, transport.currentPosition.load()); // (the song's getting longer)
    const double newLength = juce::jmax (4.0, std::ceil (end / beatsPerBar - 1.0e-6)) * beatsPerBar;

    // Holds still while you drag, so it can't shift under the mouse.
    if (! isMouseButtonDown() && (newLength != lengthInBeats || nowEmpty != isEmpty))
    {
        lengthInBeats = newLength;
        isEmpty = nowEmpty;
        repaint();
    }

    const int columns = getWidth() / (barWidth + barGap);
    if (const auto fingerprint = SongShape::getFingerprint (tracks, lengthInBeats, bpm, columns); fingerprint != shapeFingerprint)
    {
        shapeFingerprint = fingerprint;
        shape = SongShape::compute (tracks, lengthInBeats, bpm, columns);
        repaint();
    }

    std::vector<std::pair<double, double>> parts;
    if (selectedTrack >= 0 && selectedTrack < (int) tracks.size())
    {
        const auto& track = tracks[(size_t) selectedTrack];
        for (const auto& region : track.recordings)
            if (region.clip != nullptr)
                parts.push_back ({ region.startBeat, region.getEndBeat (region.clip->sampleRate * 60.0 / bpm) });
        for (const auto& region : track.notes)
            parts.push_back ({ region.startBeat, region.getEndBeat() });
        std::sort (parts.begin(), parts.end());
    }
    if (parts != trackParts || selectedName != trackName || selectedColour != trackColour)
    {
        trackParts = std::move (parts);
        trackName = selectedName;
        trackColour = selectedColour;
        repaint();
    }
}

void SongStrip::refresh()
{
    const auto playheadX = (juce::uint64) juce::jmax (0, juce::roundToInt (beatToX (transport.currentPosition) * 2.0f));
    juce::uint64 state = playheadX;
    state = state * 1000003u + (juce::uint64) juce::jmax (0, juce::roundToInt (transport.cycleStart.load() * 100.0));
    state = state * 1000003u + (juce::uint64) juce::jmax (0, juce::roundToInt (transport.cycleEnd.load() * 100.0));
    state = state * 2u + (transport.cycleEnabled ? 1u : 0u);
    if (state != drawnState)
    {
        drawnState = state;
        repaint();
    }
}

void SongStrip::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const bool compact = getHeight() < preferredHeight;

    juce::Path rounded;
    rounded.addRoundedRectangle (bounds, Theme::radius);
    g.reduceClipRegion (rounded);
    g.fillAll (Theme::surface);

    // The cycle (loop), in the same yellow as on the ruler.
    if (transport.cycleEnabled && transport.cycleEnd > transport.cycleStart)
    {
        const float left = beatToX (transport.cycleStart), right = beatToX (transport.cycleEnd);
        g.setColour (Theme::cycle.withAlpha (0.16f));
        g.fillRect (left, 0.0f, right - left, bounds.getHeight());
        g.setColour (Theme::cycle);
        g.fillRect (left, 0.0f, right - left, 2.0f);
    }

    auto area = bounds;
    if (! compact)
    {
        // Bar numbers, as many as fit.
        const auto numbers = area.removeFromTop (16.0f);
        const double beatsPerBar = transport.getQuarterNotesPerBar();
        const int totalBars = juce::jmax (1, juce::roundToInt (lengthInBeats / beatsPerBar));
        int every = 1;
        while (beatToX (every * beatsPerBar) < 46.0f && every < totalBars)
            every *= 2;
        g.setFont (juce::FontOptions (Theme::textCaption));
        for (int bar = 0; bar < totalBars; bar += every)
        {
            const float x = beatToX (bar * beatsPerBar);
            if (bar > 0)
            {
                g.setColour (Theme::raisedDown);
                g.fillRect (x, 3.0f, 1.0f, numbers.getHeight() - 3.0f);
            }
            g.setColour (Theme::textFaint);
            if (x + 30.0f < bounds.getWidth())
                g.drawText (juce::String (bar + 1), juce::Rectangle<float> (x + (bar == 0 ? 8.0f : 4.0f), 2.0f, 40.0f, numbers.getHeight() - 2.0f),
                            juce::Justification::centredLeft, false);
        }
    }
    const auto line = compact ? juce::Rectangle<float>() : area.removeFromBottom (20.0f);
    const auto shapeArea = area.reduced (0.0f, compact ? 3.0f : 1.0f);

    if (isEmpty)
    {
        g.setColour (Theme::textFaint);
        g.setFont (juce::FontOptions (Theme::textSmall));
        g.drawText ("Your song will show up here", shapeArea, juce::Justification::centred);
    }

    // The shape: brighter up to the playhead.
    const float playheadX = juce::jlimit (0.0f, bounds.getWidth(), beatToX (transport.currentPosition));
    juce::RectangleList<float> played, ahead;
    for (size_t i = 0; i < shape.size(); ++i)
    {
        if (shape[i] <= 0.0f)
            continue;
        const float x = (float) ((int) i * (barWidth + barGap));
        const float height = juce::jmax (2.0f, shape[i] * shapeArea.getHeight());
        const juce::Rectangle<float> bar (x, shapeArea.getCentreY() - height / 2.0f, (float) barWidth, height);
        (x < playheadX ? played : ahead).addWithoutMerging (bar);
    }
    g.setColour (Theme::raisedDown.brighter (0.35f));
    g.fillRectList (ahead);
    g.setColour (Theme::textMuted);
    g.fillRectList (played);

    // Where the selected track plays, with its name at its first part.
    if (! compact && ! trackParts.empty())
    {
        g.setColour (trackColour);
        const float y = line.getBottom() - 7.0f;
        for (const auto& [from, to] : trackParts)
            g.fillRoundedRectangle (beatToX (from) + 0.5f, y, juce::jmax (2.0f, beatToX (to) - beatToX (from) - 1.0f), 3.0f, 1.5f);

        const auto font = juce::Font (juce::FontOptions (Theme::textCaption));
        const float width = juce::GlyphArrangement::getStringWidth (font, trackName) + 4.0f;
        const float x = juce::jlimit (6.0f, juce::jmax (6.0f, bounds.getWidth() - width - 6.0f), beatToX (trackParts.front().first) + 2.0f);
        g.setFont (font);
        g.drawText (trackName, juce::Rectangle<float> (x, line.getY() - 3.0f, width, 14.0f), juce::Justification::centredLeft, false);
    }

    // The playhead.
    g.setColour (juce::Colours::white);
    g.fillRect (juce::jlimit (0.0f, bounds.getWidth() - 2.0f, playheadX - 1.0f), 0.0f, 2.0f, bounds.getHeight());
}

void SongStrip::moveTo (float x)
{
    if (transport.isRecording)
        return; // don't move the playhead in the middle of a recording

    // To the nearest beat, like the ruler, and never past the end of the song.
    const double beatsPerClick = transport.getQuarterNotesPerClick();
    const double wanted = juce::jlimit (0.0, 1.0, (double) x / juce::jmax (1, getWidth())) * lengthInBeats;
    const double beat = juce::jlimit (0.0, juce::jmax (0.0, lengthInBeats - beatsPerClick), transport.snapToGrid (wanted));
    if (beat == lastMovedTo)
        return; // (holding still: let it play on)
    lastMovedTo = beat;
    if (onMove)
        onMove (beat);
    refresh();
}

void SongStrip::mouseDown (const juce::MouseEvent& event) { lastMovedTo = -1.0; moveTo (event.position.x); }
void SongStrip::mouseDrag (const juce::MouseEvent& event) { moveTo (event.position.x); }
void SongStrip::mouseUp (const juce::MouseEvent&)         { lastMovedTo = -1.0; }
