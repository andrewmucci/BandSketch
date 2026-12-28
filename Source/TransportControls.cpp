#include "TransportControls.h"
#include "Theme.h"
#include "KeyFinder.h"

//==============================================================================
// IconButton

IconButton::IconButton (const juce::String& name, Icon iconToUse, const juce::String& text)
    : juce::Button (name), icon (iconToUse), label (text),
      onBackground (Theme::accent), iconOffColour (Theme::text), iconOnColour (juce::Colours::white)
{
    setWantsKeyboardFocus (false); // keep Space for play/stop
}

void IconButton::setColours (juce::Colour onBg, juce::Colour iconOff, juce::Colour iconOn)
{
    onBackground = onBg;
    iconOffColour = iconOff;
    iconOnColour = iconOn;
    repaint();
}

void IconButton::setPulse (float amount)
{
    if (std::abs (amount - pulse) > 0.01f)
    {
        pulse = amount;
        repaint();
    }
}

void IconButton::paintButton (juce::Graphics& g, bool isHighlighted, bool isDown)
{
    const bool on = getToggleState();
    auto background = on ? onBackground : Theme::raised;
    if (pulse >= 0.0f)
        background = Theme::raised.interpolatedWith (onBackground, 0.35f + 0.65f * pulse);

    getLookAndFeel().drawButtonBackground (g, *this, background, isHighlighted, isDown);

    auto area = getLocalBounds().toFloat();
    const auto colour = (on || pulse >= 0.0f) ? iconOnColour : iconOffColour;
    const float iconSize = juce::jmin (18.0f, area.getHeight() * 0.42f);

    if (label.isEmpty())
    {
        drawIcon (g, icon, area.withSizeKeepingCentre (iconSize, iconSize), colour);
        return;
    }

    // Icon then text, centred together.
    const juce::Font font { juce::FontOptions (Theme::textLabel) };
    const float textWidth = juce::GlyphArrangement::getStringWidth (font, label);
    const float total = iconSize + 8.0f + textWidth;
    auto content = area.withSizeKeepingCentre (total, area.getHeight());
    drawIcon (g, icon, content.removeFromLeft (iconSize).withSizeKeepingCentre (iconSize, iconSize), colour);
    content.removeFromLeft (8.0f);
    g.setColour (on ? iconOnColour : Theme::text);
    g.setFont (font);
    g.drawText (label, content, juce::Justification::centredLeft, false);
}

void IconButton::drawIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> r, juce::Colour colour)
{
    g.setColour (colour);
    const juce::PathStrokeType stroke (juce::jmax (1.6f, r.getWidth() * 0.11f),
                                       juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    switch (icon)
    {
        case Icon::play:
        {
            juce::Path p;
            const auto t = r.reduced (r.getWidth() * 0.06f).translated (r.getWidth() * 0.06f, 0.0f);
            p.addTriangle (t.getTopLeft(), t.getBottomLeft(), { t.getRight(), t.getCentreY() });
            g.fillPath (p.createPathWithRoundedCorners (2.0f));
            break;
        }
        case Icon::stop:
            g.fillRoundedRectangle (r.reduced (r.getWidth() * 0.12f), 2.5f);
            break;

        case Icon::record:
            g.fillEllipse (r.reduced (r.getWidth() * 0.08f));
            break;

        case Icon::toStart:
        {
            const auto t = r.reduced (r.getWidth() * 0.1f);
            const float barWidth = t.getWidth() * 0.18f;
            g.fillRoundedRectangle (t.withWidth (barWidth), 1.5f);
            juce::Path p;
            p.addTriangle ({ t.getX() + barWidth * 1.4f, t.getCentreY() }, t.getTopRight(), t.getBottomRight());
            g.fillPath (p.createPathWithRoundedCorners (2.0f));
            break;
        }
        case Icon::cycle:
        {
            // Two arrows chasing each other round a loop.
            const auto c = r.getCentre();
            const float radius = r.getWidth() * 0.4f;
            for (int half = 0; half < 2; ++half)
            {
                const float start = juce::MathConstants<float>::pi * (half == 0 ? 0.15f : 1.15f);
                const float end = start + juce::MathConstants<float>::pi * 0.72f;
                juce::Path arc;
                arc.addCentredArc (c.x, c.y, radius, radius, 0.0f, start, end, true);
                g.strokePath (arc, stroke);

                // Arrowhead at the end of the arc, pointing along it.
                const auto tip = c.getPointOnCircumference (radius, end);
                const float along = end + juce::MathConstants<float>::halfPi;
                const float size = r.getWidth() * 0.26f;
                juce::Path head;
                head.addTriangle (tip.getPointOnCircumference (size * 0.6f, along),
                                  tip.getPointOnCircumference (size * 0.55f, end),
                                  tip.getPointOnCircumference (size * 0.55f, end + juce::MathConstants<float>::pi));
                g.fillPath (head);
            }
            break;
        }
        case Icon::gear:
        {
            // A ring with eight teeth (hollow in the middle).
            const auto c = r.getCentre();
            const float outer = r.getWidth() * 0.5f, ring = r.getWidth() * 0.26f, ringThickness = r.getWidth() * 0.2f;
            juce::Path teeth;
            for (int i = 0; i < 8; ++i)
            {
                juce::Path tooth;
                tooth.addRoundedRectangle (-r.getWidth() * 0.085f, -outer, r.getWidth() * 0.17f, outer - ring, 1.0f);
                tooth.applyTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::twoPi * (float) i / 8.0f)
                                          .translated (c.x, c.y));
                teeth.addPath (tooth);
            }
            g.fillPath (teeth);
            g.drawEllipse (juce::Rectangle<float> (ring * 2.0f, ring * 2.0f).withCentre (c), ringThickness);
            break;
        }
        case Icon::automation:
        {
            // A little volume curve with points on it.
            const auto t = r.reduced (r.getWidth() * 0.04f, r.getHeight() * 0.16f);
            const juce::Point<float> points[] = { { t.getX(), t.getBottom() - t.getHeight() * 0.2f },
                                                  { t.getX() + t.getWidth() * 0.35f, t.getY() + t.getHeight() * 0.15f },
                                                  { t.getX() + t.getWidth() * 0.65f, t.getBottom() - t.getHeight() * 0.35f },
                                                  { t.getRight(), t.getY() + t.getHeight() * 0.3f } };
            juce::Path line;
            line.startNewSubPath (points[0]);
            for (int i = 1; i < 4; ++i)
                line.lineTo (points[i]);
            g.strokePath (line, juce::PathStrokeType (juce::jmax (1.4f, r.getWidth() * 0.08f)));
            const float dot = r.getWidth() * 0.24f;
            for (int i = 1; i < 3; ++i)
                g.fillEllipse (juce::Rectangle<float> (dot, dot).withCentre (points[i]));
            break;
        }
        case Icon::menu:
        {
            const auto t = r.reduced (r.getWidth() * 0.08f, r.getHeight() * 0.18f);
            for (int i = 0; i < 3; ++i)
            {
                const float y = t.getY() + t.getHeight() * (float) i * 0.5f;
                g.drawLine (t.getX(), y, t.getRight(), y, stroke.getStrokeThickness());
            }
            break;
        }
    }
}

//==============================================================================
// PositionDisplay

PositionDisplay::PositionDisplay (Transport& t) : transport (t)
{
    addChildComponent (tempoEditor);
    tempoEditor.setJustification (juce::Justification::centred);
    tempoEditor.setInputRestrictions (5, "0123456789.");
    tempoEditor.setFont (juce::FontOptions (Theme::textLarge, juce::Font::bold));
    tempoEditor.setColour (juce::TextEditor::backgroundColourId, Theme::raised);
    tempoEditor.onReturnKey = [this] { finishTypingTempo (true); };
    tempoEditor.onEscapeKey = [this] { finishTypingTempo (false); };
    tempoEditor.onFocusLost = [this] { finishTypingTempo (true); };
}

void PositionDisplay::resized()
{
    auto area = getLocalBounds();
    const float width = (float) area.getWidth();
    const bool small = width < 400.0f; // (a small window: see TopBarLayout.h)
    padding = small ? 8 : 12;
    positionArea = area.removeFromLeft (juce::roundToInt (width * (small ? 0.232f : 0.22f)));
    tempoArea = area.removeFromLeft (juce::roundToInt (width * 0.18f));
    timeSignatureArea = area.removeFromLeft (juce::roundToInt (width * (small ? 0.147f : 0.155f)));
    keyArea = area.removeFromLeft (juce::roundToInt (width * 0.17f));
    clickArea = area;
    tempoEditor.setBounds (tempoArea.reduced (6, 8));
}

PositionDisplay::Part PositionDisplay::partAt (juce::Point<int> p) const
{
    if (tempoArea.contains (p))          return Part::tempo;
    if (timeSignatureArea.contains (p))  return Part::timeSignature;
    if (keyArea.contains (p))            return Part::key;
    if (clickArea.contains (p))          return Part::click;
    if (positionArea.contains (p))       return Part::position;
    return Part::none;
}

void PositionDisplay::refresh()
{
    // Everything that's drawn, as one string: repaint only when it changes.
    const double position = transport.currentPosition.load();
    const int click = (int) std::floor (position / transport.getQuarterNotesPerClick());
    juce::String key;
    key << click << '|' << (int) transport.isPlaying.load() << (int) transport.isRecording.load()
        << '|' << transport.bpm.load() << '|' << transport.timeSigNumerator.load() << '/' << transport.timeSigDenominator.load()
        << '|' << (int) (position < transport.recordStartPosition.load()) << (int) transport.clickEnabled.load()
        << '|' << transport.songKey.load();
    if (key != shownKey)
    {
        shownKey = key;
        repaint();
    }
}

void PositionDisplay::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour (Theme::well);
    g.fillRoundedRectangle (bounds, Theme::radius);

    const bool playing = transport.isPlaying;
    const double position = transport.currentPosition.load();
    const int clicksPerBar = transport.timeSigNumerator;
    const double perClick = transport.getQuarterNotesPerClick();
    const int click = (int) std::floor (position / perClick);
    const int clickInBar = ((click % clicksPerBar) + clicksPerBar) % clicksPerBar;
    const bool countingIn = playing && transport.isRecording && position < transport.recordStartPosition;

    const juce::Font captionFont { juce::FontOptions (Theme::textCaption, juce::Font::bold) };
    const juce::Font valueFont { juce::FontOptions (Theme::textLarge, juce::Font::bold) };

    const auto drawSection = [&] (juce::Rectangle<int> area, const juce::String& caption, const juce::String& value,
                                  juce::Colour valueColour, bool highlight)
    {
        if (highlight)
        {
            g.setColour (Theme::raised.withAlpha (0.6f));
            g.fillRoundedRectangle (area.toFloat().reduced (3.0f), Theme::radiusSmall);
        }
        auto inner = area.reduced (padding, 5);
        g.setFont (captionFont);
        g.setColour (valueColour == Theme::text ? Theme::textFaint : valueColour.withAlpha (0.8f));
        g.drawText (caption, inner.removeFromTop (13), juce::Justification::centredLeft, false);
        g.setFont (valueFont);
        g.setColour (valueColour);
        g.drawText (value, inner, juce::Justification::centredLeft, false);
    };

    // Position: bar.beat (or the clicks left in the count-in).
    if (countingIn)
    {
        const int clicksLeft = juce::jmax (1, (int) std::ceil ((transport.recordStartPosition - position) / perClick - 1.0e-6));
        drawSection (positionArea, "COUNT-IN", juce::String (clicksLeft), Theme::warning, false);
    }
    else
    {
        const int bar = (int) std::floor (position / transport.getQuarterNotesPerBar()) + 1;
        drawSection (positionArea, "BAR  BEAT", juce::String (juce::jmax (1, bar)) + "." + juce::String (clickInBar + 1),
                     Theme::text, false);
    }


    drawSection (tempoArea, "TEMPO", juce::String (juce::roundToInt (transport.bpm.load())), Theme::text,
                 hovered == Part::tempo || draggingTempo);
    drawSection (timeSignatureArea, "TIME",
                 juce::String (transport.timeSigNumerator.load()) + "/" + juce::String (transport.timeSigDenominator.load()),
                 Theme::text, hovered == Part::timeSignature);
    {
        const int key = transport.songKey.load();
        drawSection (keyArea, "KEY", SongKey::isSet (key) ? SongKey::shortName (key) : juce::String ("-"),
                     SongKey::isSet (key) ? Theme::text : Theme::textFaint, hovered == Part::key);
    }

    // The click: its on/off switch and the beat lights in one place. Blue while it's on;
    // the lights pulse with the beat either way (the first beat of each bar is orange).
    {
        const bool clickOn = transport.clickEnabled;
        const auto section = clickArea.toFloat().reduced (4.0f);
        g.setColour (clickOn ? Theme::accent.withAlpha (hovered == Part::click ? 0.32f : 0.22f)
                             : Theme::raised.withAlpha (hovered == Part::click ? 0.8f : 0.0f));
        g.fillRoundedRectangle (section, Theme::radiusSmall);

        auto inner = clickArea.reduced (padding, 5);
        g.setFont (captionFont);
        g.setColour (clickOn ? Theme::accent.brighter (0.5f) : Theme::textFaint);
        g.drawText (clickOn ? "CLICK" : "CLICK OFF", inner.removeFromTop (13), juce::Justification::centredLeft, false);

        const float dot = clicksPerBar > 5 ? 7.0f : 9.0f, gap = clicksPerBar > 5 ? 4.0f : 6.0f;
        float x = (float) inner.getX();
        const float y = (float) inner.getCentreY() - dot * 0.5f;
        for (int i = 0; i < clicksPerBar; ++i, x += dot + gap)
        {
            const bool lit = playing && i == clickInBar;
            auto colour = lit ? (i == 0 ? Theme::warning : Theme::play) : Theme::raisedDown;
            if (! clickOn && lit)
                colour = colour.withMultipliedSaturation (0.3f).withMultipliedAlpha (0.6f);
            g.setColour (colour);
            g.fillEllipse (x, y, dot, dot);
        }
    }

    // Hairlines between the sections.
    g.setColour (Theme::border);
    for (auto x : { tempoArea.getX(), timeSignatureArea.getX(), keyArea.getX(), clickArea.getX() })
        g.fillRect ((float) x, bounds.getY() + 10.0f, 1.0f, bounds.getHeight() - 20.0f);
}

void PositionDisplay::mouseMove (const juce::MouseEvent& e)
{
    const auto part = partAt (e.getPosition());
    if (part == hovered)
        return;

    hovered = part;
    setMouseCursor (part == Part::tempo ? juce::MouseCursor::UpDownResizeCursor
                    : part == Part::timeSignature || part == Part::key || part == Part::click ? juce::MouseCursor::PointingHandCursor
                                                  : juce::MouseCursor::NormalCursor);
    setTooltip (part == Part::tempo ? (tempoLocked() ? "Tempo: locked, because this song has recordings. Click to change it anyway"
                                                     : "Tempo: drag up or down, or double-click to type it")
                : part == Part::timeSignature ? "Time signature: click to change it"
                : part == Part::key ? (SongKey::isSet (transport.songKey.load())
                                           ? "Song key: " + SongKey::name (transport.songKey.load()) + ". Pitch Correction keeps sung notes in this key. Click to change it"
                                           : juce::String ("Song key: not set. Click to pick it, or let BandSketch suggest one from your recordings"))
                : part == Part::click ? "The metronome click: click to turn it on or off. Right-click for the big beat numbers"
                                              : "Where the playhead is: bar and beat");
    repaint();
}

void PositionDisplay::mouseExit (const juce::MouseEvent&)
{
    hovered = Part::none;
    repaint();
}

void PositionDisplay::mouseDown (const juce::MouseEvent& e)
{
    const auto part = partAt (e.getPosition());
    if (part == Part::tempo)
    {
        if (tempoLocked())
        {
            if (e.getNumberOfClicks() == 1)
                askToChangeLockedTempo();
            return;
        }
        draggingTempo = true;
        dragStartTempo = transport.bpm.load();
    }
    else if (part == Part::timeSignature)
    {
        showTimeSignatureMenu();
    }
    else if (part == Part::key)
    {
        showKeyMenu();
    }
    else if (part == Part::click && e.mods.isPopupMenu())
    {
        showBeatNumbersMenu();
    }
    else if (part == Part::click)
    {
        transport.clickEnabled = ! transport.clickEnabled;
        repaint();
        if (onClickToggled)
            onClickToggled();
    }
}

void PositionDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (! draggingTempo)
        return;

    // 4 pixels per BPM (hold Shift to go slower).
    const double pixelsPerBpm = e.mods.isShiftDown() ? 16.0 : 4.0;
    setTempo (std::round (dragStartTempo - e.getDistanceFromDragStartY() / pixelsPerBpm));
}

void PositionDisplay::mouseUp (const juce::MouseEvent&)
{
    if (draggingTempo)
    {
        draggingTempo = false;
        repaint();
    }
}

void PositionDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (partAt (e.getPosition()) == Part::tempo && ! tempoLocked())
        startTypingTempo();
}

void PositionDisplay::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (partAt (e.getPosition()) == Part::tempo && wheel.deltaY != 0.0f && ! tempoLocked())
        setTempo (std::round (transport.bpm.load()) + (wheel.deltaY > 0.0f ? 1.0 : -1.0));
}

void PositionDisplay::setTempo (double bpm)
{
    bpm = juce::jlimit (40.0, 240.0, bpm);
    if (std::abs (bpm - transport.bpm.load()) < 1.0e-9)
        return;

    transport.bpm = bpm;
    repaint();
    if (onTempoChanged)
        onTempoChanged (bpm);
}

void PositionDisplay::askToChangeLockedTempo()
{
    if (askingAboutTempo)
        return;
    askingAboutTempo = true;

    const auto bpm = juce::String (juce::roundToInt (transport.bpm.load()));
    auto options = juce::MessageBoxOptions()
        .withIconType (juce::MessageBoxIconType::QuestionIcon)
        .withTitle ("Change the tempo?")
        .withMessage (
        "This song has recordings, made at " + bpm + " BPM.\n\n"
        "BandSketch can't speed recordings up or slow them down, so with a new tempo "
        "they'd stop lining up with the beat and the drums.\n\n"
        "(If you change it, setting it back to " + bpm + " puts everything back in line.)")
        .withButton ("Change Tempo", 1)
        .withButton ("Keep " + bpm + " BPM", 0)
        .withAssociatedComponent (getTopLevelComponent());

    juce::AlertWindow::showAsync (options, [safeThis = juce::Component::SafePointer<PositionDisplay> (this)] (int button)
    {
        if (safeThis == nullptr)
            return;
        safeThis->askingAboutTempo = false;
        if (button == 1)
            safeThis->startTypingTempo();
    });
}

void PositionDisplay::startTypingTempo()
{
    tempoEditor.setText (juce::String (juce::roundToInt (transport.bpm.load())), false);
    tempoEditor.setVisible (true);
    tempoEditor.grabKeyboardFocus();
    tempoEditor.selectAll();
}

void PositionDisplay::finishTypingTempo (bool keep)
{
    if (! tempoEditor.isVisible())
        return;

    tempoEditor.setVisible (false);
    if (keep && tempoEditor.getText().getDoubleValue() > 0.0)
        setTempo (std::round (tempoEditor.getText().getDoubleValue()));
    if (onEditingFinished)
        onEditingFinished();
}

void PositionDisplay::showBeatNumbersMenu()
{
    const int current = getBeatNumbersMode ? getBeatNumbersMode() : 0;

    juce::PopupMenu menu;
    menu.addSectionHeader ("Big beat numbers");
    const char* names[] = { "Automatic: when you record with the computer's own mic and speakers",
                            "Always: whenever you play or record",
                            "Off" };
    for (int mode = 0; mode < 3; ++mode)
        menu.addItem (names[mode], true, mode == current, [this, mode]
        {
            if (onBeatNumbersModeChosen)
                onBeatNumbersModeChosen (mode);
        });

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (clickArea)));
}

void PositionDisplay::showTimeSignatureMenu()
{
    const std::pair<int, int> timeSignatures[] = { { 2, 4 }, { 3, 4 }, { 4, 4 }, { 5, 4 }, { 6, 8 }, { 7, 8 } };
    juce::PopupMenu menu;
    for (auto [top, bottom] : timeSignatures)
    {
        const bool current = transport.timeSigNumerator == top && transport.timeSigDenominator == bottom;
        menu.addItem (juce::String (top) + "/" + juce::String (bottom), true, current, [this, top, bottom]
        {
            transport.timeSigNumerator = top;
            transport.timeSigDenominator = bottom;
            repaint();
            if (onTimeSignatureChanged)
                onTimeSignatureChanged (top, bottom);
        });
    }
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (timeSignatureArea))
                                                  .withMinimumWidth (timeSignatureArea.getWidth()));
}

void PositionDisplay::showKeyMenu()
{
    // Suggest first; then every key in two columns, major and minor.
    const int current = transport.songKey.load();
    juce::PopupMenu menu;
    menu.addItem ("Suggest a key from my song...", [this] { if (onSuggestKey) onSuggestKey(); });
    menu.addItem ("Not set", true, ! SongKey::isSet (current), [this] { setKey (SongKey::notSet); });

    menu.addColumnBreak();
    menu.addSectionHeader ("Major");
    for (int key = 0; key < 12; ++key)
        menu.addItem (SongKey::name (key), true, key == current, [this, key] { setKey (key); });

    menu.addColumnBreak();
    menu.addSectionHeader ("Minor");
    for (int key = 12; key < 24; ++key)
        menu.addItem (SongKey::name (key), true, key == current, [this, key] { setKey (key); });

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (keyArea)));
}

void PositionDisplay::setKey (int key)
{
    if (transport.songKey.exchange (key) == key)
        return;
    repaint();
    if (onKeyChanged)
        onKeyChanged();
}

//==============================================================================
// DeviceStatus

void DeviceStatus::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    const juce::Font font { juce::FontOptions (Theme::textBody) };
    g.setFont (font);

    const auto item = [&] (bool ok, const juce::String& text, juce::Colour offColour)
    {
        const float dot = 8.0f;
        g.setColour (ok ? Theme::play : offColour);
        g.fillEllipse ((float) area.getX(), (float) area.getCentreY() - dot * 0.5f, dot, dot);
        area.removeFromLeft (16);
        const int width = juce::roundToInt (juce::GlyphArrangement::getStringWidth (font, text)) + 4;
        g.setColour (isMouseOver() ? Theme::text : Theme::textMuted);
        g.drawText (text, area.removeFromLeft (width), juce::Justification::centredLeft, true);
        area.removeFromLeft (22);
    };

    item (audioOk, audioText, Theme::record);   // no audio device: red (nothing will work)
    midiX = area.getX();
    item (midiOk, midiText, Theme::textFaint);  // no keyboard: just grey (that's fine)
}

//==============================================================================
// ShortcutOverlay

void ShortcutOverlay::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.6f));

    struct Group { const char* title; std::vector<std::pair<const char*, const char*>> keys; };
    const Group groups[] = {
        { "Playing",  { { "Space", "Play / Stop" }, { "R", "Record" }, { "Enter", "Go to the start" }, { "Left / Right", "Move a bar" },
                        { "C", "Cycle on / off" }, { "K", "Play with these keys" } } },
        { "View",     { { "Z", "Zoom to fit the song" }, { "+  /  -", "Zoom in / out" }, { "X", "Mixer" },
                        { "B", "Smart Controls" }, { "T", "Tuner" }, { "Ctrl+  /  Ctrl-", "Interface size" }, { "?", "This list" } } },
        { "Editing",  { { "S  or  Ctrl+T", "Split at the playhead" }, { "Delete", "Delete the region" },
                        { "Ctrl+A", "Select everything" }, { "Shift+click", "Select several" },
                        { "Ctrl+C  /  Ctrl+V", "Copy / Paste" }, { "Ctrl+D", "Duplicate" },
                        { "Q", "Quantize on / off" }, { "Ctrl+Z  /  Ctrl+Y", "Undo / Redo" } } },
        { "Song",     { { "Ctrl+N", "New song" }, { "Ctrl+O", "Open" }, { "Ctrl+S", "Save" },
                        { "Ctrl+Shift+S", "Save As" }, { "Ctrl+E", "Export as audio" }, { "Ctrl+M", "Check my mix" } } },
    };

    // The card: two columns of two groups.
    const int rowHeight = 24, titleHeight = 34, columnWidth = 330;
    const auto columnHeight = [&] (int first)
    {
        int h = 0;
        for (int i = first; i < first + 2; ++i)
            h += titleHeight + (int) groups[i].keys.size() * rowHeight + 14;
        return h;
    };
    const int contentHeight = juce::jmax (columnHeight (0), columnHeight (2));
    auto card = getLocalBounds().withSizeKeepingCentre (2 * columnWidth + 3 * 28, contentHeight + 100);
    g.setColour (Theme::surface);
    g.fillRoundedRectangle (card.toFloat(), Theme::radiusLarge);
    g.setColour (Theme::border);
    g.drawRoundedRectangle (card.toFloat().reduced (0.5f), Theme::radiusLarge, 1.0f);

    auto inner = card.reduced (28, 22);
    g.setColour (Theme::text);
    g.setFont (juce::FontOptions (Theme::textLarge, juce::Font::bold));
    g.drawText ("Keyboard shortcuts", inner.removeFromTop (30), juce::Justification::centredLeft);
    g.setColour (Theme::textFaint);
    g.setFont (juce::FontOptions (Theme::textBody));
    g.drawText ("Click anywhere or press any key to close", inner.removeFromBottom (20), juce::Justification::centredLeft);
    inner.removeFromTop (8);

    for (int column = 0; column < 2; ++column)
    {
        auto col = inner.removeFromLeft (columnWidth);
        inner.removeFromLeft (28);
        for (int i = column * 2; i < column * 2 + 2; ++i)
        {
            g.setColour (Theme::accent.brighter (0.4f));
            g.setFont (juce::FontOptions (Theme::textSmall, juce::Font::bold));
            g.drawText (juce::String (groups[i].title).toUpperCase(), col.removeFromTop (titleHeight).withTrimmedTop (10),
                        juce::Justification::centredLeft);
            for (auto [keys, action] : groups[i].keys)
            {
                auto row = col.removeFromTop (rowHeight);
                g.setColour (Theme::text);
                g.setFont (juce::FontOptions (Theme::textLabel));
                g.drawText (action, row.removeFromLeft (180), juce::Justification::centredLeft);

                // The key(s) in a little keycap.
                const juce::Font keyFont { juce::FontOptions (Theme::textSmall, juce::Font::bold) };
                const float keyWidth = juce::GlyphArrangement::getStringWidth (keyFont, keys) + 14.0f;
                const auto cap = row.toFloat().removeFromLeft (keyWidth).reduced (0.0f, 2.0f);
                g.setColour (Theme::raised);
                g.fillRoundedRectangle (cap, Theme::radiusSmall);
                g.setColour (Theme::textMuted);
                g.setFont (keyFont);
                g.drawText (keys, cap, juce::Justification::centred);
            }
            col.removeFromTop (14);
        }
    }
}
