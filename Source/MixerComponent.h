#pragma once
// MixerComponent.h - the mixer: every track side by side as a channel strip
// (pan knob, volume fader with a level meter, mute and solo), plus the Master
// fader for the whole song. Press X (or the Mixer button) to switch between it
// and the timeline.
//
// The strips don't own anything: they point at the tracks' own settings (the
// same ones the track headers use), so both always agree. MainComponent calls
// refresh() ~30 times a second to show changes made elsewhere and move the meters.

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_basics/juce_audio_basics.h> // (juce::Decibels)

class MixerComponent : public juce::Component
{
public:
    // What one strip shows and controls.
    struct StripInfo
    {
        juce::String name;
        juce::Colour colour;
        std::atomic<float>* volume = nullptr;
        std::atomic<float>* pan = nullptr;      // nullptr = no pan knob (Master)
        std::atomic<bool>* muted = nullptr;     // nullptr = no M/S buttons (Master)
        std::atomic<bool>* soloed = nullptr;
        std::function<float()> level;           // for the meter (0 to 1, already smoothed)
        double maxVolume = 1.0, defaultVolume = 1.0;
    };

    MixerComponent();
    ~MixerComponent() override; // (in the .cpp, where Strip is fully known)

    // Rebuilds the strips if the tracks changed (added, removed, renamed, recoloured).
    void setStrips (std::vector<StripInfo> tracks, StripInfo master);

    void refresh(); // show the current settings and levels

    void showStrip (int position); // scrolls the position-th track's strip into view

    void setSelected (int position); // the selected track's strip has an outline in its colour (-1 = none)

    std::function<void()> onChanged; // you moved a fader, knob or button
    std::function<void (int position)> onSelect; // you clicked a strip (its name or background)

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    class Strip;
    std::vector<std::unique_ptr<Strip>> strips;
    std::unique_ptr<Strip> masterStrip;
    int selectedPosition = -1;
    juce::String shownSignature; // names and colours of the strips we built

    juce::Component stripHolder; // the track strips, side by side...
    juce::Viewport viewport;     // ...scrolling sideways if there are lots of them

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixerComponent)
};
