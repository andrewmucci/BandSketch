#include "SectionStrip.h"
#include "Theme.h"

SectionStrip::SectionStrip (Transport& transportToUse, const TimelineView& viewToUse, TracksComponent& tracksToUse)
    : transport (transportToUse), view (viewToUse), tracks (tracksToUse)
{
    addChildComponent (nameEditor);
    nameEditor.setFont (juce::FontOptions (Theme::textBody));
    nameEditor.setInputRestrictions (40);
    nameEditor.onReturnKey = [this] { finishRenaming (true); };
    nameEditor.onEscapeKey = [this] { finishRenaming (false); };
    nameEditor.onFocusLost = [this] { finishRenaming (true); };
}

juce::Colour SectionStrip::getColour (const juce::String& name)
{
    const auto kind = SongSections::splitName (name).first.toLowerCase();
    if (kind.contains ("pre"))                                                return juce::Colour (0xff2f8a7d);
    if (kind.contains ("verse"))                                              return juce::Colour (0xff3f63b8);
    if (kind.contains ("chorus") || kind.contains ("hook"))                   return juce::Colour (0xffa87420);
    if (kind.contains ("bridge"))                                             return juce::Colour (0xff8351b0);
    if (kind == "intro" || kind == "outro" || kind == "end" || kind == "ending") return juce::Colour (0xff515662);
    return juce::Colour (0xff2f8a7d); // anything else you name yourself
}

juce::Rectangle<float> SectionStrip::getBox (const SongSection& section) const
{
    const float left = beatToX (section.start), right = beatToX (section.getEnd());
    return { left, 0.0f, juce::jmax (4.0f, right - left - 2.0f), (float) getHeight() };
}

juce::Rectangle<int> SectionStrip::getAddButton() const
{
    // Right after the last section (or at the edge, if that's out of sight).
    const int x = (int) beatToX (SongSections::getEnd (tracks.getSections())) + 4;
    return { juce::jlimit (TrackLayout::laneLeft, juce::jmax (TrackLayout::laneLeft, getWidth() - 36), x), 0, 36, getHeight() };
}

SectionStrip::Hit SectionStrip::getHitAt (juce::Point<int> position) const
{
    if (position.x < TrackLayout::laneLeft)
        return {};

    // The edges first. A narrow box keeps its middle free, so you can still move it.
    const auto& sections = tracks.getSections();
    for (const bool rightEdge : { true, false })
        for (const auto& s : sections)
        {
            const auto box = getBox (s);
            const float reach = juce::jmin (6.0f, box.getWidth() / 4.0f);
            const float edge = rightEdge ? beatToX (s.getEnd()) - 1.0f : box.getX();
            if (std::abs ((float) position.x - edge) <= reach)
                return { rightEdge ? Drag::end : Drag::start, s.id };
        }

    if (const auto* s = SongSections::findAt (sections, xToBeat ((float) position.x)))
        return { Drag::press, s->id };
    return { Drag::empty, 0 };
}

void SectionStrip::paint (juce::Graphics& g)
{
    g.setColour (Theme::textMuted);
    g.setFont (juce::FontOptions (Theme::textSmall));
    g.drawText ("Song sections", juce::Rectangle<int> (46, 0, TrackLayout::laneLeft - 60, getHeight()), juce::Justification::centredLeft);

    g.reduceClipRegion (getLocalBounds().withTrimmedLeft (TrackLayout::laneLeft));

    const int moving = pressed.drag == Drag::move ? pressed.id : 0;
    const auto drawBox = [&] (const SongSection& s, juce::Rectangle<float> box, float alpha)
    {
        auto colour = getColour (s.name);
        if (s.id == hoverId && pressed.drag == Drag::none)
            colour = colour.brighter (0.12f);
        g.setColour (colour.withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (box, Theme::radiusSmall);
        if (s.id == tracks.getSelectedSection())
        {
            g.setColour (juce::Colours::white.withAlpha (alpha));
            g.drawRoundedRectangle (box.reduced (1.0f), Theme::radiusSmall, 2.0f);
        }

        // The name stays in sight when you're zoomed in and the box starts off the left edge.
        auto text = box.getIntersection (getLocalBounds().withTrimmedLeft (TrackLayout::laneLeft).toFloat()).reduced (3.0f, 0.0f);
        g.setColour (juce::Colours::white.withAlpha (alpha));
        g.setFont (juce::FontOptions (Theme::textSmall, juce::Font::bold));
        g.drawFittedText (s.name, text.toNearestInt(), juce::Justification::centred, 1, 0.8f);
    };

    for (const auto& s : tracks.getSections())
        drawBox (s, getBox (s), s.id == moving ? 0.35f : 1.0f);

    if (const auto* s = SongSections::find (tracks.getSections(), moving))
    {
        if (dropTarget.has_value())
        {
            g.setColour (Theme::accent);
            g.fillRect (beatToX (*dropTarget) - 1.5f, 0.0f, 3.0f, (float) getHeight());
        }
        drawBox (*s, getBox (*s).translated (dragX - beatToX (pressedBeat), 0.0f), 0.85f);
        return;
    }

    // The + button.
    const auto button = getAddButton().toFloat();
    g.setColour (hoverOnAdd ? Theme::raisedHover : Theme::raised);
    g.fillRoundedRectangle (button, Theme::radiusSmall);
    g.setColour (Theme::text);
    g.setFont (juce::FontOptions (Theme::textTitle, juce::Font::bold));
    g.drawText ("+", button, juce::Justification::centred);
}

void SectionStrip::refresh()
{
    // Anything that changes what's drawn: the sections, the zoom, the selection.
    size_t state = std::hash<double>() (view.pixelsPerBeat) * 31 + std::hash<double>() (view.scrollBeat);
    const auto mix = [&state] (size_t value) { state = state * 1000003u + value; };
    for (const auto& s : tracks.getSections())
    {
        mix (std::hash<double>() (s.start));
        mix (std::hash<double>() (s.length));
        mix ((size_t) s.name.hashCode64());
    }
    mix ((size_t) tracks.getSelectedSection());
    if (state != drawnState)
    {
        drawnState = state;
        repaint();
    }
}

void SectionStrip::changed()
{
    if (onSectionsChanged)
        onSectionsChanged();
    refresh();
}

//==============================================================================
// Adding

void SectionStrip::showAddMenu (juce::Rectangle<int> screenArea, std::optional<double> start)
{
    if (transport.isRecording)
        return;

    const double where = start.value_or (SongSections::getEnd (tracks.getSections()));
    juce::PopupMenu menu;
    menu.addSectionHeader ("What's this part?");
    const juce::StringArray names { "Intro", "Verse", "Chorus", "Bridge", "End" };
    for (int i = 0; i < names.size(); ++i)
        menu.addItem (i + 1, SongSections::makeName (names[i], tracks.getSections()));
    menu.addSeparator();
    menu.addItem (100, "Something Else...");

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (screenArea),
                        [safeThis = juce::Component::SafePointer<SectionStrip> (this), names, where] (int choice)
    {
        if (safeThis != nullptr && choice > 0)
            safeThis->add (choice == 100 ? juce::String ("New part") : names[choice - 1], where);
    });
}

void SectionStrip::add (const juce::String& name, double start)
{
    const double bar = transport.getQuarterNotesPerBar();
    const int bars = name == "Intro" || name == "End" ? 4 : 8; // the usual lengths; drag an edge to change it
    const double length = SongSections::getRoomFrom (tracks.getSections(), start, bars * bar);
    if (length <= 0.0)
        return;

    tracks.addSection (name, start, length);
    changed();
    if (name == "New part")
        startRenaming (tracks.getSelectedSection());
}

//==============================================================================
// The right-click menu

void SectionStrip::showSectionMenu (int id, juce::Point<int> position)
{
    const auto run = [safeThis = juce::Component::SafePointer<SectionStrip> (this), id] (std::function<void (SectionStrip&, const SongSection&)> action)
    {
        return [safeThis, id, action]
        {
            if (safeThis == nullptr || safeThis->transport.isRecording)
                return;
            if (const auto* found = SongSections::find (safeThis->tracks.getSections(), id))
            {
                const auto section = *found; // (a copy: the action may change the list)
                action (*safeThis, section);
                safeThis->changed();
            }
        };
    };

    juce::PopupMenu menu;
    menu.addItem ("Copy to End of Song", run ([] (SectionStrip& strip, const SongSection& s) { strip.tracks.copySection (s.id, true); }));
    menu.addItem ("Copy Right After This", run ([] (SectionStrip& strip, const SongSection& s) { strip.tracks.copySection (s.id, false); }));
    menu.addItem ("Loop This Part", run ([] (SectionStrip& strip, const SongSection& s)
    {
        strip.transport.cycleStart = s.start;
        strip.transport.cycleEnd = s.getEnd();
        strip.transport.cycleEnabled = true;
        if (strip.onCycleChanged) strip.onCycleChanged();
        if (strip.onMovePlayhead) strip.onMovePlayhead (s.start);
    }));
    menu.addItem ("Rename...", run ([] (SectionStrip& strip, const SongSection& s) { strip.startRenaming (s.id); }));
    menu.addSeparator();
    menu.addItem ("Remove the Label (keeps the music)", run ([] (SectionStrip& strip, const SongSection& s) { strip.tracks.removeSectionLabel (s.id); }));
    menu.addItem ("Delete This Part on Every Track", run ([] (SectionStrip& strip, const SongSection& s) { strip.tracks.deleteSection (s.id); }));
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (juce::Rectangle<int> (1, 1).withPosition (localPointToGlobal (position))));
}

//==============================================================================
// Renaming, right on the box

void SectionStrip::startRenaming (int id)
{
    const auto* section = SongSections::find (tracks.getSections(), id);
    if (section == nullptr)
        return;

    renamingId = id;
    auto box = getBox (*section).toNearestInt();
    box.setWidth (juce::jmax (110, box.getWidth()));
    nameEditor.setBounds (box.withX (juce::jlimit (TrackLayout::laneLeft, juce::jmax (TrackLayout::laneLeft, getWidth() - box.getWidth()), box.getX())));
    nameEditor.setText (section->name, false);
    nameEditor.setVisible (true);
    nameEditor.grabKeyboardFocus();
    nameEditor.selectAll();
}

void SectionStrip::finishRenaming (bool keepNewName)
{
    if (! nameEditor.isVisible())
        return; // (already finished: Enter, then losing focus, would otherwise do it twice)
    nameEditor.setVisible (false);

    // Hand the keyboard back to the main window, so Space, Ctrl+Z, etc. work again.
    for (auto* parent = getParentComponent(); parent != nullptr; parent = parent->getParentComponent())
        if (parent->getWantsKeyboardFocus())
        {
            parent->grabKeyboardFocus();
            break;
        }

    if (keepNewName)
        tracks.renameSection (renamingId, nameEditor.getText().trim());
    changed();
}

//==============================================================================
// The mouse

double SectionStrip::snap (const juce::MouseEvent& event) const
{
    const double beat = juce::jmax (0.0, xToBeat ((float) event.x));
    if (event.mods.isAltDown())
        return beat;
    return SongSections::snapToGrid (beat, view.snap (beat, transport.getQuarterNotesPerClick()),
                                     transport.getQuarterNotesPerBar(), 4.5 / view.pixelsPerBeat);
}

void SectionStrip::mouseDown (const juce::MouseEvent& event)
{
    pressed = {};
    setTooltip ({}); // (it would cover the strip while you drag, or the menu)
    if (transport.isRecording || event.x < TrackLayout::laneLeft)
        return;

    if (getAddButton().contains (event.getPosition()))
    {
        showAddMenu (localAreaToGlobal (getAddButton()));
        return;
    }

    const auto hit = getHitAt (event.getPosition());
    if (hit.id != 0)
        tracks.selectSection (hit.id);

    if (event.mods.isPopupMenu())
    {
        if (hit.id != 0)
            showSectionMenu (hit.id, event.getPosition());
        refresh();
        return;
    }

    pressed = hit;
    pressedBeat = xToBeat ((float) event.x);
    listBeforeDrag = tracks.getSections();
    dragSavedUndo = false;
    refresh();
}

void SectionStrip::mouseDrag (const juce::MouseEvent& event)
{
    if (pressed.id == 0 || transport.isRecording || ! event.mouseWasDraggedSinceMouseDown())
        return;

    const double bar = transport.getQuarterNotesPerBar();
    const double beat = xToBeat ((float) event.x);

    if (pressed.drag == Drag::start || pressed.drag == Drag::end)
    {
        // Always from how it was, so dragging back undoes it exactly.
        auto list = listBeforeDrag;
        const double snapped = snap (event), shortest = transport.getQuarterNotesPerClick(); // (a beat, at least)
        for (size_t i = 0; i < list.size(); ++i)
            if (list[i].id == pressed.id)
            {
                if (pressed.drag == Drag::end) SongSections::setEnd (list, i, snapped, shortest);
                else                           SongSections::setStart (list, i, snapped, shortest);
                break;
            }

        const auto& now = tracks.getSections();
        const bool same = std::equal (list.begin(), list.end(), now.begin(), now.end(),
                                      [] (const SongSection& a, const SongSection& b) { return a.start == b.start && a.length == b.length; });
        tracks.setSectionDrag (true); // (the zoom holds still)
        if (! same)
        {
            tracks.setSections (std::move (list), ! dragSavedUndo); // one undo step for the whole drag
            dragSavedUndo = true;
            refresh();
        }
        return;
    }

    if (pressed.drag == Drag::press)
        pressed.drag = Drag::move;
    if (pressed.drag != Drag::move)
        return;

    dragX = (float) event.x;
    if (const auto* section = SongSections::find (tracks.getSections(), pressed.id))
        dropTarget = SongSections::getDropTarget (tracks.getSections(), *section, beat, snap (event),
                                                  SongSections::getSongEnd (tracks.getSections(), tracks.getMusicEnd(), bar));
    tracks.setSectionDrag (true, dropTarget);
    repaint();
}

void SectionStrip::mouseUp (const juce::MouseEvent& event)
{
    const auto was = std::exchange (pressed, {});
    const auto target = std::exchange (dropTarget, std::nullopt);
    tracks.setSectionDrag (false);

    if (was.drag == Drag::move && target.has_value())
        tracks.moveSection (was.id, *target);
    else if (was.drag == Drag::empty && ! event.mouseWasDraggedSinceMouseDown())
    {
        const double start = SongSections::getStartForClick (tracks.getSections(), pressedBeat, transport.getQuarterNotesPerBar());
        showAddMenu (localAreaToGlobal (juce::Rectangle<int> ((int) beatToX (start), 0, 1, getHeight())), start);
    }
    else if (was.id != 0 && was.drag != Drag::move && ! event.mouseWasDraggedSinceMouseDown())
    {
        if (const auto* section = SongSections::find (tracks.getSections(), was.id); section != nullptr && onMovePlayhead)
            onMovePlayhead (section->start); // so Space plays this part
    }

    if (was.drag != Drag::none)
        changed();
    repaint();
}

void SectionStrip::mouseDoubleClick (const juce::MouseEvent& event)
{
    if (const auto hit = getHitAt (event.getPosition()); hit.id != 0 && ! getAddButton().contains (event.getPosition()))
        if (! transport.isRecording && ! event.mods.isPopupMenu())
            startRenaming (hit.id);
}

void SectionStrip::mouseMove (const juce::MouseEvent& event)
{
    hoverOnAdd = event.x >= TrackLayout::laneLeft && getAddButton().contains (event.getPosition());
    const auto hit = hoverOnAdd ? Hit() : getHitAt (event.getPosition());
    hoverId = hit.id;

    const bool onEdge = hit.drag == Drag::start || hit.drag == Drag::end;
    setMouseCursor (onEdge ? juce::MouseCursor::LeftRightResizeCursor
                    : hit.drag != Drag::none || hoverOnAdd ? juce::MouseCursor::PointingHandCursor
                                                           : juce::MouseCursor::NormalCursor);
    setTooltip (onEdge ? "Drag to change how long this part is (the music stays put). Zoom in for smaller steps"
                : hit.drag == Drag::press && hit.id != tracks.getSelectedSection() ? "Drag to move this part on every track. Right-click to copy, loop or delete it"
                : hit.drag == Drag::empty ? "Click to add a part here"
                : hoverOnAdd ? "Add a part" : "");
    repaint();
}

void SectionStrip::mouseExit (const juce::MouseEvent&)
{
    hoverId = 0;
    hoverOnAdd = false;
    repaint();
}
