#include "RulerComponent.h"

RulerComponent::RulerComponent (Transport& transportToUse, const TimelineView& viewToUse)
    : transport (transportToUse), view (viewToUse)
{
}

void RulerComponent::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff2b2d33));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);

    const double beatsPerBar = transport.getQuarterNotesPerBar();
    const double beatsPerClick = transport.getQuarterNotesPerClick();
    const float barWidth = view.beatToX (beatsPerBar);

    // If bars are narrow, only number every 2nd or 4th bar so the labels don't overlap.
    const int labelEvery = barWidth >= 28.0f ? 1 : (barWidth >= 14.0f ? 2 : 4);

    g.setFont (juce::FontOptions (13.0f));

    for (int bar = 0; ; ++bar)
    {
        const float x = view.beatToX (bar * beatsPerBar);
        if (x > getWidth())
            break;

        // Bar line + number.
        g.setColour (juce::Colours::grey);
        g.fillRect (x, 8.0f, 1.0f, (float) getHeight() - 8.0f);

        if (bar % labelEvery == 0)
        {
            g.setColour (juce::Colours::lightgrey);
            g.drawText (juce::String (bar + 1), juce::Rectangle<float> (x + 4.0f, 0.0f, 40.0f, (float) getHeight()),
                        juce::Justification::centredLeft);
        }

        // Small ticks for each beat (click) inside the bar, if there's room.
        if (view.beatToX (beatsPerClick) >= 6.0f)
        {
            g.setColour (juce::Colour (0xff55585f));
            for (int click = 1; click < transport.timeSigNumerator.load(); ++click)
                g.fillRect (view.beatToX (bar * beatsPerBar + click * beatsPerClick), (float) getHeight() - 6.0f, 1.0f, 6.0f);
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

void RulerComponent::mouseDown (const juce::MouseEvent& event)  { movePlayheadTo ((float) event.x); }
void RulerComponent::mouseDrag (const juce::MouseEvent& event)  { movePlayheadTo ((float) event.x); } // "scrubbing"

void RulerComponent::movePlayheadTo (float x)
{
    if (transport.isRecording)
        return; // don't move the playhead in the middle of a recording

    // Snap to the nearest beat, so takes always start neatly on the grid.
    const double beat = juce::jmax (0.0, transport.snapToGrid (view.xToBeat (x)));

    transport.startPosition = beat;

    if (transport.isPlaying)
        transport.jumpRequest = beat;   // the audio thread will jump there on its next block
    else
        transport.currentPosition = beat;

    repaint();
}
