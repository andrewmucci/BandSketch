#pragma once
// TransportControls.h - the pieces of the top bar:
//   IconButton      - a round-cornered button that draws an icon (play, record, cycle...)
//   PositionDisplay - the "LCD" in the middle: bar.beat, tempo, time signature and the
//                     click (metronome) with its beat lights. Drag or double-click the tempo
//                     to change it, click the time signature or key to pick another, click
//                     CLICK to turn the metronome on or off.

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
    std::function<int()> getBeatNumbersMode;               // the big beat numbers: 0 automatic, 1 always, 2 off (see BeatNumbers.h)
    std::function<void (int)> onBeatNumbersModeChosen;     // (right-click CLICK)
    std::function<void()> onKeyChanged;                    // the song's key was picked (already set too)
    std::function<void()> onSuggestKey;                    // "Suggest a key from my song" was chosen

    // Does the song have recordings? Then the tempo is locked: recordings can't
    // speed up or slow down, so a new tempo would pull them off the beat. Dragging
    // and the mouse wheel do nothing; clicking asks first.
    std::function<bool()> isTempoLocked;

    void refresh(); // ~30 times a second: repaints only if what's shown changed

    // Sets the song's key (as if picked from the menu: calls onKeyChanged).
    void setKey (int key);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    enum class Part { none, position, tempo, timeSignature, key, click };
    Part partAt (juce::Point<int>) const;
    void setTempo (double bpm);
    void startTypingTempo();
    void finishTypingTempo (bool keep);
    void showTimeSignatureMenu();
    void showKeyMenu();
    void showBeatNumbersMenu();
    bool tempoLocked() const { return isTempoLocked && isTempoLocked(); }
    void askToChangeLockedTempo();
    bool askingAboutTempo = false;

    Transport& transport;
    juce::Rectangle<int> positionArea, tempoArea, timeSignatureArea, keyArea, clickArea;
    int padding = 12; // (inside each of those)
    Part hovered = Part::none;
    bool draggingTempo = false;
    double dragStartTempo = 120.0;
    juce::TextEditor tempoEditor;
    juce::String shownKey; // what's on screen (so refresh() knows when to repaint)
};

//==============================================================================
// The status bar's two dots: is the audio device working, and is a MIDI keyboard
// connected? The details (driver, sample rate...) are in the tooltip. Click to
// open the audio settings.
class DeviceStatus : public juce::Component,
                     public juce::SettableTooltipClient
{
public:
    DeviceStatus() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

    void setAudio (bool ok, const juce::String& text) { audioOk = ok; audioText = text; repaint(); }
    void setMidi (bool ok, const juce::String& text)  { midiOk = ok; midiText = text; repaint(); }
    std::function<void()> onClick;
    std::function<void()> onNoMidiClick; // the "No MIDI keyboard" part, while there isn't one

    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mouseWasClicked())
            return;
        if (! midiOk && onNoMidiClick && e.x >= midiX) onNoMidiClick();
        else if (onClick)                              onClick();
    }

private:
    bool audioOk = false, midiOk = false;
    juce::String audioText, midiText;
    int midiX = 0; // where the MIDI part starts
};

//==============================================================================
// The keyboard shortcut list (the ? key). Covers the window; any click or key closes it.
class ShortcutOverlay : public juce::Component
{
public:
    ShortcutOverlay() { setInterceptsMouseClicks (true, false); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { setVisible (false); }
};
