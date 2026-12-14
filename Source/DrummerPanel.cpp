#include "DrummerPanel.h"
#include "Theme.h"

namespace
{
    constexpr int titleWidth = 300; // lines up with the track headers above
    constexpr int cardGap = 8, cardHeight = 70, sliderLabelWidth = 58;
}

DrummerPanel::DrummerPanel()
{
    for (auto* slider : { &busySlider, &loudSlider })
    {
        addAndMakeVisible (*slider);
        slider->setSliderStyle (juce::Slider::LinearHorizontal);
        slider->setScrollWheelEnabled (false); // (drag or click to change it)
        slider->setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        slider->setRange (0.0, 1.0);
        slider->setWantsKeyboardFocus (false);
        // While dragging, nothing is rewritten; letting go rewrites the drums once.
        slider->onValueChange = [this, slider]
        {
            (slider == &busySlider ? settings.busy : settings.loud) = (float) slider->getValue();
            if (! slider->isMouseButtonDown())
                changed (false);
        };
        slider->onDragEnd = [this] { changed (false); };
    }
    busySlider.setTooltip ("Simple: a steady beat. Busy: more kicks, ghost notes and hats");
    loudSlider.setTooltip ("How hard the drummer plays");
    busySlider.setDoubleClickReturnValue (true, 0.5);
    loudSlider.setDoubleClickReturnValue (true, 0.6);

    addAndMakeVisible (fillsMenu);
    fillsMenu.setWantsKeyboardFocus (false);
    fillsMenu.addItem ("Fill every 4 bars", 4);
    fillsMenu.addItem ("Fill every 8 bars", 8);
    fillsMenu.addItem ("No fills", 100);
    fillsMenu.setTooltip ("How often the drummer plays a fill (and a crash after it)");
    fillsMenu.onChange = [this]
    {
        const int id = fillsMenu.getSelectedId();
        settings.fillEvery = id == 100 ? 0 : id;
        changed (false);
    };

    addAndMakeVisible (fillButton);
    fillButton.setWantsKeyboardFocus (false);
    fillButton.setColour (juce::TextButton::buttonColourId, Theme::accent);
    fillButton.onClick = [this] { if (onFill) onFill(); };

    addAndMakeVisible (variationButton);
    variationButton.setWantsKeyboardFocus (false);
    variationButton.setTooltip ("Another take on the same style");
    variationButton.onClick = [this]
    {
        settings.variation = (settings.variation + 1) % 1000;
        changed (true);
    };

    addAndMakeVisible (soundButton);
    soundButton.setWantsKeyboardFocus (false);
    soundButton.setTooltip ("Show this track's Smart Controls (its sound) instead");
    soundButton.onClick = [this] { if (onShowSmartControls) onShowSmartControls(); };

    updateButtons();
}

void DrummerPanel::showTrack (const juce::String& newName, juce::Colour newColour, const DrumGrooveSettings& newSettings, bool newHasPart)
{
    trackName = newName;
    trackColour = newColour;
    settings = newSettings;
    hasPart = newHasPart;

    // dontSendNotification: SHOWING the settings, not changing them.
    busySlider.setValue (settings.busy, juce::dontSendNotification);
    loudSlider.setValue (settings.loud, juce::dontSendNotification);
    fillsMenu.setSelectedId (settings.fillEvery == 0 ? 100 : settings.fillEvery, juce::dontSendNotification);
    for (auto* slider : { &busySlider, &loudSlider })
        slider->setColour (juce::Slider::thumbColourId, juce::Colours::white);
    updateButtons();
    repaint();
}

void DrummerPanel::setFillsLoop (bool newFillsLoop)
{
    if (newFillsLoop != fillsLoop)
    {
        fillsLoop = newFillsLoop;
        updateButtons();
    }
}

void DrummerPanel::updateButtons()
{
    fillButton.setButtonText (fillsLoop ? "Fill the loop with drums" : "Fill my song with drums");
    fillButton.setTooltip (fillsLoop ? "Write drums for the bars in the loop (the yellow bar)"
                                     : "Write drums from the start to the end of your song");
}

void DrummerPanel::changed (bool fillIfEmpty)
{
    // A copy: saving the change refreshes this panel (showTrack), which replaces `settings`.
    const auto newSettings = settings;
    if (onChange)
        onChange (newSettings, fillIfEmpty);
}

juce::Rectangle<int> DrummerPanel::getCardBounds (int style) const
{
    const int n = DrumGrooveSettings::numStyles;
    const int width = (cardsArea.getWidth() - (n - 1) * cardGap) / n;
    return { cardsArea.getX() + style * (width + cardGap), cardsArea.getY(), width, cardsArea.getHeight() };
}

int DrummerPanel::cardAt (juce::Point<int> position) const
{
    for (int style = 0; style < DrumGrooveSettings::numStyles; ++style)
        if (getCardBounds (style).contains (position))
            return style;
    return -1;
}

void DrummerPanel::paint (juce::Graphics& g)
{
    g.setColour (Theme::surface);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), Theme::radiusLarge);

    // Title on the left: "Drummer" and the track's name.
    auto title = getLocalBounds().removeFromLeft (titleWidth).reduced (20, 16);
    g.setColour (trackColour);
    g.fillRoundedRectangle (title.removeFromLeft (6).withHeight (46).toFloat(), 3.0f);
    title.removeFromLeft (12);
    g.setColour (Theme::textMuted);
    g.setFont (juce::FontOptions (Theme::textBody));
    g.drawText ("DRUMMER", title.removeFromTop (18), juce::Justification::centredLeft);
    g.setColour (Theme::text);
    g.setFont (juce::FontOptions (Theme::textLarge, juce::Font::bold));
    g.drawText (trackName, title.removeFromTop (28), juce::Justification::centredLeft);

    // The style cards.
    for (int style = 0; style < DrumGrooveSettings::numStyles; ++style)
    {
        const auto card = getCardBounds (style).toFloat();
        const bool chosen = (int) settings.style == style, hovered = style == hoveredCard;

        g.setColour (chosen ? Theme::raisedDown : (hovered ? Theme::raisedHover : Theme::raised));
        g.fillRoundedRectangle (card, Theme::radius);
        if (chosen)
        {
            g.setColour (trackColour);
            g.drawRoundedRectangle (card.reduced (1.0f), Theme::radius, 2.0f);
        }

        auto text = card.reduced (10.0f, 8.0f);
        g.setColour (Theme::text);
        g.setFont (juce::FontOptions (Theme::textControl, juce::Font::bold));
        g.drawText (DrumGroove::getStyleName ((DrumGrooveSettings::Style) style), text.removeFromTop (22.0f),
                    juce::Justification::centredLeft);
        g.setColour (Theme::textMuted);
        g.setFont (juce::FontOptions (Theme::textCaption));
        g.drawFittedText (DrumGroove::getStyleDescription ((DrumGrooveSettings::Style) style), text.toNearestInt(),
                          juce::Justification::topLeft, 2, 1.0f);
    }

    // The slider ends: "Simple ... Busy", "Soft ... Loud".
    g.setColour (Theme::textMuted);
    g.setFont (juce::FontOptions (Theme::textSmall));
    for (auto [slider, left, right] : { std::tuple { &busySlider, "Simple", "Busy" }, std::tuple { &loudSlider, "Soft", "Loud" } })
    {
        const auto b = slider->getBounds();
        g.drawText (left, b.withX (b.getX() - sliderLabelWidth).withWidth (sliderLabelWidth - 6), juce::Justification::centredRight);
        g.drawText (right, b.withX (b.getRight() + 6).withWidth (sliderLabelWidth), juce::Justification::centredLeft);
    }
}

void DrummerPanel::resized()
{
    auto area = getLocalBounds().reduced (0, 14);

    // Left: the buttons under the title.
    auto left = area.removeFromLeft (titleWidth).reduced (20, 0);
    left.removeFromTop (58);
    fillButton.setBounds (left.removeFromTop (34));
    left.removeFromTop (8);
    auto row = left.removeFromTop (30);
    soundButton.setBounds (row.removeFromRight (80));
    row.removeFromRight (8);
    variationButton.setBounds (row);

    // Right of that: style cards on top, sliders and the Fills menu below.
    area.removeFromRight (16);
    cardsArea = area.removeFromTop (cardHeight);
    area.removeFromTop (14);
    auto controls = area.removeFromTop (32);
    fillsMenu.setBounds (controls.removeFromRight (190));
    controls.removeFromRight (24);
    const int sliderWidth = juce::jmax (60, (controls.getWidth() - 4 * sliderLabelWidth - 24) / 2);
    controls.removeFromLeft (sliderLabelWidth);
    busySlider.setBounds (controls.removeFromLeft (sliderWidth));
    controls.removeFromLeft (2 * sliderLabelWidth + 24);
    loudSlider.setBounds (controls.removeFromLeft (sliderWidth));
}

void DrummerPanel::mouseMove (const juce::MouseEvent& e)
{
    const int card = cardAt (e.getPosition());
    setMouseCursor (card >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    if (card != hoveredCard)
    {
        hoveredCard = card;
        repaint (cardsArea);
    }
}

void DrummerPanel::mouseExit (const juce::MouseEvent&)
{
    hoveredCard = -1;
    repaint (cardsArea);
}

void DrummerPanel::mouseUp (const juce::MouseEvent& e)
{
    const int card = cardAt (e.getPosition());
    if (card < 0 || ! e.mouseWasClicked())
        return;

    settings.style = (DrumGrooveSettings::Style) card;
    repaint (cardsArea);
    changed (true);
}
