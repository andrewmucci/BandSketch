#include "MixerComponent.h"
#include "Theme.h"

namespace
{
    constexpr int stripWidth = 96;
    constexpr int stripGap = 8;

    juce::String volumeText (float gain)
    {
        if (gain <= 0.0001f)
            return "-inf dB";
        const float db = juce::Decibels::gainToDecibels (gain);
        return (db > 0.05f ? "+" : "") + juce::String (db, 1) + " dB";
    }

    juce::String panText (float pan)
    {
        const int amount = juce::roundToInt (std::abs (pan) * 100.0f);
        if (amount == 0)
            return "C";
        return (pan < 0.0f ? "L " : "R ") + juce::String (amount);
    }
}

//==============================================================================
// One channel strip.

class MixerComponent::Strip : public juce::Component
{
public:
    Strip (StripInfo infoToUse, std::function<void()>& changed)
        : info (std::move (infoToUse)), onChanged (changed)
    {
        const bool isMaster = info.pan == nullptr;

        if (! isMaster)
        {
            addAndMakeVisible (panKnob);
            panKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            panKnob.setScrollWheelEnabled (false); // (the wheel scrolls; drag to change it)
            panKnob.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            panKnob.setRange (-1.0, 1.0);
            panKnob.setDoubleClickReturnValue (true, 0.0); // double-click: back to the middle
            panKnob.setTooltip ("Pan: where the track sits between the left and right speakers (double-click for the middle)");
            panKnob.setWantsKeyboardFocus (false);
            panKnob.setColour (juce::Slider::rotarySliderFillColourId, info.colour);
            panKnob.onValueChange = [this]
            {
                info.pan->store ((float) panKnob.getValue());
                panLabel.setText (panText ((float) panKnob.getValue()), juce::dontSendNotification);
                if (onChanged) onChanged();
            };

            addAndMakeVisible (panLabel);
            panLabel.setJustificationType (juce::Justification::centred);
            panLabel.setFont (juce::FontOptions (Theme::textSmall));
            panLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);

            for (auto* button : { &muteButton, &soloButton })
            {
                addAndMakeVisible (*button);
                button->setClickingTogglesState (true);
                button->setWantsKeyboardFocus (false);
            }
            muteButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4a78c2));
            soloButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd8b23a));
            muteButton.onClick = [this] { info.muted->store (muteButton.getToggleState()); if (onChanged) onChanged(); };
            soloButton.onClick = [this] { info.soloed->store (soloButton.getToggleState()); if (onChanged) onChanged(); };
        }

        addAndMakeVisible (fader);
        fader.setSliderStyle (juce::Slider::LinearVertical);
        fader.setScrollWheelEnabled (false); // (the wheel scrolls; drag to change it)
        fader.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        fader.setRange (0.0, info.maxVolume);
        fader.setSkewFactorFromMidPoint (info.maxVolume * 0.3); // more room for the useful, quieter settings
        fader.setDoubleClickReturnValue (true, info.defaultVolume);
        fader.setWantsKeyboardFocus (false);
        fader.setColour (juce::Slider::trackColourId, info.colour.withAlpha (0.6f));
        fader.onValueChange = [this]
        {
            info.volume->store ((float) fader.getValue());
            volumeLabel.setText (volumeText ((float) fader.getValue()), juce::dontSendNotification);
            if (onChanged) onChanged();
        };

        addAndMakeVisible (volumeLabel);
        volumeLabel.setJustificationType (juce::Justification::centred);
        volumeLabel.setFont (juce::FontOptions (Theme::textSmall));
        volumeLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);

        refresh();
    }

    void refresh()
    {
        // Show the settings as they are now (unless you're dragging that control).
        if (! fader.isMouseButtonDown())
        {
            fader.setValue (info.volume->load(), juce::dontSendNotification);
            volumeLabel.setText (volumeText (info.volume->load()), juce::dontSendNotification);
        }

        if (info.pan != nullptr)
        {
            if (! panKnob.isMouseButtonDown())
            {
                panKnob.setValue (info.pan->load(), juce::dontSendNotification);
                panLabel.setText (panText (info.pan->load()), juce::dontSendNotification);
            }
            muteButton.setToggleState (info.muted->load(), juce::dontSendNotification);
            soloButton.setToggleState (info.soloed->load(), juce::dontSendNotification);
        }

        const float newLevel = info.level ? info.level() : 0.0f;
        if (std::abs (newLevel - shownLevel) > 0.0005f)
        {
            shownLevel = newLevel;
            repaint (meterArea);
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        g.setColour (Theme::raised);
        g.fillRoundedRectangle (bounds, 6.0f);
        if (selected)
        {
            g.setColour (info.colour.withAlpha (0.75f));
            g.drawRoundedRectangle (bounds.reduced (0.75f), 6.0f, 1.5f);
        }

        // The track's colour along the top, and its name.
        g.setColour (info.colour);
        g.fillRoundedRectangle (bounds.withHeight (6.0f), 3.0f);
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (Theme::textBody, juce::Font::bold));
        g.drawFittedText (info.name, nameArea, juce::Justification::centred, 2);

        // The meter: green, yellow near the top, red if it's clipping.
        const auto meter = meterArea.toFloat();
        g.setColour (juce::Colour (0xff1c1d21));
        g.fillRoundedRectangle (meter, 2.0f);

        const float db = juce::Decibels::gainToDecibels (shownLevel, -60.0f);
        const float fraction = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f); // -60 dB at the bottom, +6 at the top
        if (fraction > 0.0f)
        {
            const auto lit = meter.withTop (meter.getBottom() - meter.getHeight() * fraction);
            g.setColour (db > 0.0f ? juce::Colour (0xffe8625c) : db > -6.0f ? juce::Colour (0xffe8c547) : juce::Colour (0xff5cc76a));
            g.fillRoundedRectangle (lit, 2.0f);
        }

        // A tick at 0 dB (full volume: above this, it may distort).
        g.setColour (juce::Colours::white.withAlpha (0.4f));
        g.fillRect (meter.getX() - 2.0f, meter.getBottom() - meter.getHeight() * (60.0f / 66.0f), meter.getWidth() + 4.0f, 1.0f);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (6);
        area.removeFromTop (6);
        nameArea = area.removeFromTop (34);

        if (info.pan != nullptr)
        {
            panKnob.setBounds (area.removeFromTop (46).withSizeKeepingCentre (46, 46));
            panLabel.setBounds (area.removeFromTop (16));
            auto buttons = area.removeFromBottom (26);
            muteButton.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2).reduced (2, 0));
            soloButton.setBounds (buttons.reduced (2, 0));
            area.removeFromBottom (4);
        }
        else
        {
            area.removeFromTop (62); // line the Master fader up with the others
            area.removeFromBottom (30);
        }

        volumeLabel.setBounds (area.removeFromBottom (18));
        area.removeFromBottom (4);

        auto faderColumn = area.withSizeKeepingCentre (60, area.getHeight());
        meterArea = faderColumn.removeFromRight (10);
        faderColumn.removeFromRight (6);
        fader.setBounds (faderColumn);
    }

    void setSelected (bool shouldBeSelected)
    {
        if (selected != shouldBeSelected)
        {
            selected = shouldBeSelected;
            repaint();
        }
    }

    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }
    std::function<void()> onClick;

private:
    StripInfo info;
    bool selected = false;
    std::function<void()>& onChanged;

    juce::Slider panKnob, fader;
    juce::Label panLabel, volumeLabel;
    juce::TextButton muteButton { "M" }, soloButton { "S" };

    juce::Rectangle<int> nameArea, meterArea;
    float shownLevel = 0.0f;
};

//==============================================================================

MixerComponent::MixerComponent()
{
    addAndMakeVisible (viewport);
    viewport.setViewedComponent (&stripHolder, false);
    viewport.setScrollBarsShown (false, true); // sideways only
}

MixerComponent::~MixerComponent() = default;

void MixerComponent::setStrips (std::vector<StripInfo> tracks, StripInfo master)
{
    // Only rebuild when something visible changed (this is called ~30 times a second).
    juce::String signature;
    for (const auto& strip : tracks)
        signature << strip.name << "|" << strip.colour.toString() << "|" << juce::String::toHexString ((juce::pointer_sized_int) strip.volume) << ";";

    if (signature == shownSignature && masterStrip != nullptr)
        return;

    shownSignature = signature;
    strips.clear();
    for (auto& info : tracks)
    {
        strips.push_back (std::make_unique<Strip> (std::move (info), onChanged));
        stripHolder.addAndMakeVisible (*strips.back());
        strips.back()->onClick = [this, position = (int) strips.size() - 1] { if (onSelect) onSelect (position); };
        strips.back()->setSelected ((int) strips.size() - 1 == selectedPosition);
    }

    masterStrip = std::make_unique<Strip> (std::move (master), onChanged);
    addAndMakeVisible (*masterStrip);
    resized();
}

void MixerComponent::refresh()
{
    for (auto& strip : strips)
        strip->refresh();
    if (masterStrip != nullptr)
        masterStrip->refresh();
}

void MixerComponent::setSelected (int position)
{
    selectedPosition = position;
    for (int i = 0; i < (int) strips.size(); ++i)
        strips[(size_t) i]->setSelected (i == position);
}

void MixerComponent::showStrip (int position)
{
    if (position < 0 || position >= (int) strips.size())
        return;
    const auto strip = strips[(size_t) position]->getBounds();
    const int left = viewport.getViewPositionX(), width = viewport.getViewWidth();
    if (strip.getX() < left || strip.getRight() > left + width)
        viewport.setViewPosition (juce::jmax (0, strip.getX() - stripGap), 0);
}

void MixerComponent::paint (juce::Graphics& g)
{
    g.setColour (Theme::surface);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);

    // A line between the tracks and the Master strip.
    if (masterStrip != nullptr)
    {
        g.setColour (juce::Colour (0xff3a3c42));
        g.fillRect (masterStrip->getX() - stripGap, 10, 1, getHeight() - 20);
    }
}

void MixerComponent::resized()
{
    auto area = getLocalBounds().reduced (10);

    if (masterStrip != nullptr)
    {
        masterStrip->setBounds (area.removeFromRight (stripWidth));
        area.removeFromRight (stripGap * 2);
    }

    viewport.setBounds (area);
    const int height = area.getHeight() - viewport.getScrollBarThickness(); // (room for the sideways scrollbar)
    stripHolder.setSize (juce::jmax (area.getWidth(), (int) strips.size() * (stripWidth + stripGap)), juce::jmax (100, height));

    int x = 0;
    for (auto& strip : strips)
    {
        strip->setBounds (x, 0, stripWidth, stripHolder.getHeight());
        x += stripWidth + stripGap;
    }
}
