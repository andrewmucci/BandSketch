#pragma once
// RulerComponent.h - the bar ruler above the tracks (1, 2, 3...), with the
// playhead's triangle handle. Click or drag it to move the playhead.

#include <juce_gui_basics/juce_gui_basics.h>
#include "Transport.h"
#include "TimelineView.h"

class RulerComponent : public juce::Component
{
public:
    RulerComponent (Transport& transportToUse, const TimelineView& viewToUse);

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& event) override;
    void mouseDrag (const juce::MouseEvent& event) override;
    void mouseUp (const juce::MouseEvent& event) override;

    std::function<void()> onCycleChanged; // so the song shows "unsaved changes"

private:
    void movePlayheadTo (float x);

    Transport& transport;
    const TimelineView& view;

    // The TOP half of the ruler is the cycle strip: drag there to set the cycle,
    // click there to turn it on/off. The bottom half moves the playhead.
    bool isInCycleStrip (int y) const { return y < getHeight() / 2; }
    double snapToBar (float x) const;
    bool draggingCycle = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RulerComponent)
};
