#include "SmartControlsPanel.h"

namespace
{
    constexpr int titleWidth = 300;   // lines up with the track headers above
    constexpr int knobWidth = 110;
}

SmartControlsPanel::SmartControlsPanel()
{
    const auto defaults = TrackEffects::getDefaults();

    for (int i = 0; i < TrackEffects::numKnobs; ++i)
    {
        auto& knob = knobs[(size_t) i];
        addAndMakeVisible (knob);
        knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag); // drag up/down (or left/right) to turn
        knob.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        knob.setRange (0.0, 1.0);
        knob.setDoubleClickReturnValue (true, defaults[(size_t) i]); // double-click = back to normal
        knob.setWantsKeyboardFocus (false);

        knob.onValueChange = [this, i]
        {
            if (shownEffects != nullptr)
            {
                shownEffects->setKnob (i, (float) knobs[(size_t) i].getValue());
                if (onKnobChanged)
                    onKnobChanged();
            }
        };
    }

    addAndMakeVisible (resetButton);
    resetButton.setWantsKeyboardFocus (false);
    resetButton.onClick = [this, defaults]
    {
        for (int i = 0; i < TrackEffects::numKnobs; ++i)
            knobs[(size_t) i].setValue (defaults[(size_t) i]); // (each one notifies, so the effects follow)
    };
}

void SmartControlsPanel::showTrack (const juce::String& newTrackName, juce::Colour newTrackColour, TrackEffects* effects)
{
    trackName = newTrackName;
    trackColour = newTrackColour;
    shownEffects = effects;

    for (int i = 0; i < TrackEffects::numKnobs; ++i)
    {
        auto& knob = knobs[(size_t) i];
        knob.setEnabled (effects != nullptr);
        knob.setColour (juce::Slider::rotarySliderFillColourId, trackColour);

        // dontSendNotification: we're SHOWING the track's settings, not changing them.
        if (effects != nullptr)
            knob.setValue (effects->getKnob (i), juce::dontSendNotification);
    }

    resetButton.setEnabled (effects != nullptr);
    repaint();
}

void SmartControlsPanel::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff26282d));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);

    // Title on the left: "Smart Controls" and the track's name.
    auto title = getLocalBounds().removeFromLeft (titleWidth).reduced (20, 16);
    g.setColour (trackColour);
    g.fillRoundedRectangle (title.removeFromLeft (6).toFloat(), 3.0f);
    title.removeFromLeft (12);

    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (13.0f));
    g.drawText ("SMART CONTROLS", title.removeFromTop (18), juce::Justification::centredLeft);
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText (trackName, title.removeFromTop (28), juce::Justification::centredLeft);

    // A name under each knob.
    g.setColour (juce::Colours::lightgrey);
    g.setFont (juce::FontOptions (14.0f));
    for (int i = 0; i < TrackEffects::numKnobs; ++i)
    {
        const auto knobArea = knobs[(size_t) i].getBounds();
        g.drawText (TrackEffects::getKnobName (i), knobArea.withY (knobArea.getBottom()).withHeight (20),
                    juce::Justification::centred);
    }
}

void SmartControlsPanel::resized()
{
    auto area = getLocalBounds().reduced (0, 10);
    area.removeFromLeft (titleWidth);
    resetButton.setBounds (area.removeFromRight (90).withSizeKeepingCentre (70, 28));

    area.removeFromBottom (20); // room for the knob names
    for (auto& knob : knobs)
        knob.setBounds (area.removeFromLeft (knobWidth).reduced (14, 0));
}
