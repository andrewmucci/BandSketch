#pragma once
// DrummerPanel.h - the Drummer: shown at the bottom (in place of Smart
// Controls) when a Drums track is selected.
//
//   [style cards: Rock  Pop  Hip-Hop  Funk  Ballad  Dance  Shuffle]
//   Simple ---o--- Busy     Soft ---o--- Loud     Fills: every 4 bars
//   [Fill my song with drums]  [New variation]  [Sound]
//
// Picking a style (or moving a slider) rewrites the Drummer's part straight
// away, so you hear the change. The panel only shows and changes settings;
// TracksComponent does the writing (see TracksComponent::setDrummerSettings).

#include <juce_gui_basics/juce_gui_basics.h>
#include "DrumGroove.h"

class DrummerPanel : public juce::Component
{
public:
    DrummerPanel();

    void showTrack (const juce::String& trackName, juce::Colour trackColour, const DrumGrooveSettings& settings, bool hasPart);
    void setFillsLoop (bool fillsLoop); // the Fill button says "loop" or "song"

    // The settings changed. `fillIfEmpty`: you picked a style (or asked for a new
    // variation), so if there are no drums yet, write them.
    std::function<void (const DrumGrooveSettings& settings, bool fillIfEmpty)> onChange;
    std::function<void()> onFill;               // "Fill my song with drums"
    std::function<void()> onShowSmartControls;  // "Sound": the track's Smart Controls instead

    static constexpr int preferredHeight = 168;

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;

private:
    juce::String trackName;
    juce::Colour trackColour { 0xff5cc070 };
    DrumGrooveSettings settings;
    bool hasPart = false, fillsLoop = false;

    juce::Slider busySlider, loudSlider;
    juce::ComboBox fillsMenu;
    juce::TextButton fillButton, variationButton { "New variation" }, soundButton { "Sound" };

    juce::Rectangle<int> cardsArea;
    int hoveredCard = -1;
    juce::Rectangle<int> getCardBounds (int style) const;
    int cardAt (juce::Point<int> position) const;

    void changed (bool fillIfEmpty);
    void updateButtons();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrummerPanel)
};
