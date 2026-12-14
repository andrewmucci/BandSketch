#include "NewTrackChooser.h"
#include "Theme.h"

namespace
{
    constexpr int tileWidth = 170, tileHeight = 150, gap = 10, margin = 12, titleHeight = 34;
}

NewTrackChooser::NewTrackChooser (std::function<void (Kind)> chosen, bool canAddAudio, bool canAddInstrument)
    : onChosen (std::move (chosen))
{
    tiles = { { Kind::voiceOrGuitar, "Voice or Guitar", "Record from your microphone or audio interface", canAddAudio, {} },
              { Kind::keyboard,      "Keyboard",        "Play a piano or other instrument with your MIDI keyboard", canAddInstrument, {} },
              { Kind::drums,         "Drums",           "A drum machine: play it, or draw a beat in steps", canAddInstrument, {} } };

    for (size_t i = 0; i < tiles.size(); ++i)
        tiles[i].area = { margin + (int) i * (tileWidth + gap), margin + titleHeight, tileWidth, tileHeight };

    setSize (2 * margin + 3 * tileWidth + 2 * gap, 2 * margin + titleHeight + tileHeight);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

int NewTrackChooser::tileAt (juce::Point<int> p) const
{
    for (size_t i = 0; i < tiles.size(); ++i)
        if (tiles[i].area.contains (p) && tiles[i].enabled)
            return (int) i;
    return -1;
}

void NewTrackChooser::paint (juce::Graphics& g)
{
    g.setColour (Theme::text);
    g.setFont (juce::FontOptions (Theme::textTitle, juce::Font::bold));
    g.drawText ("What do you want to record?", getLocalBounds().reduced (margin + 4, margin).removeFromTop (titleHeight - 8),
                juce::Justification::centredLeft);

    for (size_t i = 0; i < tiles.size(); ++i)
    {
        const auto& tile = tiles[i];
        const bool hovered = (int) i == hoveredTile;
        const float alpha = tile.enabled ? 1.0f : 0.4f;
        auto area = tile.area.toFloat();

        g.setColour ((hovered ? Theme::raisedHover : Theme::raised).withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (area, Theme::radius);
        if (hovered)
        {
            g.setColour (Theme::accent);
            g.drawRoundedRectangle (area.reduced (0.75f), Theme::radius, 1.5f);
        }

        auto inner = area.reduced (12.0f, 10.0f);
        drawIcon (g, tile.kind, inner.removeFromTop (52.0f).withSizeKeepingCentre (44.0f, 44.0f),
                  (hovered ? Theme::accent.brighter (0.4f) : Theme::text).withMultipliedAlpha (alpha));
        inner.removeFromTop (6.0f);

        g.setColour (Theme::text.withMultipliedAlpha (alpha));
        g.setFont (juce::FontOptions (Theme::textControl, juce::Font::bold));
        g.drawText (tile.title, inner.removeFromTop (22.0f), juce::Justification::centred);
        g.setColour (Theme::textMuted.withMultipliedAlpha (alpha));
        g.setFont (juce::FontOptions (Theme::textSmall - 1.0f));
        g.drawFittedText (tile.enabled ? tile.description : juce::String ("No room for more of these tracks"),
                          inner.toNearestInt(), juce::Justification::centredTop, 3, 1.0f);
    }
}

void NewTrackChooser::drawIcon (juce::Graphics& g, Kind kind, juce::Rectangle<float> r, juce::Colour colour)
{
    g.setColour (colour);
    const float line = 2.5f;

    switch (kind)
    {
        case Kind::voiceOrGuitar:
        {
            // A microphone: a rounded capsule, a cradle and a stand.
            const auto capsule = juce::Rectangle<float> (r.getWidth() * 0.36f, r.getHeight() * 0.52f)
                                     .withCentre ({ r.getCentreX(), r.getY() + r.getHeight() * 0.3f });
            g.fillRoundedRectangle (capsule, capsule.getWidth() * 0.5f);
            juce::Path cradle;
            cradle.addCentredArc (r.getCentreX(), r.getY() + r.getHeight() * 0.42f, r.getWidth() * 0.3f, r.getHeight() * 0.28f,
                                  0.0f, juce::MathConstants<float>::halfPi, juce::MathConstants<float>::pi * 1.5f, true);
            g.strokePath (cradle, juce::PathStrokeType (line, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.drawLine (r.getCentreX(), r.getY() + r.getHeight() * 0.72f, r.getCentreX(), r.getBottom() - 2.0f, line);
            g.drawLine (r.getCentreX() - r.getWidth() * 0.2f, r.getBottom() - 2.0f, r.getCentreX() + r.getWidth() * 0.2f, r.getBottom() - 2.0f, line);
            break;
        }
        case Kind::keyboard:
        {
            // A keyboard: an outline with white keys and black keys.
            const auto body = r.withSizeKeepingCentre (r.getWidth(), r.getHeight() * 0.62f);
            g.drawRoundedRectangle (body, 3.0f, line);
            const float keyWidth = body.getWidth() / 7.0f;
            for (int k = 1; k < 7; ++k)
                g.fillRect (body.getX() + k * keyWidth - 0.6f, body.getY(), 1.2f, body.getHeight());
            for (int k : { 1, 2, 4, 5, 6 })
                g.fillRoundedRectangle (body.getX() + k * keyWidth - keyWidth * 0.3f, body.getY(), keyWidth * 0.6f, body.getHeight() * 0.58f, 1.0f);
            break;
        }
        case Kind::drums:
        {
            // A drum (seen from the side) and two sticks.
            const auto top = juce::Rectangle<float> (r.getWidth() * 0.82f, r.getHeight() * 0.26f)
                                 .withCentre ({ r.getCentreX(), r.getY() + r.getHeight() * 0.44f });
            const float bottomY = r.getBottom() - r.getHeight() * 0.08f;
            juce::Path shell;
            shell.startNewSubPath (top.getX(), top.getCentreY());
            shell.lineTo (top.getX(), bottomY - top.getHeight() * 0.5f);
            shell.addCentredArc (top.getCentreX(), bottomY - top.getHeight() * 0.5f, top.getWidth() * 0.5f, top.getHeight() * 0.5f,
                                 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi);
            shell.lineTo (top.getRight(), top.getCentreY());
            g.strokePath (shell, juce::PathStrokeType (line, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.drawEllipse (top, line);
            g.drawLine (r.getX() + r.getWidth() * 0.18f, r.getY() + 2.0f, r.getCentreX() - 2.0f, top.getCentreY() - 2.0f, line);
            g.drawLine (r.getRight() - r.getWidth() * 0.18f, r.getY() + 2.0f, r.getCentreX() + 2.0f, top.getCentreY() - 2.0f, line);
            break;
        }
    }
}

void NewTrackChooser::mouseMove (const juce::MouseEvent& e)
{
    const int tile = tileAt (e.getPosition());
    if (tile != hoveredTile)
    {
        hoveredTile = tile;
        repaint();
    }
}

void NewTrackChooser::mouseExit (const juce::MouseEvent&)
{
    hoveredTile = -1;
    repaint();
}

void NewTrackChooser::mouseUp (const juce::MouseEvent& e)
{
    const int tile = tileAt (e.getPosition());
    if (tile < 0 || ! e.mouseWasClicked())
        return;

    const auto kind = tiles[(size_t) tile].kind;
    const auto chosen = onChosen;

    // Close the pop-up first (it deletes this component), then add the track.
    if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
        box->dismiss();
    if (chosen)
        chosen (kind);
}
