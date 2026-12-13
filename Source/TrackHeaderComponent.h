#pragma once
// TrackHeaderComponent.h - the panel on the left of each track row:
// colour stripe, name, description, volume slider. For audio tracks, clicking
// it makes it the RECORD track (red outline + dot, plus the mic level meter).

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_basics/juce_audio_basics.h> // for juce::Decibels (the meter)

class TrackHeaderComponent : public juce::Component
{
public:
    TrackHeaderComponent();

    void setTrack (const juce::String& newName, const juce::String& newDescription, juce::Colour newStripeColour);
    void setDescription (const juce::String& newDescription);
    void setRecordTarget (bool shouldBeRecordTarget);
    void setMeterLevel (float newLevel); // 0.0 to 1.0: what the track is playing (or the mic, when armed)
    void setShowsMeter (bool shouldShow) { showsMeter = shouldShow; repaint(); } // false for MIDI tracks (no mic)

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& event) override;
    void mouseDoubleClick (const juce::MouseEvent& event) override;

    // Renaming: double-click the name (or the owner calls startRenaming), type, press Enter.
    void startRenaming (const juce::String& currentName);
    std::function<void()> onRenameRequested;                  // the name was double-clicked
    std::function<void (const juce::String& newName)> onRename; // you typed a new name

    juce::Slider volumeSlider;
    juce::TextButton muteButton { "M" }, soloButton { "S" }; // toggle on/off when clicked
    juce::TextButton automationButton { "A" }; // show/hide the volume automation (the owner toggles it)
    std::function<void()> onRightClick; // e.g. to show "Delete Track"
    juce::ComboBox instrumentMenu; // only shown on the Piano track (in place of the description)
    void setShowsInstrumentMenu (bool shouldShow) { instrumentMenu.setVisible (shouldShow); repaint(); }
    std::function<void()> onClick; // set by the owner

private:
    juce::String name, description;
    juce::Colour stripeColour;
    bool isRecordTarget = false;
    bool showsMeter = true;
    float meterLevel = 0.0f;

    juce::TextEditor nameEditor; // only visible while renaming
    void finishRenaming (bool keepNewName);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackHeaderComponent)
};
