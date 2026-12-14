#include "BandSketchLookAndFeel.h"
#include "Theme.h"

BandSketchLookAndFeel::BandSketchLookAndFeel()
{
    // The base colour scheme covers every control we don't draw ourselves.
    setColourScheme ({ Theme::background,   // window background
                       Theme::raised,       // widget background
                       Theme::surface,      // menu background
                       Theme::border,       // outline
                       Theme::text,         // default text
                       Theme::accent,       // default fill
                       Theme::text,         // highlighted text
                       Theme::accent,       // highlighted fill
                       Theme::text });      // menu text

    if (Theme::fontName().isNotEmpty())
        setDefaultSansSerifTypefaceName (Theme::fontName());

    using namespace juce;
    setColour (ResizableWindow::backgroundColourId, Theme::background);
    setColour (DocumentWindow::textColourId, Theme::text);

    setColour (TextButton::buttonColourId, Theme::raised);
    setColour (TextButton::buttonOnColourId, Theme::accent);
    setColour (TextButton::textColourOffId, Theme::text);
    setColour (TextButton::textColourOnId, Colours::white);

    setColour (ToggleButton::textColourId, Theme::text);
    setColour (ToggleButton::tickColourId, Colours::white);
    setColour (ToggleButton::tickDisabledColourId, Theme::textFaint);

    setColour (ComboBox::backgroundColourId, Theme::raised);
    setColour (ComboBox::outlineColourId, Colours::transparentBlack);
    setColour (ComboBox::textColourId, Theme::text);
    setColour (ComboBox::arrowColourId, Theme::textMuted);
    setColour (ComboBox::focusedOutlineColourId, Theme::accent);

    setColour (PopupMenu::backgroundColourId, Theme::surface);
    setColour (PopupMenu::textColourId, Theme::text);
    setColour (PopupMenu::headerTextColourId, Theme::textMuted);
    setColour (PopupMenu::highlightedBackgroundColourId, Theme::accent.withAlpha (0.22f));
    setColour (PopupMenu::highlightedTextColourId, Colours::white);

    setColour (Slider::backgroundColourId, Theme::well);
    setColour (Slider::trackColourId, Theme::accent);
    setColour (Slider::thumbColourId, Theme::text);
    setColour (Slider::rotarySliderFillColourId, Theme::accent);
    setColour (Slider::rotarySliderOutlineColourId, Theme::raisedDown);
    setColour (Slider::textBoxTextColourId, Theme::text);
    setColour (Slider::textBoxBackgroundColourId, Theme::raised);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId, Theme::accent.withAlpha (0.4f));

    setColour (Label::textColourId, Theme::text);
    setColour (Label::outlineColourId, Colours::transparentBlack);

    setColour (TextEditor::backgroundColourId, Theme::raised);
    setColour (TextEditor::textColourId, Theme::text);
    setColour (TextEditor::outlineColourId, Colours::transparentBlack);
    setColour (TextEditor::focusedOutlineColourId, Theme::accent);
    setColour (TextEditor::highlightColourId, Theme::accent.withAlpha (0.4f));
    setColour (CaretComponent::caretColourId, Theme::accent);

    setColour (ListBox::backgroundColourId, Theme::raised);
    setColour (ListBox::outlineColourId, Colours::transparentBlack);
    setColour (ListBox::textColourId, Theme::text);

    setColour (ScrollBar::thumbColourId, Theme::textFaint);
    setColour (TooltipWindow::backgroundColourId, Theme::raised);
    setColour (TooltipWindow::textColourId, Theme::text);
    setColour (TooltipWindow::outlineColourId, Theme::border);

    setColour (AlertWindow::backgroundColourId, Theme::surface);
    setColour (AlertWindow::textColourId, Theme::text);
    setColour (AlertWindow::outlineColourId, Theme::border);
}

//==============================================================================
// Buttons

void BandSketchLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour& backgroundColour,
                                                  bool isHighlighted, bool isDown)
{
    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const float cornerSize = juce::jmin (Theme::radius, bounds.getHeight() * 0.5f);

    // Standard buttons use the theme's hover/pressed shades; coloured ones
    // (Play, Record, M, S...) just get a little lighter.
    auto colour = backgroundColour;
    if (colour == Theme::raised)
        colour = isDown ? Theme::raisedDown : isHighlighted ? Theme::raisedHover : Theme::raised;
    else if (isDown)
        colour = colour.brighter (0.18f);
    else if (isHighlighted)
        colour = colour.brighter (0.09f);

    if (! button.isEnabled())
        colour = colour.withMultipliedAlpha (0.45f);

    // Buttons joined edge to edge (like the BPM - and +) keep square inner corners.
    const bool flatLeft = button.isConnectedOnLeft(), flatRight = button.isConnectedOnRight();
    const bool flatTop = button.isConnectedOnTop(), flatBottom = button.isConnectedOnBottom();
    juce::Path shape;
    shape.addRoundedRectangle (bounds.getX(), bounds.getY(), bounds.getWidth(), bounds.getHeight(), cornerSize, cornerSize,
                               ! (flatLeft || flatTop), ! (flatRight || flatTop), ! (flatLeft || flatBottom), ! (flatRight || flatBottom));

    g.setColour (colour);
    g.fillPath (shape);
}

juce::Font BandSketchLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return juce::FontOptions (juce::jlimit (Theme::textSmall, Theme::textControl, (float) buttonHeight * 0.5f));
}

void BandSketchLookAndFeel::drawTickBox (juce::Graphics& g, juce::Component& component, float x, float y, float w, float h,
                                         bool ticked, bool isEnabled, bool isHighlighted, bool)
{
    const auto box = juce::Rectangle<float> (x, y, w, h).reduced (1.0f);

    g.setColour (ticked ? Theme::accent : (isHighlighted ? Theme::raisedDown : Theme::raisedHover));
    g.fillRoundedRectangle (box, Theme::radiusSmall);

    if (ticked)
    {
        juce::Path tick;
        tick.startNewSubPath (box.getX() + box.getWidth() * 0.25f, box.getCentreY());
        tick.lineTo (box.getX() + box.getWidth() * 0.43f, box.getY() + box.getHeight() * 0.7f);
        tick.lineTo (box.getX() + box.getWidth() * 0.76f, box.getY() + box.getHeight() * 0.3f);
        g.setColour (component.findColour (juce::ToggleButton::tickColourId).withMultipliedAlpha (isEnabled ? 1.0f : 0.5f));
        g.strokePath (tick, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

//==============================================================================
// Dropdowns and menus

void BandSketchLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool isDown,
                                          int, int, int, int, juce::ComboBox& box)
{
    const auto bounds = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);
    const bool hover = box.isMouseOver (true);

    auto colour = box.findColour (juce::ComboBox::backgroundColourId);
    if (colour == Theme::raised)
        colour = isDown ? Theme::raisedDown : hover ? Theme::raisedHover : Theme::raised;
    if (! box.isEnabled())
        colour = colour.withMultipliedAlpha (0.45f);

    g.setColour (colour);
    g.fillRoundedRectangle (bounds, juce::jmin (Theme::radius, bounds.getHeight() * 0.5f));

    // A small chevron on the right.
    const float size = juce::jmin (8.0f, (float) height * 0.3f);
    const float cx = (float) width - 14.0f, cy = (float) height * 0.5f;
    juce::Path chevron;
    chevron.startNewSubPath (cx - size * 0.5f, cy - size * 0.25f);
    chevron.lineTo (cx, cy + size * 0.25f);
    chevron.lineTo (cx + size * 0.5f, cy - size * 0.25f);
    g.setColour (box.findColour (juce::ComboBox::arrowColourId).withMultipliedAlpha (box.isEnabled() ? 1.0f : 0.5f));
    g.strokePath (chevron, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Font BandSketchLookAndFeel::getComboBoxFont (juce::ComboBox& box)
{
    return juce::FontOptions (juce::jlimit (Theme::textSmall, Theme::textLabel, (float) box.getHeight() * 0.62f));
}

void BandSketchLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (4, 1, box.getWidth() - 26, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
    label.setMinimumHorizontalScale (1.0f); // long names end in "..." instead of being squashed
}

void BandSketchLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
    g.setColour (Theme::border);
    g.drawRect (0, 0, width, height, 1);
}

juce::Font BandSketchLookAndFeel::getPopupMenuFont()
{
    return juce::FontOptions (Theme::textControl);
}

//==============================================================================
// Sliders and knobs

void BandSketchLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                                              float sliderPos, float minSliderPos, float maxSliderPos,
                                              juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style != juce::Slider::LinearHorizontal && style != juce::Slider::LinearVertical)
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, minSliderPos, maxSliderPos, style, slider);
        return;
    }

    const bool vertical = style == juce::Slider::LinearVertical;
    const auto area = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
    const float alpha = slider.isEnabled() ? 1.0f : 0.45f;
    constexpr float thickness = 4.0f;

    // The track: a thin well, filled up to the value.
    const auto track = vertical ? juce::Rectangle<float> (area.getCentreX() - thickness * 0.5f, area.getY(), thickness, area.getHeight())
                                : juce::Rectangle<float> (area.getX(), area.getCentreY() - thickness * 0.5f, area.getWidth(), thickness);
    g.setColour (slider.findColour (juce::Slider::backgroundColourId).withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (track, thickness * 0.5f);

    const auto filled = vertical ? track.withTop (sliderPos) : track.withRight (sliderPos);
    g.setColour (slider.findColour (juce::Slider::trackColourId).withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (filled, thickness * 0.5f);

    if (vertical)
    {
        // A fader cap, like a real mixing desk.
        const float capWidth = juce::jmin (30.0f, area.getWidth() - 2.0f), capHeight = 16.0f;
        const auto cap = juce::Rectangle<float> (capWidth, capHeight).withCentre ({ area.getCentreX(), sliderPos });
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (cap.translated (0.0f, 1.5f), 4.0f);
        g.setColour ((slider.isMouseOverOrDragging() ? Theme::raisedDown.brighter (0.15f) : Theme::raisedDown).withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (cap, 4.0f);
        g.setColour (Theme::text.withMultipliedAlpha (alpha));
        g.fillRect (cap.getX() + 5.0f, cap.getCentreY() - 0.75f, cap.getWidth() - 10.0f, 1.5f);
    }
    else
    {
        // A round thumb (a little bigger while you hover or drag it).
        const float diameter = slider.isMouseOverOrDragging() ? 15.0f : 13.0f;
        const auto thumb = juce::Rectangle<float> (diameter, diameter).withCentre ({ sliderPos, area.getCentreY() });
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillEllipse (thumb.translated (0.0f, 1.0f));
        g.setColour (slider.findColour (juce::Slider::thumbColourId).withMultipliedAlpha (alpha));
        g.fillEllipse (thumb);
    }
}

void BandSketchLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                              float position, float startAngle, float endAngle, juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (3.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float lineWidth = juce::jmax (3.0f, radius * 0.14f);
    const float arcRadius = radius - lineWidth * 0.5f;
    const float alpha = slider.isEnabled() ? 1.0f : 0.45f;
    const float angle = startAngle + position * (endAngle - startAngle);

    const auto arc = [&] (float from, float to)
    {
        juce::Path path;
        path.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, from, to, true);
        return path;
    };
    const juce::PathStrokeType stroke (lineWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    // The full range, then the value. Pan (a range either side of zero) fills
    // outwards from the middle.
    g.setColour (slider.findColour (juce::Slider::rotarySliderOutlineColourId).withMultipliedAlpha (alpha));
    g.strokePath (arc (startAngle, endAngle), stroke);

    const bool fromMiddle = slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0;
    const float from = fromMiddle ? (startAngle + endAngle) * 0.5f : startAngle;
    if (std::abs (angle - from) > 0.01f)
    {
        g.setColour (slider.findColour (juce::Slider::rotarySliderFillColourId).withMultipliedAlpha (alpha));
        g.strokePath (arc (juce::jmin (from, angle), juce::jmax (from, angle)), stroke);
    }

    // The knob itself, with a pointer line.
    const float knobRadius = arcRadius - lineWidth * 1.4f;
    if (knobRadius > 4.0f)
    {
        g.setColour (juce::Colours::black.withAlpha (0.3f));
        g.fillEllipse (juce::Rectangle<float> (knobRadius * 2.0f, knobRadius * 2.0f).withCentre (centre.translated (0.0f, 1.5f)));
        g.setColour ((slider.isMouseOverOrDragging() ? Theme::raisedDown.brighter (0.1f) : Theme::raisedDown).withMultipliedAlpha (alpha));
        g.fillEllipse (juce::Rectangle<float> (knobRadius * 2.0f, knobRadius * 2.0f).withCentre (centre));

        const auto tip = centre.getPointOnCircumference (knobRadius * 0.78f, angle);
        const auto base = centre.getPointOnCircumference (knobRadius * 0.25f, angle);
        g.setColour (Theme::text.withMultipliedAlpha (alpha));
        g.drawLine ({ base, tip }, juce::jmax (2.0f, knobRadius * 0.12f));
    }
}

juce::Label* BandSketchLookAndFeel::createSliderTextBox (juce::Slider& slider)
{
    auto* label = LookAndFeel_V4::createSliderTextBox (slider);
    label->setFont (juce::FontOptions (Theme::textControl));
    return label;
}

//==============================================================================
// Scrollbars, tooltips, text fields

void BandSketchLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar& bar, int x, int y, int width, int height,
                                           bool isVertical, int thumbStart, int thumbSize, bool isMouseOver, bool isMouseDown)
{
    if (thumbSize <= 0)
        return;

    // Just a slim rounded thumb: no track, no arrows.
    const float thickness = (isMouseOver || isMouseDown) ? 8.0f : 5.0f;
    const auto area = juce::Rectangle<int> (x, y, width, height).toFloat();
    const auto thumb = isVertical ? juce::Rectangle<float> (area.getCentreX() - thickness * 0.5f, (float) thumbStart, thickness, (float) thumbSize)
                                  : juce::Rectangle<float> ((float) thumbStart, area.getCentreY() - thickness * 0.5f, (float) thumbSize, thickness);

    const auto colour = bar.findColour (juce::ScrollBar::thumbColourId);
    g.setColour (isMouseDown ? Theme::textMuted : isMouseOver ? colour.brighter (0.25f) : colour.withAlpha (0.8f));
    g.fillRoundedRectangle (thumb.reduced (0.0f, 1.0f), thickness * 0.5f);
}

void BandSketchLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height)
{
    const auto bounds = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height);
    g.setColour (findColour (juce::TooltipWindow::backgroundColourId));
    g.fillRoundedRectangle (bounds, Theme::radiusSmall);
    g.setColour (findColour (juce::TooltipWindow::outlineColourId));
    g.drawRoundedRectangle (bounds.reduced (0.5f), Theme::radiusSmall, 1.0f);

    g.setColour (findColour (juce::TooltipWindow::textColourId));
    g.setFont (juce::FontOptions (Theme::textBody));
    g.drawFittedText (text, bounds.reduced (10.0f, 6.0f).toNearestInt(), juce::Justification::centredLeft, 4);
}

juce::Rectangle<int> BandSketchLookAndFeel::getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                                              juce::Rectangle<int> parentArea)
{
    const juce::Font font { juce::FontOptions (Theme::textBody) };
    const int width = juce::jmin (360, juce::roundToInt (juce::GlyphArrangement::getStringWidth (font, tipText)) + 22);
    const int lines = juce::jmax (1, (int) std::ceil (juce::GlyphArrangement::getStringWidth (font, tipText) / 340.0f));
    const int height = lines * 18 + 12;

    return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (width + 12) : screenPos.x + 24,
                                 screenPos.y > parentArea.getCentreY() ? screenPos.y - (height + 6) : screenPos.y + 6,
                                 width, height)
        .constrainedWithin (parentArea);
}

void BandSketchLookAndFeel::fillTextEditorBackground (juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    g.setColour (editor.findColour (juce::TextEditor::backgroundColourId));
    g.fillRoundedRectangle (juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height), Theme::radiusSmall);
}

void BandSketchLookAndFeel::drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    if (editor.isEnabled() && editor.hasKeyboardFocus (true) && ! editor.isReadOnly())
    {
        g.setColour (editor.findColour (juce::TextEditor::focusedOutlineColourId));
        g.drawRoundedRectangle (juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.75f), Theme::radiusSmall, 1.5f);
    }
}
