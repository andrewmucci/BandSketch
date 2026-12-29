#pragma once
// SmartControlsPanel.h - the strip of big knobs along the bottom of the window.
// It always shows the Smart Controls of the selected (record) track.

#include <juce_gui_basics/juce_gui_basics.h>
#include "TrackEffects.h"
#include <atomic>
#include <vector>

class SmartControlsPanel : public juce::Component
{
public:
    SmartControlsPanel();

    // Which track's knobs to show. (nullptr = none.) Audio tracks also get a
    // Pitch Correction knob and its "Limit to key" switch (pass the track's
    // pitchCorrection and pitchLimitToKey); instruments don't.
    void showTrack (const juce::String& trackName, juce::Colour trackColour, TrackEffects* effects,
                    std::atomic<float>* pitchCorrection = nullptr, std::atomic<bool>* limitToKey = nullptr);

    // The song's key, shown under "Limit to key" (-1 = not set). Cheap to call often.
    void setSongKey (int key);
    TrackEffects* getShownEffects() const { return shownEffects; }

    // "Copy from another track" in the Presets menu: the other tracks' knobs, as they
    // are when you open the menu. (It copies once: the tracks don't stay linked.)
    struct TrackSound
    {
        juce::String name;
        juce::Colour colour;
        TrackEffects::KnobValues knobs {};
        bool hasPitch = false; // audio tracks: Pitch Correction and "Limit to key" too
        float pitchCorrection = 0.0f;
        bool limitToKey = true;
    };
    std::function<std::vector<TrackSound>()> getOtherTracks;

    std::function<void()> onKnobChanged; // so MainComponent can mark the song as changed

    // Drums tracks: a "Drummer" button, back to the Drummer panel.
    void setDrummerButtonVisible (bool shouldShow);
    std::function<void()> onShowDrummer;

    // "Play keys" or "Play drums": play this track with the computer's keys. ({} = no button.)
    void setPlayButton (const juce::String& text);
    std::function<void()> onPlay;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    std::array<juce::Slider, TrackEffects::numKnobs> knobs;
    juce::Slider pitchKnob; // Pitch Correction (audio tracks only)
    std::atomic<float>* shownPitchCorrection = nullptr;
    juce::ToggleButton limitToKeyButton { "Limit to key" };
    std::atomic<bool>* shownLimitToKey = nullptr;
    int songKey = -1;
    juce::Rectangle<int> keyNoteArea; // under the switch: "Song key: C# minor"
    juce::TextButton resetButton { "Reset" };
    juce::TextButton drummerButton { "Drummer" };
    juce::TextButton playButton;
    // (A menu that's filled just before it opens, because the tracks change.)
    struct PresetMenu : juce::ComboBox
    {
        std::function<void()> onOpen;
        void showPopup() override { if (onOpen) onOpen(); juce::ComboBox::showPopup(); }
    };
    PresetMenu presetMenu;
    std::vector<TrackSound> otherTracks; // what's in the menu's "Copy from another track"
    void fillPresetMenu();
    void copySound (const TrackSound& from);
    void setAllKnobs (const TrackEffects::KnobValues& values); // turns the knobs (the track's effects follow)

    juce::String trackName;
    juce::Colour trackColour { juce::Colours::grey };
    TrackEffects* shownEffects = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SmartControlsPanel)
};
