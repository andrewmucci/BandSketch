#pragma once
// MixCheckPanel.h - the "Check my mix" panel: what MixCheck found, as a list down
// the right side of the window, next to your tracks (or the mixer). It's not a
// separate window, so you can work on the song while you read it.
//
// Click a finding to read more and to fix it right there: turn a track up, unmute
// it, or hear a distorted moment. As you fix things they're ticked off (see
// refresh). "It's on purpose" puts one away for good (the song remembers), and
// "Check again" listens to the whole song afresh.

#include <juce_gui_basics/juce_gui_basics.h>
#include "MixCheck.h"

class MixCheckPanel : public juce::Component
{
public:
    MixCheckPanel();
    ~MixCheckPanel() override; // (in the .cpp, where Rows is fully known)

    // Shows a new check's findings.
    void setFindings (std::vector<MixCheck::Finding> newFindings);

    // Ticks off what's been fixed since (cheap: call it a few times a second).
    // songChanged: something was edited since the check, so the loudness and
    // balance may be out of date.
    void refresh (const MixCheck::Song& songNow, bool songChanged);

    enum class Action { selectTrack, suggestKey, unmute, soloOff, playMoment, onPurpose, notOnPurpose };
    std::function<void (const MixCheck::Finding&, Action, int moment)> onAction; // a finding's button was clicked
                                                                                 // (moment: which one, for playMoment)
    std::function<void (const MixCheck::Finding&, float volume)> onVolume;       // its slider was moved
    std::function<void()> onCheckAgain, onClose;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int preferredWidth = 340, minimumWidth = 280;

private:
    class Rows;
    void updateSummary();
    void layOutRows();

    juce::String summary, hint;
    bool changedSinceCheck = false;
    juce::TextButton checkAgainButton { "Check again" }, closeButton { "Close" };
    juce::Viewport viewport;
    std::unique_ptr<Rows> rows;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixCheckPanel)
};
