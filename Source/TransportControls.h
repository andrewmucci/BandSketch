#pragma once
// TransportControls.h - the pieces of the top bar:
//   IconButton      - a round-cornered button that draws an icon (play, record, cycle...)
//   PositionDisplay - the "LCD" in the middle: bar.beat, tempo, time signature and the
//                     click (metronome) with its beat lights. Drag or double-click the tempo
//                     to change it, click the time signature to pick another, click CLICK
//                     to turn the metronome on or off.

#include <juce_gui_basics/juce_gui_basics.h>
#include "Transport.h"

//==============================================================================
class IconButton : public juce::Button
{
public:
    enum class Icon { toStart, play, stop, record, cycle, gear, menu, automation };

    IconButton (const juce::String& name, Icon icon, const juce::String& text = {});

    void setIcon (Icon newIcon)                 { icon = newIcon; repaint(); }
    // Colours: the background when toggled on, and the icon (off / on).
    void setColours (juce::Colour onBackground, juce::Colour iconOff, juce::Colour iconOn);
    // 0..1 makes the background throb (Record during the count-in); -1 = off.
    void setPulse (float amount);

    void paintButton (juce::Graphics&, bool isHighlighted, bool isDown) override;

    static void drawIcon (juce::Graphics&, Icon, juce::Rectangle<float> area, juce::Colour);

private:
    Icon icon;
    juce::String label;
    juce::Colour onBackground, iconOffColour, iconOnColour;
    float pulse = -1.0f;
};

//==============================================================================
class PositionDisplay : public juce::Component,
                        public juce::SettableTooltipClient
{
public:
    explicit PositionDisplay (Transport& transport);

    std::function<void (double)> onTempoChanged;          // the new BPM (already set on the transport)
    std::function<void (int, int)> onTimeSignatureChanged; // numerator, denominator (already set too)
    std::function<void()> onEditingFinished;               // hand the keyboard back to the main window
    std::function<void()> onClickToggled;                  // the metronome was switched (already set too)

    void refresh(); // ~30 times a second: repaints only if what's shown changed

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    static constexpr int preferredWidth = 340;

private:
    enum class Part { none, position, tempo, timeSignature, click };
    Part partAt (juce::Point<int>) const;
    void setTempo (double bpm);
    void startTypingTempo();
    void finishTypingTempo (bool keep);
    void showTimeSignatureMenu();

    Transport& transport;
    juce::Rectangle<int> positionArea, tempoArea, timeSignatureArea, clickArea;
    Part hovered = Part::none;
    bool draggingTempo = false;
    double dragStartTempo = 120.0;
    juce::TextEditor tempoEditor;
    juce::String shownKey; // what's on screen (so refresh() knows when to repaint)
};
