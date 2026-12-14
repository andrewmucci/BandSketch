#pragma once
// NewTrackChooser.h - the "+ New Track" pop-up: three big tiles asking what you
// want to record. Voice or Guitar (an audio track), Keyboard (an instrument
// track) or Drums (an instrument track with the drum machine).

#include <juce_gui_basics/juce_gui_basics.h>

class NewTrackChooser : public juce::Component
{
public:
    enum class Kind { voiceOrGuitar, keyboard, drums };

    // `canAdd` says which kinds still have room (there's a maximum number of tracks).
    NewTrackChooser (std::function<void (Kind)> onChosen, bool canAddAudio, bool canAddInstrument);

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    struct Tile { Kind kind; juce::String title, description; bool enabled; juce::Rectangle<int> area; };
    std::vector<Tile> tiles;
    int hoveredTile = -1;
    std::function<void (Kind)> onChosen;

    int tileAt (juce::Point<int>) const;
    static void drawIcon (juce::Graphics&, Kind, juce::Rectangle<float>, juce::Colour);
};
