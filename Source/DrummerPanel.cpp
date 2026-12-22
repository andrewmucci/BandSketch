#include "DrummerPanel.h"
#include "Theme.h"

namespace
{
    constexpr int titleWidth = 300; // lines up with the track headers above
    constexpr int cardGap = 8, cardHeight = 70, sliderLabelWidth = 58;
    constexpr int controlGap = 8, sliderGap = 24, minimumSliderWidth = 60;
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

    addAndMakeVisible (hiHatMenu);
    hiHatMenu.setWantsKeyboardFocus (false);
    for (int i = 0; i < DrumGrooveSettings::numHiHats; ++i)
        hiHatMenu.addItem (DrumGroove::getHiHatName ((DrumGrooveSettings::HiHat) i), i + 1);
    hiHatMenu.onChange = [this]
    {
        settings.hiHat = (DrumGrooveSettings::HiHat) (hiHatMenu.getSelectedId() - 1);
        hiHatMenu.setTooltip (DrumGroove::getHiHatDescription (settings.hiHat));
        changed (false);
    };

    addAndMakeVisible (fillButton);
    fillButton.setWantsKeyboardFocus (false);
    fillButton.setColour (juce::TextButton::buttonColourId, Theme::accent);
    fillButton.onClick = [this] { if (onFill) onFill(); };

    addAndMakeVisible (grooveButton);
    grooveButton.setWantsKeyboardFocus (false);
    grooveButton.onClick = [this] { showGrooveMenu(); };

    for (auto [button, bars] : { std::pair { &fourBarsButton, 4 }, std::pair { &eightBarsButton, 8 } })
    {
        addAndMakeVisible (*button);
        button->setWantsKeyboardFocus (false);
        button->setTooltip ("Add " + juce::String (bars) + " bars of drums where the playhead is. Copy or drag them anywhere");
        button->onClick = [this, bars = bars] { if (onAddBars) onAddBars (bars); };
    }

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

    addAndMakeVisible (playButton);
    playButton.setWantsKeyboardFocus (false);
    playButton.setTooltip ("Play the drums yourself with your computer's keys (K)");
    playButton.onClick = [this] { if (onPlay) onPlay(); };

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
    hiHatMenu.setSelectedId ((int) settings.hiHat + 1, juce::dontSendNotification);
    hiHatMenu.setTooltip (DrumGroove::getHiHatDescription (settings.hiHat));
    updateGrooveMenu();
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

void DrummerPanel::updateGrooveMenu()
{
    grooveButton.setButtonText (juce::String (DrumGroove::getGrooveName (settings.style, settings.groove))
                                + juce::String::fromUTF8 ("  \xe2\x96\xbe")); // "Boom Bap  v"
    grooveButton.setTooltip (DrumGroove::getGrooveDescription (settings.style, settings.groove));
}

void DrummerPanel::showGrooveMenu()
{
    // The style's famous beats, then "Drummer's choice" (made up from the sliders).
    juce::PopupMenu menu;
    menu.addSectionHeader (juce::String (DrumGroove::getStyleName (settings.style)) + " beats");
    const int n = DrumGroove::getNumGrooves (settings.style);
    for (int groove = 1; groove <= n; ++groove)
        menu.addItem (groove + 1, juce::String (DrumGroove::getGrooveName (settings.style, groove)) + "   ("
                                  + DrumGroove::getGrooveDescription (settings.style, groove) + ")",
                      true, settings.groove == groove);
    if (n > 0)
        menu.addSeparator();
    menu.addItem (1, "Drummer's choice   (made up from Simple/Busy)", true, settings.groove == 0);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&grooveButton),
                        [safeThis = juce::Component::SafePointer<DrummerPanel> (this)] (int id)
    {
        if (safeThis == nullptr || id <= 0 || id - 1 == safeThis->settings.groove)
            return;
        safeThis->settings.groove = id - 1;
        safeThis->updateGrooveMenu();
        safeThis->changed (true);
    });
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
    g.drawText (trackName, title.removeFromTop (28).withRight (playButton.getX() - 8), juce::Justification::centredLeft);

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
    playButton.setBounds (left.removeFromTop (58).withTrimmedTop (6).removeFromTop (34).removeFromRight (104));
    fillButton.setBounds (left.removeFromTop (34));
    left.removeFromTop (8);
    auto row = left.removeFromTop (30);
    const int third = (row.getWidth() - 16) / 3;
    fourBarsButton.setBounds (row.removeFromLeft (third));
    row.removeFromLeft (8);
    eightBarsButton.setBounds (row.removeFromLeft (third));
    row.removeFromLeft (8);
    soundButton.setBounds (row);

    // Right of that: style cards on top, sliders and the menus below.
    area.removeFromRight (16);

    // One row if the sliders fit between the buttons and the menus...
    const int rowWidth = area.getWidth();
    const int grooveWidth = juce::jlimit (150, 210, rowWidth / 6), variationWidth = 120;
    const int menuWidth = juce::jlimit (130, 170, rowWidth / 7);
    const int slidersWidth = rowWidth - grooveWidth - variationWidth - 2 * menuWidth - 3 * controlGap - sliderGap / 2;
    const auto placeSliders = [this] (juce::Rectangle<int> row)
    {
        const int width = (row.getWidth() - 4 * sliderLabelWidth - sliderGap) / 2;
        row.removeFromLeft (sliderLabelWidth);
        busySlider.setBounds (row.removeFromLeft (width));
        row.removeFromLeft (2 * sliderLabelWidth + sliderGap);
        loudSlider.setBounds (row.removeFromLeft (width));
    };

    if (slidersWidth >= 4 * sliderLabelWidth + sliderGap + 2 * minimumSliderWidth)
    {
        cardsArea = area.removeFromTop (cardHeight);
        area.removeFromTop (14);
        auto controls = area.removeFromTop (32);
        grooveButton.setBounds (controls.removeFromLeft (grooveWidth));
        controls.removeFromLeft (controlGap);
        variationButton.setBounds (controls.removeFromLeft (variationWidth));
        controls.removeFromLeft (controlGap);
        fillsMenu.setBounds (controls.removeFromRight (menuWidth));
        controls.removeFromRight (controlGap);
        hiHatMenu.setBounds (controls.removeFromRight (menuWidth));
        controls.removeFromRight (sliderGap / 2);
        placeSliders (controls);
        return;
    }

    // ...or, in a smaller window, the sliders get a row of their own.
    cardsArea = area.removeFromTop (66);
    area.removeFromTop (8);
    auto controls = area.removeFromTop (30);
    const int width = (rowWidth - 3 * controlGap) / 4;
    for (auto* c : { (juce::Component*) &grooveButton, (juce::Component*) &variationButton,
                     (juce::Component*) &hiHatMenu, (juce::Component*) &fillsMenu })
    {
        c->setBounds (controls.removeFromLeft (width));
        controls.removeFromLeft (controlGap);
    }
    area.removeFromTop (6);
    placeSliders (area.removeFromTop (30));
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

    if ((int) settings.style != card)
        settings.groove = DrumGroove::getNumGrooves ((DrumGrooveSettings::Style) card) > 0 ? 1 : 0; // a famous beat to start with
    settings.style = (DrumGrooveSettings::Style) card;
    updateGrooveMenu();
    repaint (cardsArea);
    changed (true);
}
