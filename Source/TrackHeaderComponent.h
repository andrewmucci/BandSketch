#pragma once
// TrackHeaderComponent.h - the panel on the left of each track row:
// colour stripe, name, description, volume slider. For audio tracks, clicking
// it makes it the RECORD track (red outline + dot, plus the mic level meter).

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_basics/juce_audio_basics.h> // for juce::Decibels (the meter)
#include "TransportControls.h" // IconButton

// Layout (84 px tall):
//   | stripe | meter |  Name ................ [In 1] [~] [o]   (In 1: audio tracks only)
//   |        |       |  (instrument / hint)
//   |        |       |  ====o================  [M] [S]
class TrackHeaderComponent : public juce::Component,
                             private juce::Timer
{
public:
    TrackHeaderComponent();

    void setTrack (const juce::String& newName, const juce::String& newDescription, juce::Colour newStripeColour);
    void setDescription (const juce::String& newDescription);
    void setRecordTarget (bool shouldBeRecordTarget);
    void setRecording (bool isRecordingNow);  // the arm button pulses while this track records
    void setSilenced (bool isSilent);         // muted, or another track is soloed: the row dims
    void setShowsHint (bool shouldShow);      // the description is a hint: only shown on empty tracks
    void setMeterLevel (float newLevel); // 0.0 to 1.0: what the track is playing (or the mic, when armed)
    void setShowsMeter (bool shouldShow) { showsMeter = shouldShow; repaint(); } // false for MIDI tracks (no mic)

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& event) override;
    void mouseDrag (const juce::MouseEvent& event) override;
    void mouseUp (const juce::MouseEvent& event) override;
    std::function<void (const juce::MouseEvent&)> onDragged, onDragEnded; // dragging the header moves the track

    // Folding: the arrow next to the name folds the track to half height
    // (name, Mute, Solo and record only).
    void setFolded (bool shouldBeFolded);

    // Does the track have volume automation? Then its button's icon is yellow even while
    // the line is hidden, so you can tell the changes are still there (and playing).
    void setHasAutomation (bool hasVolumeChanges);
    std::function<void()> onFoldClicked;
    void mouseDoubleClick (const juce::MouseEvent& event) override;

    // Renaming: double-click the name (or the owner calls startRenaming), type, press Enter.
    void startRenaming (const juce::String& currentName);
    std::function<void()> onRenameRequested;                  // the name was double-clicked
    std::function<void (const juce::String& newName)> onRename; // you typed a new name

    juce::Slider volumeSlider;
    juce::TextButton muteButton { "M" }, soloButton { "S" }; // toggle on/off when clicked
    IconButton automationButton { "Automation", IconButton::Icon::automation }; // show/hide the volume automation (the owner toggles it)
    IconButton armButton { "Record Arm", IconButton::Icon::record }; // makes this the record track (same as clicking the header)
    std::function<void()> onRightClick; // e.g. to show "Delete Track"
    juce::ComboBox instrumentMenu; // only shown on the Piano track (in place of the description)
    void setShowsInstrumentMenu (bool shouldShow) { instrumentMenu.setVisible (shouldShow); repaint(); }
    std::function<void()> onClick; // set by the owner

    // Audio tracks: which input of your interface this track records from.
    juce::TextButton inputButton { "In 1" }; // the owner shows the menu
    void setShowsInputButton (bool shouldShow) { inputButton.setVisible (shouldShow); resized(); repaint(); }
    void setInputChannel (int channel); // 0 = Input 1, 1 = Input 2

private:
    juce::String name, description;
    juce::Colour stripeColour;
    bool isRecordTarget = false;
    bool isRecording = false;
    bool silenced = false;
    bool showsHint = true;
    void timerCallback() override; // (the pulse)
    juce::Rectangle<float> meterArea() const;
    static constexpr int contentLeft = 28; // where the name and controls start (after stripe + meter)
    bool showsMeter = true;
    float meterLevel = 0.0f;
    bool folded = false;
    bool hasAutomation = false;
    bool pressedFoldArrow = false; // (then dragging doesn't move the track)
    static constexpr int foldArrowWidth = 18; // the arrow sits between the meter and the name
    juce::Rectangle<int> foldArrowArea() const { return { contentLeft - 4, 8, foldArrowWidth + 4, 24 }; }

    juce::TextEditor nameEditor; // only visible while renaming
    void finishRenaming (bool keepNewName);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackHeaderComponent)
};
