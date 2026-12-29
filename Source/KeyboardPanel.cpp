#include "KeyboardPanel.h"
#include "Theme.h"

namespace { constexpr int titleWidth = 230, buttonWidth = 120; }

// Left to right. (The drum notes are the ones the Step Sequencer uses.)
const std::array<KeyboardPanel::Key, 17> KeyboardPanel::keys {{
    { 'a', 0,  false, 36, "Kick", DrumPicture::kick },       { 'w', 1,  true, 37, "Rim Shot", DrumPicture::rimShot },
    { 's', 2,  false, 38, "Snare", DrumPicture::snare },      { 'e', 3,  true, 56, "Cowbell", DrumPicture::cowbell },
    { 'd', 4,  false, 39, "Clap", DrumPicture::clap },
    { 'f', 5,  false, 42, "Closed Hat", DrumPicture::closedHat }, { 't', 6,  true, -1, "", DrumPicture::none },
    { 'g', 7,  false, 46, "Open Hat", DrumPicture::openHat },   { 'y', 8,  true, -1, "", DrumPicture::none },
    { 'h', 9,  false, 43, "Low Tom", DrumPicture::lowTom },    { 'u', 10, true, -1, "", DrumPicture::none },
    { 'j', 11, false, 47, "Mid Tom", DrumPicture::midTom },
    { 'k', 12, false, 50, "High Tom", DrumPicture::highTom },   { 'o', 13, true, -1, "", DrumPicture::none },
    { 'l', 14, false, 49, "Cymbal", DrumPicture::crash },     { 'p', 15, true, -1, "", DrumPicture::none },
    { ';', 16, false, -1, "", DrumPicture::none },
}};

KeyboardPanel::KeyboardPanel()
{
    for (auto* b : { &doneButton, &octaveDown, &octaveUp, &notesButton, &chordsButton })
    {
        addAndMakeVisible (b);
        b->setWantsKeyboardFocus (false);
    }
    doneButton.setTooltip ("Close (Esc)");
    doneButton.onClick = [this] { if (onClose) onClose(); };
    octaveDown.onClick = [this] { moveOctave (-1); };
    octaveUp.onClick = [this] { moveOctave (1); };
    notesButton.setTooltip ("Every key plays one note");
    chordsButton.setTooltip ("Every key plays a whole chord that fits your song's key");
    notesButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    chordsButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    for (auto* b : { &notesButton, &chordsButton })
        b->setColour (juce::TextButton::buttonOnColourId, Theme::accent);
    notesButton.setToggleState (true, juce::dontSendNotification);
    notesButton.onClick = [this] { setChordMode (false); };
    chordsButton.onClick = [this] { setChordMode (true); };
    setTrack (Sound::keys, {});
}

void KeyboardPanel::setChordMode (bool shouldPlayChords)
{
    releaseAll();
    chordMode = shouldPlayChords;
    notesButton.setToggleState (! chordMode, juce::dontSendNotification);
    chordsButton.setToggleState (chordMode, juce::dontSendNotification);
    moveOctave (0); // (chords have fewer octaves)
}

void KeyboardPanel::setSongKey (int key)
{
    if (key == songKey)
        return;
    if (showsChords())
        releaseAll();
    songKey = key;
    chords = ChordPads::getChords (key);
    noteNames = ChordPads::getNoteNames (key);
    repaint();
}

void KeyboardPanel::setTrack (Sound newSound, const juce::String& name)
{
    if (newSound == sound && name == trackName)
        return;
    releaseAll();
    if (newSound != sound)
    {
        baseNote = newSound == Sound::bass ? 36 : 60;
        moreDrums = false;
    }
    sound = newSound;
    trackName = name;
    const bool canMove = sound == Sound::keys || sound == Sound::bass || hasMoreDrums();
    octaveDown.setVisible (canMove);
    octaveUp.setVisible (canMove);
    notesButton.setVisible (canPlayChords());
    chordsButton.setVisible (canPlayChords());
    octaveDown.setTooltip (isDrums() ? "The main drum sounds (Z)" : "Lower notes (Z)");
    octaveUp.setTooltip (isDrums() ? "More drum sounds (X)" : "Higher notes (X)");
    repaint();
}

KeyboardPanel::Drum KeyboardPanel::getDrum (int key) const
{
    const auto& k = keys[(size_t) key];
    if (moreDrums && hasMoreDrums())
        switch (k.letter) // (the snare, hi-hats, rim shot stay put, so you can keep a beat going)
        {
            case 'a': return { 35, "Kick 2", DrumPicture::kick2 };
            case 'd': return { 45, "Low-Mid Tom", DrumPicture::lowMidTom };
            case 'h': return { 53, "Ride Bell", DrumPicture::rideBell };
            case 'j': return { 59, "Ride 2", DrumPicture::ride2 };
            case 'k': return { 52, "China", DrumPicture::china };
            case 'l': return { 57, "Crash 2", DrumPicture::crash2 };
            case 'e': if (sound == Sound::acousticKit) break; // (its Ride is on the first page, so here's the Cowbell)
                      return { 51, "Ride", DrumPicture::ride };
            default:  break;
        }

    if (sound == Sound::acousticKit && ! (moreDrums && k.letter == 'e'))
        switch (k.letter)
        {
            case 'd': return { 40, "Snare 2", DrumPicture::snare2 };
            case 'l': return { 49, "Crash", DrumPicture::crash };
            case 'e': return { 51, "Ride", DrumPicture::ride };
            default:  break;
        }

    return { k.drumNote, k.drumName, k.picture };
}

int KeyboardPanel::getChordPad (int key) const
{
    static const juce::String letters ("asdfgh");
    return letters.indexOfChar (keys[(size_t) key].letter);
}

std::vector<int> KeyboardPanel::getNotes (int key) const
{
    if (sound == Sound::none)
        return {};
    if (showsChords())
    {
        const int pad = getChordPad (key);
        return pad < 0                 ? std::vector<int>()
             : sound == Sound::bass    ? ChordPads::getBassNote (chords[(size_t) pad], baseNote)
                                       : ChordPads::getNotes (chords[(size_t) pad], baseNote);
    }
    const int note = isDrums() ? getDrum (key).note : baseNote + keys[(size_t) key].semitone;
    return note < 0 ? std::vector<int>() : std::vector<int> { note };
}

//==============================================================================
// Playing

bool KeyboardPanel::handleKeyPress (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    if (mods.isCtrlDown() || mods.isAltDown() || mods.isCommandDown())
        return false; // Ctrl+S still saves

    const auto letter = (char) juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) key.getKeyCode());
    if (letter == 'z' || letter == 'x')
    {
        moveOctave (letter == 'z' ? -1 : 1);
        return true;
    }
    return std::any_of (keys.begin(), keys.end(), [letter] (const Key& k) { return k.letter == letter; });
}

bool KeyboardPanel::updateKeys()
{
    const auto mods = juce::ModifierKeys::getCurrentModifiers();
    const bool shortcut = mods.isCtrlDown() || mods.isAltDown();
    bool changed = false;
    for (int i = 0; i < (int) keys.size(); ++i)
    {
        const bool down = juce::KeyPress::isKeyCurrentlyDown (keys[(size_t) i].letter);
        if (down == typed[(size_t) i] || (down && shortcut))
            continue;
        typed[(size_t) i] = down;
        refresh (i);
        changed = true;
    }
    return changed;
}

void KeyboardPanel::releaseAll()
{
    typed.fill (false);
    mouseKey = -1;
    for (int i = 0; i < (int) keys.size(); ++i)
        refresh (i);
}

void KeyboardPanel::playWithMouse (int key)
{
    const int before = std::exchange (mouseKey, key);
    if (before == key)
        return;
    if (before >= 0) refresh (before);
    if (key >= 0)    refresh (key);
}

void KeyboardPanel::refresh (int key)
{
    const bool held = typed[(size_t) key] || mouseKey == key;
    if (held == sounding.isDown (key))
        return;

    // (It lets go of the notes it's really playing, even if the octave has changed since.)
    const auto send = [this] (int note, bool on) { if (onNote) onNote (note, on ? velocity : 0); };
    if (held) sounding.press (key, getNotes (key), send);
    else      sounding.release (key, send);
    repaint();
}

void KeyboardPanel::moveOctave (int direction)
{
    if (isDrums())
    {
        moreDrums = hasMoreDrums() && direction > 0;
        repaint();
        return;
    }
    if (sound == Sound::none)
        return;
    baseNote = showsChords() ? juce::jlimit (ChordPads::lowestBase, ChordPads::highestBase, baseNote + 12 * direction)
                             : juce::jlimit (24, 96, baseNote + 12 * direction);
    repaint();
}

//==============================================================================
// Drawing

juce::Rectangle<float> KeyboardPanel::getKeyBounds (int key) const
{
    auto area = getLocalBounds().withTrimmedLeft (titleWidth).withTrimmedRight (buttonWidth).reduced (0, 14).toFloat();
    const auto& k = keys[(size_t) key];

    if (showsChords())
    {
        const int pad = getChordPad (key);
        const float width = area.getWidth() / (float) ChordPads::numPads;
        return pad < 0 ? juce::Rectangle<float>() : area.withX (area.getX() + (float) pad * width).withWidth (width).reduced (3.0f, 2.0f);
    }

    if (isDrums())
    {
        // Eleven pads: the letters A to L in a row, then W and E.
        if (k.drumNote < 0)
            return {};
        int place = 0;
        for (int i = 0; i < (int) keys.size(); ++i)
            if (keys[(size_t) i].drumNote >= 0 && (keys[(size_t) i].black == k.black ? i < key : ! keys[(size_t) i].black))
                ++place;
        const float width = juce::jmin (112.0f, area.getWidth() / 11.0f);
        return area.withX (area.getX() + place * width).withWidth (width).reduced (3.0f, 6.0f);
    }

    const float width = juce::jmin (84.0f, area.getWidth() / (float) numWhite);
    int whitesBefore = 0;
    for (int i = 0; i < key; ++i)
        whitesBefore += keys[(size_t) i].black ? 0 : 1;
    const float x = area.getX() + whitesBefore * width;
    return k.black ? juce::Rectangle<float> (x - width * 0.3f, area.getY(), width * 0.6f, area.getHeight() * 0.58f)
                   : juce::Rectangle<float> (x, area.getY(), width, area.getHeight()).reduced (1.5f, 0.0f);
}

int KeyboardPanel::findKeyAt (juce::Point<float> position) const
{
    for (const bool black : { true, false }) // (the black keys are on top)
        for (int i = 0; i < (int) keys.size(); ++i)
            if (keys[(size_t) i].black == black && ! getNotes (i).empty() && getKeyBounds (i).contains (position))
                return i;
    return -1;
}

void KeyboardPanel::resized()
{
    doneButton.setBounds (getLocalBounds().removeFromRight (buttonWidth).withSizeKeepingCentre (90, 32));
    octaveDown.setBounds (20, getHeight() - 44, 34, 28);
    octaveUp.setBounds (titleWidth - 64, getHeight() - 44, 34, 28);
    auto modes = juce::Rectangle<int> (20, 64, titleWidth - 50, 28);
    notesButton.setBounds (modes.removeFromLeft (modes.getWidth() / 2));
    chordsButton.setBounds (modes);
}

void KeyboardPanel::paint (juce::Graphics& g)
{
    g.setColour (Theme::surface);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), Theme::radiusLarge);

    auto title = getLocalBounds().removeFromLeft (titleWidth).withTrimmedLeft (20).withTrimmedRight (12);
    title.removeFromTop (14);
    g.setColour (Theme::textMuted);
    g.setFont (juce::FontOptions (Theme::textCaption));
    const auto caption = ! showsChords()            ? juce::String ("COMPUTER KEYBOARD")
                       : SongKey::isSet (songKey)   ? "CHORDS IN " + SongKey::rootName (songKey) + (SongKey::isMinor (songKey) ? " MINOR" : " MAJOR")
                                                    : juce::String ("CHORDS IN C (NO KEY SET)");
    g.drawText (caption, title.removeFromTop (18), juce::Justification::centredLeft);
    g.setColour (Theme::text);
    g.setFont (juce::FontOptions (Theme::textTitle, juce::Font::bold));
    g.drawText (sound == Sound::none ? "Add a drum or keyboard track" : trackName, title.removeFromTop (26), juce::Justification::centredLeft);

    g.setColour (Theme::textMuted);
    g.setFont (juce::FontOptions (Theme::textSmall));
    if (octaveDown.isVisible())
        g.drawText (isDrums() ? juce::String (moreDrums ? "Sounds 2 of 2" : "Sounds 1 of 2")
                              : "Octave  " + juce::MidiMessage::getMidiNoteName (baseNote, true, true, 3),
                    octaveDown.getBounds().withLeft (octaveDown.getRight()).withRight (octaveUp.getX()), juce::Justification::centred);

    const bool drums = isDrums();
    for (const bool black : { false, true })
        for (int i = 0; i < (int) keys.size(); ++i)
        {
            const auto& k = keys[(size_t) i];
            if (k.black != black || getNotes (i).empty())
                continue;

            const auto box = getKeyBounds (i);
            const bool down = sounding.isDown (i);
            const bool dark = drums || showsChords() || black;
            g.setColour (down ? Theme::accent : drums || showsChords() ? Theme::raised : black ? Theme::well : juce::Colour (0xffd9dbe0));
            g.fillRoundedRectangle (box, Theme::radiusSmall);

            const auto letter = juce::String::charToString ((juce::juce_wchar) k.letter).toUpperCase();
            g.setColour (down || dark ? Theme::text : juce::Colour (0xff1a1a1a));
            g.setFont (juce::FontOptions (Theme::textTitle, juce::Font::bold));
            auto text = box.toNearestInt().reduced (2, 6);
            if (showsChords())
            {
                const auto& chord = chords[(size_t) getChordPad (i)];
                g.drawText (letter, text.removeFromBottom (24), juce::Justification::centred);
                g.setColour (down ? Theme::text : Theme::textMuted);
                g.setFont (juce::FontOptions (Theme::textSmall));
                g.drawText (sound == Sound::bass ? chord.noteNames[0] // (just the root: see getNotes)
                                                 : chord.noteNames[0] + "   " + chord.noteNames[1] + "   " + chord.noteNames[2], text.removeFromBottom (24), juce::Justification::centred);
                g.setColour (Theme::text);
                g.setFont (juce::FontOptions (30.0f, juce::Font::bold));
                g.drawText (chord.name, text, juce::Justification::centred);
            }
            else if (drums)
            {
                const auto drum = getDrum (i);
                auto name = text.removeFromBottom (18), letterRow = text.removeFromBottom (20);
                g.drawText (letter, letterRow, juce::Justification::centred);
                g.setColour (down ? Theme::text : Theme::textMuted);
                g.setFont (juce::FontOptions (Theme::textSmall));
                g.drawFittedText (drum.name, name, juce::Justification::centred, 1);
                drawDrumPicture (g, drum.picture, text.toFloat().reduced (0.0f, 1.0f));
            }
            else
            {
                // The note is what matters; the letter to press is a little key cap under it.
                const auto cap = text.removeFromBottom (18).withSizeKeepingCentre (20, 18).toFloat();
                g.setFont (juce::FontOptions (black ? Theme::textTitle : 26.0f, juce::Font::bold));
                g.drawText (noteNames[(size_t) (k.semitone % 12)], text.removeFromBottom (black ? 24 : 28), juce::Justification::centred);

                g.setColour (down ? juce::Colours::white.withAlpha (0.25f) : black ? Theme::raisedHover : juce::Colour (0xffc4c7cf));
                g.fillRoundedRectangle (cap, 4.0f);
                g.setColour (down ? Theme::text : black ? Theme::textMuted : juce::Colour (0xff464a54));
                g.setFont (juce::FontOptions (Theme::textCaption, juce::Font::bold));
                g.drawText (letter, cap, juce::Justification::centred);
            }
        }
}
