#include "RulerComponent.h"
#include "Theme.h"

RulerComponent::RulerComponent (Transport& transportToUse, const TimelineView& viewToUse)
    : transport (transportToUse), view (viewToUse)
{
}

void RulerComponent::paint (juce::Graphics& g)
{
    g.setColour (Theme::surface);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);

    // The cycle: a yellow bar along the top (grey when it's switched off).
    if (transport.cycleEnd > transport.cycleStart)
    {
        const float left = view.beatToX (transport.cycleStart), right = view.beatToX (transport.cycleEnd);
        const auto bar = juce::Rectangle<float> (left, 2.0f, right - left, (float) getHeight() / 2.0f - 2.0f);
        g.setColour (transport.cycleEnabled ? juce::Colour (0xffe8c547) : juce::Colour (0xff55575d));
        g.fillRoundedRectangle (bar, 3.0f);
    }

    const double beatsPerBar = transport.getQuarterNotesPerBar();
    const double beatsPerClick = transport.getQuarterNotesPerClick();
    const float barWidth = view.beatsToWidth (beatsPerBar);

    // If bars are narrow, only number every 2nd or 4th bar so the labels don't overlap.
    const int labelEvery = barWidth >= 28.0f ? 1 : (barWidth >= 14.0f ? 2 : 4);

    g.setFont (juce::FontOptions (Theme::textBody));

    for (int bar = (int) view.firstVisibleBar (beatsPerBar); ; ++bar)
    {
        const float x = view.beatToX (bar * beatsPerBar);
        if (x > getWidth())
            break;

        // Bar line + number.
        g.setColour (Theme::textMuted);
        g.fillRect (x, 8.0f, 1.0f, (float) getHeight() - 8.0f);

        if (bar % labelEvery == 0)
        {
            g.setColour (juce::Colours::lightgrey);
            g.drawText (juce::String (bar + 1), juce::Rectangle<float> (x + 4.0f, 0.0f, 40.0f, (float) getHeight()),
                        juce::Justification::centredLeft);
        }

        // Small ticks for each beat (click) inside the bar, if there's room,
        // and tiny ones for the finer snap grid when you're zoomed in.
        if (view.beatsToWidth (beatsPerClick) >= 6.0f)
        {
            const double grid = view.gridBeats (beatsPerClick);
            const int ticksPerClick = juce::jmax (1, (int) std::round (beatsPerClick / grid));
            for (int tick = 1; tick < transport.timeSigNumerator.load() * ticksPerClick; ++tick)
            {
                const bool onBeat = tick % ticksPerClick == 0;
                g.setColour (juce::Colour (onBeat ? 0xff6a6d75 : 0xff4a4d54));
                const float height = onBeat ? 6.0f : 3.0f;
                g.fillRect (view.beatToX (bar * beatsPerBar + tick * grid), (float) getHeight() - height, 1.0f, height);
            }

            // Beat numbers (1.2, 1.3...) once there's room for them.
            if (view.beatsToWidth (beatsPerClick) >= 60.0f)
            {
                g.setColour (Theme::textMuted);
                g.setFont (juce::FontOptions (Theme::textCaption));
                for (int click = 1; click < transport.timeSigNumerator.load(); ++click)
                    g.drawText (juce::String (bar + 1) + "." + juce::String (click + 1),
                                juce::Rectangle<float> (view.beatToX (bar * beatsPerBar + click * beatsPerClick) + 3.0f,
                                                        (float) getHeight() / 2.0f, 40.0f, (float) getHeight() / 2.0f - 4.0f),
                                juce::Justification::centredLeft);
                g.setFont (juce::FontOptions (Theme::textBody));
            }
        }
    }

    // The playhead's triangle handle.
    const float playheadX = view.beatToX (transport.currentPosition.load());
    if (playheadX >= 0.0f && playheadX <= (float) getWidth())
    {
        juce::Path handle;
        handle.addTriangle (playheadX - 6.0f, 14.0f, playheadX + 6.0f, 14.0f, playheadX, (float) getHeight());
        g.setColour (juce::Colours::white);
        g.fillPath (handle);
    }
}

double RulerComponent::snapToBar (float x) const
{
    const double beatsPerBar = transport.getQuarterNotesPerBar();
    return juce::jmax (0.0, std::round (view.xToBeat (x) / beatsPerBar) * beatsPerBar);
}

void RulerComponent::mouseDown (const juce::MouseEvent& event)
{
    draggingCycle = isInCycleStrip (event.y);
    if (! draggingCycle)
        movePlayheadTo ((float) event.x);
}

void RulerComponent::mouseDrag (const juce::MouseEvent& event)
{
    if (! draggingCycle)
    {
        movePlayheadTo ((float) event.x); // "scrubbing"
        return;
    }

    if (event.getDistanceFromDragStartX() == 0)
        return;

    // Dragging in the cycle strip: the cycle covers the bars from where you
    // started to where the mouse is now (either direction), at least one bar.
    const double beatsPerBar = transport.getQuarterNotesPerBar();
    const float startX = (float) event.getMouseDownX(), nowX = (float) event.x;
    double start = snapToBar (juce::jmin (startX, nowX));
    double end = snapToBar (juce::jmax (startX, nowX));
    if (end <= start)
        end = start + beatsPerBar;

    transport.cycleStart = start;
    transport.cycleEnd = end;
    transport.cycleEnabled = true;
    repaint();
    if (onCycleChanged)
        onCycleChanged();
}

void RulerComponent::mouseUp (const juce::MouseEvent& event)
{
    // A plain click (no drag) in the cycle strip turns the cycle on or off.
    if (draggingCycle && ! event.mouseWasDraggedSinceMouseDown() && transport.cycleEnd > transport.cycleStart)
    {
        transport.cycleEnabled = ! transport.cycleEnabled;
        repaint();
        if (onCycleChanged)
            onCycleChanged();
    }
    draggingCycle = false;
}

void RulerComponent::movePlayheadTo (float x)
{
    if (transport.isRecording)
        return; // don't move the playhead in the middle of a recording

    // Snap to the nearest beat, so takes always start neatly on the grid.
    const double beat = juce::jmax (0.0, view.snap (view.xToBeat (x), transport.getQuarterNotesPerClick()));

    transport.startPosition = beat;

    if (transport.isPlaying)
        transport.jumpRequest = beat;   // the audio thread will jump there on its next block
    else
        transport.currentPosition = beat;

    repaint();
}

// Scrolling on the ruler zooms in and out (around the mouse); a sideways swipe scrolls.
void RulerComponent::mouseWheelMove (const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
    if (std::abs (wheel.deltaX) > std::abs (wheel.deltaY))
    {
        if (onScroll) onScroll (-wheel.deltaX);
    }
    else if (onZoom)
        onZoom ((float) event.x, wheel.deltaY);
}

void RulerComponent::mouseMagnify (const juce::MouseEvent& event, float scaleFactor)
{
    if (onZoomBy) onZoomBy ((float) event.x, scaleFactor); // touchpad pinch
}
