#pragma once
// RulerComponent.h - the bar ruler above the tracks (1, 2, 3...), with the
// playhead's triangle handle. Click or drag it to move the playhead.

#include <juce_gui_basics/juce_gui_basics.h>
#include "Transport.h"
#include "TimelineView.h"

class RulerComponent : public juce::Component,
                       public juce::SettableTooltipClient
{
public:
    RulerComponent (Transport& transportToUse, const TimelineView& viewToUse);

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& event) override;
    void mouseDrag (const juce::MouseEvent& event) override;
    void mouseUp (const juce::MouseEvent& event) override;
    void mouseMove (const juce::MouseEvent& event) override;
    void mouseExit (const juce::MouseEvent& event) override;
    void mouseWheelMove (const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;
    void mouseMagnify (const juce::MouseEvent& event, float scaleFactor) override;

    std::function<void()> onCycleChanged; // so the song shows "unsaved changes"

    // Zooming and scrolling (MainComponent does the work). x is in ruler pixels.
    std::function<void (float x, float wheelAmount)> onZoom;  // mouse wheel / Ctrl+wheel
    std::function<void (float x, float scaleFactor)> onZoomBy; // touchpad pinch
    std::function<void (float wheelAmount)> onScroll;          // sideways

private:
    void movePlayheadTo (float x);

    Transport& transport;
    const TimelineView& view;

    // The TOP half of the ruler is the cycle strip: drag there to set the cycle,
    // click there to turn it on/off. The bottom half moves the playhead.
    bool isInCycleStrip (int y) const { return y < getHeight() / 2; }
    double snapToBar (float x) const;
    bool draggingCycle = false;
    int hoverX = -1;               // where the mouse is (-1 = not over the ruler)
    bool hoverInCycleStrip = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RulerComponent)
};
