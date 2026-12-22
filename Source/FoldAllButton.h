#pragma once
// FoldAllButton.h - the "All tracks" triangle above the track names: makes every
// track compact, or opens them all again. It lines up with each track's own triangle
// (see TrackHeaderComponent), and is a bit brighter so it's easy to spot.

#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"

class FoldAllButton : public juce::Button
{
public:
    static constexpr int left = 22;   // where it sits, so its triangle is right above the tracks' ones
    static constexpr int width = 104;

    FoldAllButton() : juce::Button ("All tracks")
    {
        setWantsKeyboardFocus (false); // (keyboard shortcuts keep going to MainComponent)
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        updateTooltip();
    }

    void setFolded (bool everyTrackIsFolded) // call it regularly
    {
        if (folded == everyTrackIsFolded)
            return;
        folded = everyTrackIsFolded;
        updateTooltip();
        repaint();
    }
    bool isFolded() const { return folded; }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        if (highlighted || down)
        {
            g.setColour (down ? Theme::raisedDown : Theme::raised);
            g.fillRoundedRectangle (getLocalBounds().toFloat().withSizeKeepingCentre ((float) getWidth(), 26.0f), 6.0f);
        }

        const auto arrow = juce::Rectangle<float> (10.0f, 10.0f).withCentre ({ 11.0f, (float) getHeight() / 2.0f });
        juce::Path triangle; // down = open, right = folded
        if (folded)
            triangle.addTriangle (arrow.getX() + 1.5f, arrow.getY(), arrow.getX() + 1.5f, arrow.getBottom(), arrow.getRight(), arrow.getCentreY());
        else
            triangle.addTriangle (arrow.getX(), arrow.getY() + 1.5f, arrow.getRight(), arrow.getY() + 1.5f, arrow.getCentreX(), arrow.getBottom());
        g.setColour (Theme::text);
        g.fillPath (triangle);

        g.setColour (highlighted ? Theme::text : Theme::textMuted);
        g.setFont (juce::FontOptions (Theme::textSmall));
        g.drawText ("All tracks", getLocalBounds().withTrimmedLeft (24), juce::Justification::centredLeft);
    }

private:
    void updateTooltip() { setTooltip (folded ? "Open every track" : "Make every track compact"); }

    bool folded = false;
};
