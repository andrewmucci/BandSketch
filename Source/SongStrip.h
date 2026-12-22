#pragma once
// SongStrip.h - the whole song in one slim strip, shown with the mixer (which
// covers the ruler): drag along it to move through the song while you mix.
//
//   1        9        17       25        <- bar numbers
//   ..||||||..|||||||||||||..||||||      <- how loud the song is (see SongShape.h)
//      Lead Vocal ----      ------       <- where the selected track plays
//
// In a small window it's squeezed into one row, with only the shape.

#include <juce_gui_basics/juce_gui_basics.h>
#include "SongShape.h"
#include "Transport.h"

class SongStrip : public juce::Component // (no tooltip: it would cover the strip while you drag)
{
public:
    static constexpr int preferredHeight = 70;
    static constexpr int compactHeight = 28;

    explicit SongStrip (Transport& transportToUse);

    // The song as it is now, and which track is selected (-1 = none). Cheap to call
    // often: the shape is only worked out again when something changed.
    void setSong (const std::vector<SongShape::Track>& tracks, int selectedTrack,
                  const juce::String& selectedName, juce::Colour selectedColour);

    void refresh(); // redraws if the playhead or the cycle moved

    std::function<void (double beat)> onMove; // you clicked or dragged

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& event) override;
    void mouseDrag (const juce::MouseEvent& event) override;
    void mouseUp (const juce::MouseEvent& event) override;

private:
    float beatToX (double beat) const { return (float) (beat / lengthInBeats * getWidth()); }
    void moveTo (float x);

    Transport& transport;
    double lengthInBeats = 32.0;
    bool isEmpty = true;
    std::vector<float> shape;
    juce::uint64 shapeFingerprint = 0;

    juce::String trackName;
    juce::Colour trackColour;
    std::vector<std::pair<double, double>> trackParts; // from beat, to beat

    double lastMovedTo = -1.0;     // while dragging: don't jump to the same beat twice
    juce::uint64 drawnState = 0;   // what the playhead and cycle looked like when last drawn

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SongStrip)
};
