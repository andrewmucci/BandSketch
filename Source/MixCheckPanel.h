#pragma once
// MixCheckPanel.h - the "Check my mix" window: what MixCheck found, one row
// each, problems first. A row about a track has a "Select track" button; the
// one about the song's key has "Suggest a key".

#include <juce_gui_basics/juce_gui_basics.h>
#include "MixCheck.h"

class MixCheckPanel : public juce::Component
{
public:
    // onAction: a row's button was clicked (the window stays open).
    MixCheckPanel (std::vector<MixCheck::Finding> findings, std::function<void (const MixCheck::Finding&)> onAction);

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int width = 660;

private:
    class Rows;
    juce::String summary;
    juce::Viewport viewport;
    std::unique_ptr<Rows> rows;
};
