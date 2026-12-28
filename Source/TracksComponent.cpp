#include "TracksComponent.h"
#include "Theme.h"
#include "TrackColours.h"
#include <map>

namespace
{
    const juce::Colour laneColour       = Theme::surface;
    const juce::String emptyAudioTrackHint { "Empty - click here, then press R to record" };
    const juce::Colour gridColour       { 0xff26282d };
    const juce::Colour midiTrackColour  { 0xff5c9ded }; // blue = MIDI track
    const juce::Colour audioTrackColour { 0xffe0a030 }; // amber = audio track
    const juce::Colour recordingColour  { 0xffe53935 };

    // The instrument menu's item IDs: each item is a choice (ID 1 = menuChoices[0]...), plus:
    constexpr int openFolderItemId = 10000;
}

TracksComponent::TracksComponent (Transport& transportToUse, const TimelineView& viewToUse,
                                  AudioTrackList& audioTracksToUse, AudioRecorder& recorderToUse,
                                  InstrumentTrackList& instrumentTracksToUse, MidiRecorder& midiRecorderToUse)
    : transport (transportToUse), view (viewToUse), audioTracks (audioTracksToUse), recorder (recorderToUse),
      instrumentTracks (instrumentTracksToUse), midiRecorder (midiRecorderToUse)
{
    for (int i = 0; i < InstrumentTrackList::maxTracks; ++i)
    {
        auto& header = instrumentHeaders[(size_t) i];
        addChildComponent (header); // hidden until the track exists
        header.setShowsInstrumentMenu (true);
        header.onClick = [this, i] { setRecordTrack (TrackLayout::instrumentTrack (i)); };
        header.onDragged = [this, i] (const juce::MouseEvent& e) { dragTrackHeader (TrackLayout::instrumentTrack (i), e); };
        header.onDragEnded = [this] (const juce::MouseEvent& e) { endTrackHeaderDrag (e); };
        header.onFoldClicked = [this, i] { setFolded (TrackLayout::instrumentTrack (i), ! instrumentTracks[i].folded); };
        header.volumeSlider.setDoubleClickReturnValue (true, 0.8);
        header.volumeSlider.onValueChange = [this, i]
        {
            instrumentTracks[i].volume = (float) instrumentHeaders[(size_t) i].volumeSlider.getValue();
            notifySongChanged();
        };
        header.muteButton.onClick = [this, i]
        {
            midiOf (i).muted = instrumentHeaders[(size_t) i].muteButton.getToggleState();
            notifySongChanged();
        };
        header.soloButton.onClick = [this, i]
        {
            midiOf (i).soloed = instrumentHeaders[(size_t) i].soloButton.getToggleState();
            notifySongChanged();
        };
        header.automationButton.onClick = [this, i] { toggleAutomation (TrackLayout::instrumentTrack (i)); };
        header.onRenameRequested = [this, i] { instrumentHeaders[(size_t) i].startRenaming (instrumentTracks[i].name); };
        header.onRename = [this, i] (const juce::String& newName)
        {
            instrumentTracks[i].name = newName;
            redrawInstrumentHeader (i); // (its new name)
            notifySongChanged();
            if (onTracksRearranged)
                onTracksRearranged(); // (the Smart Controls panel shows the name too)
        };
        header.onRightClick = [this, i]
        {
            juce::PopupMenu menu;
            menu.addItem ("Rename Track", [this, i] { instrumentHeaders[(size_t) i].startRenaming (instrumentTracks[i].name); });
            addColourMenu (menu, instrumentTracks[i].colour, [this, i] (juce::Colour colour)
            {
                instrumentTracks[i].colour = colour;
                redrawInstrumentHeader (i); // (its new colour)
            });
            menu.addItem ("Delete Track", instrumentTracks.size() > 1 && ! transport.isRecording,
                          false, [this, i] { deleteInstrumentTrack (i); });
            menu.showMenuAsync (juce::PopupMenu::Options());
        };
        header.instrumentMenu.onChange = [this, i]
        {
            const int id = instrumentHeaders[(size_t) i].instrumentMenu.getSelectedId();

            if (id == openFolderItemId)
            {
                // Open the Instruments (or Drum Kits) folder in File Explorer, so you can add more.
                const auto folder = isDrumTrack (i) ? InstrumentTrack::getDrumKitsFolder() : SongFile::getInstrumentsFolder();
                folder.createDirectory();
                folder.startAsProcess();
                refreshInstrumentMenus(); // (puts the menu back on the current instrument)
                return;
            }

            if (id >= 1 && id <= menuChoices[(size_t) i].size())
                chooseInstrument (i, menuChoices[(size_t) i][id - 1], true);
        };
    }

    for (int i = 0; i < AudioTrackList::maxTracks; ++i)
    {
        auto& header = audioHeaders[(size_t) i];
        addChildComponent (header); // hidden until the track exists
        header.onClick = [this, i] { setRecordTrack (i); };
        header.onDragged = [this, i] (const juce::MouseEvent& e) { dragTrackHeader (i, e); };
        header.onDragEnded = [this] (const juce::MouseEvent& e) { endTrackHeaderDrag (e); };
        header.onFoldClicked = [this, i] { setFolded (i, ! audioTracks[i].folded); };
        header.volumeSlider.setDoubleClickReturnValue (true, 1.0);
        header.volumeSlider.onValueChange = [this, i]
        {
            audioTracks[i].volume = (float) audioHeaders[(size_t) i].volumeSlider.getValue();
            notifySongChanged();
        };
        header.muteButton.onClick = [this, i]
        {
            audioTracks[i].muted = audioHeaders[(size_t) i].muteButton.getToggleState();
            notifySongChanged();
        };
        header.soloButton.onClick = [this, i]
        {
            audioTracks[i].soloed = audioHeaders[(size_t) i].soloButton.getToggleState();
            notifySongChanged();
        };
        header.automationButton.onClick = [this, i] { toggleAutomation (i); };
        header.setShowsInputButton (false); // (see updateInputButtons)
        header.inputButton.onClick = [this, i] { showInputMenu (i); };
        header.onRenameRequested = [this, i] { audioHeaders[(size_t) i].startRenaming (audioTracks[i].name); };
        header.onRename = [this, i] (const juce::String& newName)
        {
            audioTracks[i].name = newName;
            audioHeaders[(size_t) i].setTrack (newName, emptyAudioTrackHint, audioTracks[i].colour);
            notifySongChanged();
            if (onTracksRearranged)
                onTracksRearranged();
        };
        header.onRightClick = [this, i]
        {
            juce::PopupMenu menu;
            menu.addItem ("Rename Track", [this, i] { audioHeaders[(size_t) i].startRenaming (audioTracks[i].name); });
            addColourMenu (menu, audioTracks[i].colour, [this, i] (juce::Colour colour)
            {
                audioTracks[i].colour = colour;
                audioHeaders[(size_t) i].setTrack (audioTracks[i].name, emptyAudioTrackHint, colour);
            });
            menu.addItem ("Delete Track", audioTracks.size() > 1 && ! transport.isRecording,
                          false, [this, i] { deleteAudioTrack (i); });
            menu.showMenuAsync (juce::PopupMenu::Options());
        };
    }

    addAndMakeVisible (newTrackButton);
    newTrackButton.setWantsKeyboardFocus (false);
    newTrackButton.setTooltip ("Add a track: for your voice or guitar, a keyboard, or drums");
    newTrackButton.onClick = [this] { showNewTrackChooser(); };

    refreshInstrumentMenus();
    addInstrumentTrack(); // start with a Piano...
    addAudioTrack();      // ...and one audio track
}

//==============================================================================
// Tracks

void TracksComponent::addAudioTrack()
{
    const int index = audioTracks.size();
    if (index >= AudioTrackList::maxTracks)
        return;

    TrackState fresh; // volume 1, not muted, knobs at normal, no regions
    fresh.id = nextTrackId++;
    fresh.name = makeNewTrackName();
    fresh.colour = audioTracks.size() == 0 && instrumentTracks.size() <= 1 ? TrackColours::defaultAudio : pickNewTrackColour();

    // Set the track up FIRST, then increase the count, so the audio thread
    // never sees a half-ready track.
    setTrackState (index, fresh);
    audioTracks.count = index + 1;
    audioHeaders[(size_t) index].setVisible (true);

    setRecordTrack (index); // a new track is usually where you want to record next
    refreshTrackHeaders();
}

void TracksComponent::deleteAudioTrack (int trackIndex)
{
    if (transport.isRecording || audioTracks.size() <= 1 || trackIndex < 0 || trackIndex >= audioTracks.size())
        return;

    saveUndoState(); // Ctrl+Z brings the track back, regions, knobs and all

    auto tracks = takeSnapshot().tracks;
    tracks.erase (tracks.begin() + trackIndex);
    setAllTracks (tracks); // the tracks below move up one row

    // Keep the same track selected (it may have moved up a row). If the deleted
    // track was the selected one, the track that took its place is selected.
    if (! TrackLayout::isInstrumentTrack (recordTrackIndex))
    {
        if (recordTrackIndex > trackIndex || recordTrackIndex >= audioTracks.size())
            --recordTrackIndex;
        setRecordTrack (juce::jmax (0, recordTrackIndex));
    }

    selectOnly (0);
    refreshTrackHeaders();
    repaint();
}

//==============================================================================
// Instrument tracks

void TracksComponent::addInstrumentTrack()
{
    const int index = instrumentTracks.size();
    if (index >= InstrumentTrackList::maxTracks)
        return;

    InstrumentState fresh; // Simple Keys, volume 0.8, knobs at normal, no regions
    fresh.id = nextTrackId++;
    fresh.name = makeNewInstrumentName();
    fresh.colour = instrumentTracks.size() == 0 ? TrackColours::defaultInstrument : pickNewTrackColour();

    setInstrumentState (index, fresh);
    instrumentTracks.count = index + 1;
    instrumentHeaders[(size_t) index].setVisible (true);

    setRecordTrack (TrackLayout::instrumentTrack (index));
    refreshTrackHeaders();

    if (onTracksRearranged)
        onTracksRearranged();
}

void TracksComponent::deleteInstrumentTrack (int index)
{
    if (transport.isRecording || instrumentTracks.size() <= 1 || index < 0 || index >= instrumentTracks.size())
        return;

    saveUndoState(); // Ctrl+Z brings it back, instrument and all

    auto tracks = takeSnapshot().instruments;
    tracks.erase (tracks.begin() + index);
    setAllInstrumentTracks (tracks); // the tracks below move up one row

    if (TrackLayout::isInstrumentTrack (recordTrackIndex))
    {
        int selected = TrackLayout::instrumentIndex (recordTrackIndex);
        if (selected > index || selected >= instrumentTracks.size())
            --selected;
        setRecordTrack (TrackLayout::instrumentTrack (juce::jmax (0, selected)));
    }

    liveInstrumentIndex = juce::jlimit (0, instrumentTracks.size() - 1, liveInstrumentIndex);
    selectOnly (0);
    refreshTrackHeaders();
    repaint();
}

void TracksComponent::showNewTrackChooser()
{
    auto chooser = std::make_unique<NewTrackChooser> ([safeThis = juce::Component::SafePointer<TracksComponent> (this)] (NewTrackChooser::Kind kind)
                                                      {
                                                          if (safeThis != nullptr)
                                                              safeThis->addTrackOfKind (kind);
                                                      },
                                                      audioTracks.size() < AudioTrackList::maxTracks,
                                                      instrumentTracks.size() < InstrumentTrackList::maxTracks);
    // Inside the main window (so it never hangs off the window's edge), pointing at the button.
    auto* window = getTopLevelComponent();
    juce::CallOutBox::launchAsynchronously (std::move (chooser), window->getLocalArea (&newTrackButton, newTrackButton.getLocalBounds()), window);
}

void TracksComponent::addTrackOfKind (NewTrackChooser::Kind kind)
{
    if (transport.isRecording)
        return;

    saveUndoState(); // so Ctrl+Z can remove the track again

    if (kind == NewTrackChooser::Kind::voiceOrGuitar)
    {
        addAudioTrack(); // (it becomes the record track)
    }
    else
    {
        const int index = instrumentTracks.size();
        addInstrumentTrack(); // (it becomes the record track, and your keyboard plays it)
        if (index >= instrumentTracks.size())
            return; // (no room)

        if (kind == NewTrackChooser::Kind::drums)
        {
            instrumentTracks[index].name = makeUniqueInstrumentName ("Drums");
            // A real drum kit if it's installed; otherwise the 808 drum machine.
            chooseInstrument (index, InstrumentTrack::getAcousticKitFile().existsAsFile() ? InstrumentTrack::builtInAcousticKit
                                                                                          : InstrumentTrack::builtInDrums, false);
        }
        else
        {
            // The instrument you last picked for a keyboard part (unless that was a drum machine).
            auto choice = getDefaultKeyboardInstrument ? getDefaultKeyboardInstrument() : juce::String();
            if (InstrumentTrack::isDrumKit (choice))
                choice = {};
            instrumentTracks[index].name = makeUniqueInstrumentName (index == 0 ? "Piano" : "Keys");
            chooseInstrument (index, choice, false);
        }
        redrawInstrumentHeader (index);
        if (onTracksRearranged)
            onTracksRearranged(); // (the mixer and Smart Controls show the name)
        if (kind == NewTrackChooser::Kind::drums && onDrumsTrackAdded)
            onDrumsTrackAdded();
    }

    notifySongChanged();
    repaint();
}

juce::String TracksComponent::makeUniqueInstrumentName (const juce::String& base) const
{
    // "Drums", then "Drums 2", "Drums 3"... (skipping names already used).
    for (int number = 1;; ++number)
    {
        const auto name = number == 1 ? base : base + " " + juce::String (number);
        bool used = false;
        for (int i = 0; i < instrumentTracks.size(); ++i)
            used = used || instrumentTracks[i].name == name;
        if (! used)
            return name;
    }
}

juce::String TracksComponent::makeNewInstrumentName() const
{
    // The first one is the Piano; after that "Instrument 2", "Instrument 3"...
    for (int number = 1;; ++number)
    {
        const auto name = number == 1 ? juce::String ("Piano") : "Instrument " + juce::String (number);
        bool used = false;
        for (int i = 0; i < instrumentTracks.size(); ++i)
            used = used || instrumentTracks[i].name == name;
        if (! used)
            return name;
    }
}

TracksComponent::InstrumentState TracksComponent::getInstrumentState (int index) const
{
    const auto& track = instrumentTracks[index];
    return { track.id, track.name, track.volume.load(), track.midi.muted.load(), track.midi.soloed.load(),
             track.effects.getAllKnobs(), track.instrumentChoice, track.midi.getRegions(), track.colour, track.pan.load(),
             track.volumeAutomation.getPoints(), track.showAutomation, track.drummer, track.folded };
}

void TracksComponent::setInstrumentState (int index, const InstrumentState& state)
{
    auto& track = instrumentTracks[index];
    track.id = state.id;
    track.name = state.name;
    track.volume = state.volume;
    track.midi.muted = state.muted;
    track.midi.soloed = state.soloed;
    track.effects.setAllKnobs (state.knobs);
    track.midi.setRegions (state.regions);
    track.colour = state.colour;
    track.pan = state.pan;
    track.volumeAutomation.setPoints (state.volumeAutomation);
    track.showAutomation = state.showAutomation;
    track.drummer = state.drummer;
    track.folded = state.folded;

    auto& header = instrumentHeaders[(size_t) index];
    header.setTrack (state.name, {}, state.colour);
    header.volumeSlider.setValue (state.volume, juce::dontSendNotification);
    header.muteButton.setToggleState (state.muted, juce::dontSendNotification);
    header.soloButton.setToggleState (state.soloed, juce::dontSendNotification);
    header.automationButton.setToggleState (state.showAutomation, juce::dontSendNotification);
    header.setFolded (state.folded);
    shownInstrumentStates[(size_t) index] = SfzInstrument::State::none; // (refresh the "loading..." text)

    chooseInstrument (index, state.instrument, false);
}

void TracksComponent::setAllInstrumentTracks (const std::vector<InstrumentState>& tracks)
{
    // Hidden from the audio thread while they're rearranged (see setAllTracks).
    instrumentTracks.count = 0;

    const int numTracks = juce::jlimit (1, (int) InstrumentTrackList::maxTracks, (int) tracks.size());
    for (int i = 0; i < numTracks; ++i)
        setInstrumentState (i, i < (int) tracks.size() ? tracks[(size_t) i] : InstrumentState { nextTrackId++, "Piano" });

    for (int i = numTracks; i < InstrumentTrackList::maxTracks; ++i)
    {
        midiOf (i).setRegions ({});         // an unused slot stays silent...
        instrumentTracks[i].sfz.unload();   // ...and frees its samples
    }

    instrumentTracks.count = numTracks;
    refreshInstrumentMenus(); // (now that every track is in: "This song's samplers" lists them all)

    if (onTracksRearranged)
        onTracksRearranged();
}

void TracksComponent::refreshInstrumentMenus()
{
    struct Entry { juce::String label, choice; bool isHeading = false, enabled = true; };
    const auto heading = [] (const juce::String& text) { return Entry { text, {}, true }; };

    // --- Keyboard instruments ---
    std::vector<Entry> keyboard { { "Simple Keys (built-in)", {} },
                                  { "Electric Piano (built-in)", InstrumentTrack::builtInElectricPiano },
                                  { "Soft Pad (built-in)", InstrumentTrack::builtInSoftPad },
                                  { "808 Bass (built-in)", InstrumentTrack::builtIn808 },
                                  { "Synth Bass (built-in)", InstrumentTrack::builtInSynthBass } };
    std::map<juce::String, std::pair<juce::String, juce::File>> groups; // group -> (its name in the menu, the file listed)
    const auto groupOf = [] (const juce::File& file)
    {
        return file.getParentDirectory().getFullPathName() + "|"
             + file.getFileNameWithoutExtension().upToFirstOccurrenceOf (" - ", false, false).trim();
    };
    {
        // The .sfz files in Documents\BandSketch\Instruments. Several versions of one instrument
        // ("Piano - muted", "Piano - vel XFades"...) show as one: the plainest (shortest name).
        // (Its Samples folder holds samplers made by older versions: they aren't listed.)
        const auto folder = SongFile::getInstrumentsFolder();
        auto files = folder.findChildFiles (juce::File::findFiles, true, "*.sfz");
        files.sort();
        std::map<juce::String, juce::File> plainest; // "folder|first part of the name" -> file
        for (auto& file : files)
        {
            if (file.isAChildOf (folder.getChildFile ("Samples")))
                continue;
            auto& best = plainest[groupOf (file)];
            if (best == juce::File() || file.getFileName().length() < best.getFileName().length())
                best = file;
        }
        std::vector<Entry> found;
        for (auto& [key, file] : plainest)
        {
            // The piano that comes with BandSketch gets a plain name.
            const auto label = file.getParentDirectory().getFileName() == "LivingRoom Upright"
                                   ? juce::String ("Piano (recorded)")
                                   : key.fromFirstOccurrenceOf ("|", false, false);
            found.push_back ({ label.isNotEmpty() ? label : file.getFileNameWithoutExtension(), SongFile::instrumentToText (file) });
            groups[key] = { found.back().label, file };
        }
        std::sort (found.begin(), found.end(), [] (const Entry& a, const Entry& b)
        {
            return (a.label != "Piano (recorded)") < (b.label != "Piano (recorded)") // (the piano first)
                || ((a.label != "Piano (recorded)") == (b.label != "Piano (recorded)") && a.label.compareNatural (b.label) < 0);
        });
        if (! found.empty())
            keyboard.push_back (heading ("Your instruments"));
        keyboard.insert (keyboard.end(), found.begin(), found.end());

        // This song's samplers (the ones its tracks use).
        juce::StringArray samplers;
        for (int i = 0; i < instrumentTracks.size(); ++i)
            if (instrumentTracks[i].instrumentChoice.startsWith (InstrumentTrack::songSamplerPrefix))
                samplers.addIfNotAlreadyThere (instrumentTracks[i].instrumentChoice);
        samplers.sort (true);
        if (! samplers.isEmpty())
            keyboard.push_back (heading ("This song's samplers"));
        for (auto& choice : samplers)
            keyboard.push_back ({ getInstrumentFile (choice).getFileNameWithoutExtension(), choice });
    }

    // --- Drum kits ---
    const bool acousticInstalled = InstrumentTrack::getAcousticKitFile().existsAsFile();
    std::vector<Entry> drums { heading ("Drum kits"),
                               { acousticInstalled ? "Acoustic Kit (recorded drums)" : "Acoustic Kit (not installed)",
                                 InstrumentTrack::builtInAcousticKit, false, acousticInstalled },
                               { "808 Drum Machine (electronic)", InstrumentTrack::builtInDrums },
                               { "Dance Kit (electronic)", InstrumentTrack::builtInDanceKit },
                               { "Trap Kit (electronic)", InstrumentTrack::builtInTrapKit } };
    {
        // Kits you added to Documents\BandSketch\Drum Kits (besides the Acoustic Kit).
        const auto folder = InstrumentTrack::getDrumKitsFolder();
        auto files = folder.findChildFiles (juce::File::findFiles, true, "*.sfz");
        files.sort();
        bool first = true;
        for (auto& file : files)
        {
            if (file.isAChildOf (InstrumentTrack::getAcousticKitFile().getParentDirectory()))
                continue;
            if (std::exchange (first, false))
                drums.push_back (heading ("Your drum kits"));
            drums.push_back ({ file.getFileNameWithoutExtension(),
                               InstrumentTrack::userDrumKitPrefix + file.getRelativePathFrom (folder).replaceCharacter ('\\', '/') });
        }
    }

    for (int i = 0; i < InstrumentTrackList::maxTracks; ++i)
    {
        auto& menu = instrumentHeaders[(size_t) i].instrumentMenu;
        auto& choices = menuChoices[(size_t) i];
        menu.clear (juce::dontSendNotification);
        choices.clear();

        const bool isDrums = isDrumTrack (i); // (from its instrument: right even while a song is loading)
        auto entries = isDrums ? drums : keyboard;

        // What's chosen now is always in the menu (even if it isn't offered any more,
        // like the Lo-Fi Kit, or one of the piano's other versions).
        const auto& current = instrumentTracks[i].instrumentChoice;
        if (std::none_of (entries.begin(), entries.end(), [&] (const Entry& e) { return ! e.isHeading && e.choice == current; }))
        {
            const auto file = getInstrumentFile (current);
            auto label = file.getFileNameWithoutExtension();
            if (current == InstrumentTrack::builtInLoFiKit)
                label = "Lo-Fi Kit (electronic)";
            else if (! file.existsAsFile())
                label << " (missing)";
            else if (auto group = groups.find (groupOf (file)); group != groups.end())
                label = group->second.first // another version of a listed instrument: "Piano (recorded) - muted"
                      + label.fromFirstOccurrenceOf (group->second.second.getFileNameWithoutExtension(), false, false);
            entries.push_back ({ label, current });
        }

        for (auto& entry : entries)
        {
            if (entry.isHeading)
            {
                menu.addSectionHeading (entry.label);
                continue;
            }
            choices.add (entry.choice);
            menu.addItem (entry.label, choices.size());
            menu.setItemEnabled (choices.size(), entry.enabled);
        }
        menu.addSeparator();
        menu.addItem (isDrums ? "Open Drum Kits folder..." : "Open Instruments folder...", openFolderItemId);

        // Show what's chosen now.
        menu.setSelectedId (choices.indexOf (current) + 1, juce::dontSendNotification);
    }
}

juce::File TracksComponent::getInstrumentFile (const juce::String& choice) const
{
    if (choice == InstrumentTrack::builtInAcousticKit)
        return InstrumentTrack::getAcousticKitFile();
    if (choice.startsWith (InstrumentTrack::userDrumKitPrefix))
        return InstrumentTrack::getDrumKitsFolder().getChildFile (choice.fromFirstOccurrenceOf (":", false, false));
    if (choice.startsWith (InstrumentTrack::songSamplerPrefix))
        return getSongSamplersFolder ? getSongSamplersFolder().getChildFile (choice.fromFirstOccurrenceOf (":", false, false))
                                     : juce::File();
    if (InstrumentTrack::builtInOf (choice) != InstrumentTrack::simpleKeysSound)
        return {};
    return SongFile::instrumentFromText (choice);
}

void TracksComponent::reloadSongSamplers()
{
    for (int i = 0; i < instrumentTracks.size(); ++i)
        if (instrumentTracks[i].instrumentChoice.startsWith (InstrumentTrack::songSamplerPrefix))
            chooseInstrument (i, instrumentTracks[i].instrumentChoice, false);
}

void TracksComponent::chooseInstrument (int index, const juce::String& choice, bool chosenByYou)
{
    auto& track = instrumentTracks[index];
    auto& sfz = track.sfz;
    track.instrumentChoice = choice;
    const bool isDrums = InstrumentTrack::isDrumKit (choice);
    if (isDrums)
        track.drums.setKit (InstrumentTrack::drumKitOf (choice));
    track.borrowsCowbell = choice == InstrumentTrack::builtInAcousticKit;
    track.builtIn = InstrumentTrack::builtInOf (choice);

    // An .sfz file? (Simple Keys, the other synths and the synthesized drums are built in: no file.)
    const auto sfzFile = getInstrumentFile (choice);

    if (sfzFile != sfz.getFile() || sfz.getState() == SfzInstrument::State::failed)
    {
        if (sfzFile.existsAsFile())
            sfz.load (sfzFile);   // loads in the background; the built-in sound plays until it's ready
        else
            sfz.unload();         // a built-in sound (or the file has gone missing)
    }

    if (chosenByYou)
    {
        notifySongChanged();
        if (onInstrumentChosen)
            onInstrumentChosen (choice);
    }

    refreshInstrumentMenus();
    updateInstrumentHeaders();
}

bool TracksComponent::isSilenced (int track) const
{
    bool anySoloed = false;
    for (int i = 0; i < instrumentTracks.size(); ++i) anySoloed = anySoloed || instrumentTracks[i].midi.soloed;
    for (int i = 0; i < audioTracks.size(); ++i)      anySoloed = anySoloed || audioTracks[i].soloed;

    const bool muted  = TrackLayout::isInstrumentTrack (track) ? instrumentTracks[TrackLayout::instrumentIndex (track)].midi.muted.load()
                                                               : audioTracks[track].muted.load();
    const bool soloed = TrackLayout::isInstrumentTrack (track) ? instrumentTracks[TrackLayout::instrumentIndex (track)].midi.soloed.load()
                                                               : audioTracks[track].soloed.load();
    return muted || (anySoloed && ! soloed);
}

int TracksComponent::getTrackOnRow (int row) const
{
    // The track order you've chosen (see rowOrder). (Before it's been set up: the
    // instrument tracks first, then the audio tracks.)
    if (row >= 0 && row < (int) rowOrder.size())
        if (const int track = getTrackWithId (rowOrder[(size_t) row]); track != noTrack)
            return track;
    return row < instrumentTracks.size() ? TrackLayout::instrumentTrack (row) : row - instrumentTracks.size();
}

void TracksComponent::updateHeaderStates()
{
    // ~30 times a second: the arm pulse, dimming for silent tracks, and hints on empty tracks.
    const bool recording = transport.isRecording;
    for (int i = 0; i < instrumentTracks.size(); ++i)
    {
        auto& header = instrumentHeaders[(size_t) i];
        const int track = TrackLayout::instrumentTrack (i);
        header.setRecording (recording && track == recordTrackIndex);
        if (recording && track == recordTrackIndex && instrumentTracks[i].folded)
            setFolded (track, false); // recording on a folded track? Open it, so you can see the take
        header.setSilenced (isSilenced (track));
        header.setHasAutomation (instrumentTracks[i].volumeAutomation.isActive());
    }
    for (int i = 0; i < audioTracks.size(); ++i)
    {
        auto& header = audioHeaders[(size_t) i];
        header.setRecording (recording && i == recordTrackIndex);
        if (recording && i == recordTrackIndex && audioTracks[i].folded)
            setFolded (i, false); // recording on a folded track? Open it, so you can see the take
        header.setSilenced (isSilenced (i));
        header.setHasAutomation (audioTracks[i].volumeAutomation.isActive());
        header.setShowsHint (! audioTracks[i].hasRegions()); // (not getRegions: that would hold up the audio)
    }
}

void TracksComponent::updateInstrumentHeaders()
{
    // Show "loading..." while the samples load (it can take a few seconds).
    // (This runs many times a second, so only headers whose state changed are redrawn.)
    for (int i = 0; i < instrumentTracks.size(); ++i)
        if (instrumentTracks[i].sfz.getState() != shownInstrumentStates[(size_t) i])
            redrawInstrumentHeader (i);
}

void TracksComponent::redrawInstrumentHeader (int i)
{
    // The name (plus "loading..." etc.) and colour, as they are right now.
    const auto state = instrumentTracks[i].sfz.getState();
    shownInstrumentStates[(size_t) i] = state;
    const auto& name = instrumentTracks[i].name;
    instrumentHeaders[(size_t) i].setTrack (state == SfzInstrument::State::loading ? name + "  (loading...)"
                                            : state == SfzInstrument::State::failed  ? name + "  (couldn't load)"
                                                                                     : name,
                                            {}, instrumentTracks[i].colour);
}

juce::String TracksComponent::makeNewTrackName() const
{
    // The lowest number that isn't used yet: delete "Audio 2", and the next new track is "Audio 2" again.
    for (int number = 1;; ++number)
    {
        const auto name = "Audio " + juce::String (number);
        bool used = false;
        for (int i = 0; i < audioTracks.size(); ++i)
            used = used || audioTracks[i].name == name;
        if (! used)
            return name;
    }
}

TracksComponent::TrackState TracksComponent::getTrackState (int trackIndex) const
{
    const auto& track = audioTracks[trackIndex];
    return { track.id, track.name, track.volume.load(), track.muted.load(), track.soloed.load(),
             track.effects.getAllKnobs(), track.getRegions(), track.colour, track.pan.load(),
             track.volumeAutomation.getPoints(), track.showAutomation, track.inputChannel.load(), track.folded,
             track.pitchCorrection.load(), track.pitchLimitToKey.load() };
}

void TracksComponent::setTrackState (int trackIndex, const TrackState& state)
{
    auto& track = audioTracks[trackIndex];
    track.id = state.id;
    track.name = state.name;
    track.volume = state.volume;
    track.muted = state.muted;
    track.soloed = state.soloed;
    track.effects.setAllKnobs (state.knobs);
    track.setRegions (state.regions);
    track.colour = state.colour;
    track.pan = state.pan;
    track.volumeAutomation.setPoints (state.volumeAutomation);
    track.showAutomation = state.showAutomation;
    track.inputChannel = state.inputChannel;
    track.folded = state.folded;
    track.pitchCorrection = state.pitchCorrection;
    track.pitchLimitToKey = state.pitchLimitToKey;

    // dontSendNotification: we're SHOWING the settings, not changing them.
    auto& header = audioHeaders[(size_t) trackIndex];
    header.setInputChannel (state.inputChannel);
    header.setTrack (state.name, emptyAudioTrackHint, state.colour);
    header.volumeSlider.setValue (state.volume, juce::dontSendNotification);
    header.muteButton.setToggleState (state.muted, juce::dontSendNotification);
    header.soloButton.setToggleState (state.soloed, juce::dontSendNotification);
    header.automationButton.setToggleState (state.showAutomation, juce::dontSendNotification);
    header.setFolded (state.folded);
}

void TracksComponent::setAllTracks (const std::vector<TrackState>& tracks)
{
    // Hide the tracks from the audio thread while they're rearranged, so it never
    // plays a track that's half moved. (At most one block of the tracks is skipped.)
    audioTracks.count = 0;

    const int numTracks = juce::jmin ((int) tracks.size(), (int) AudioTrackList::maxTracks);
    for (int i = 0; i < numTracks; ++i)
        setTrackState (i, tracks[(size_t) i]);
    for (int i = numTracks; i < AudioTrackList::maxTracks; ++i)
        audioTracks[i].setRegions ({}); // an unused slot stays silent

    audioTracks.count = numTracks;

    if (onTracksRearranged)
        onTracksRearranged();
}

void TracksComponent::setRecordTrack (int trackIndex)
{
    if (transport.isRecording)
        return; // can't switch tracks in the middle of a recording

    recordTrackIndex = trackIndex;
    if (TrackLayout::isInstrumentTrack (trackIndex))
        liveInstrumentIndex = TrackLayout::instrumentIndex (trackIndex); // your keyboard now plays this track

    for (int i = 0; i < InstrumentTrackList::maxTracks; ++i)
        instrumentHeaders[(size_t) i].setRecordTarget (TrackLayout::instrumentTrack (i) == recordTrackIndex);
    for (int i = 0; i < AudioTrackList::maxTracks; ++i)
        audioHeaders[(size_t) i].setRecordTarget (i == recordTrackIndex);

    repaint();
}

void TracksComponent::refreshTrackHeaders()
{
    syncRowOrder(); // (tracks may have come or gone)

    for (int i = 0; i < AudioTrackList::maxTracks; ++i)
        audioHeaders[(size_t) i].setVisible (i < audioTracks.size());
    for (int i = 0; i < InstrumentTrackList::maxTracks; ++i)
        instrumentHeaders[(size_t) i].setVisible (i < instrumentTracks.size());

    // If the record track was removed (by undo), pick the last track of that kind instead.
    if (recordTrackIndex >= audioTracks.size())
        setRecordTrack (audioTracks.size() - 1);
    else if (TrackLayout::isInstrumentTrack (recordTrackIndex)
              && TrackLayout::instrumentIndex (recordTrackIndex) >= instrumentTracks.size())
        setRecordTrack (TrackLayout::instrumentTrack (instrumentTracks.size() - 1));

    liveInstrumentIndex = juce::jlimit (0, juce::jmax (0, instrumentTracks.size() - 1), liveInstrumentIndex);
    newTrackButton.setEnabled (audioTracks.size() < AudioTrackList::maxTracks
                               || instrumentTracks.size() < InstrumentTrackList::maxTracks);
    updateLayout();
}

//==============================================================================
// Songs

std::vector<SongState::Track> TracksComponent::getSongTracks() const
{
    std::vector<SongState::Track> tracks;

    for (int i = 0; i < audioTracks.size(); ++i)
    {
        const auto state = getTrackState (i);
        tracks.push_back ({ state.name, state.volume, state.regions, state.knobs, state.muted, state.soloed, state.colour, state.pan, state.volumeAutomation, state.inputChannel, state.folded, state.pitchCorrection, state.pitchLimitToKey });
    }

    return tracks;
}

std::vector<SongState::InstrumentTrack> TracksComponent::getSongInstrumentTracks() const
{
    std::vector<SongState::InstrumentTrack> tracks;

    for (int i = 0; i < instrumentTracks.size(); ++i)
    {
        const auto state = getInstrumentState (i);
        tracks.push_back ({ state.name, state.volume, state.instrument, state.regions, state.knobs, state.muted, state.soloed, state.colour, state.pan, state.volumeAutomation, state.drummer, state.folded });
    }

    return tracks;
}

void TracksComponent::setSongTracks (const SongState& song)
{
    nextTrackId = 1;

    std::vector<InstrumentState> instruments;
    for (const auto& loaded : song.instrumentTracks)
        instruments.push_back ({ nextTrackId++, loaded.name, loaded.volume, loaded.muted, loaded.soloed,
                                 loaded.smartControls, loaded.instrument, loaded.regions, loaded.colour, loaded.pan,
                                 loaded.volumeAutomation, false /* its line starts hidden, but it plays */, loaded.drummer, loaded.folded });
    setAllInstrumentTracks (instruments);

    std::vector<TrackState> tracks;
    for (const auto& loaded : song.tracks)
        tracks.push_back ({ nextTrackId++, loaded.name, loaded.volume, loaded.muted, loaded.soloed,
                            loaded.smartControls, loaded.regions, loaded.colour, loaded.pan,
                            loaded.volumeAutomation, false /* its line starts hidden, but it plays */, loaded.inputChannel, loaded.folded,
                            loaded.pitchCorrection, loaded.pitchLimitToKey });

    if (tracks.empty()) // (a song always has at least one audio track)
        tracks.push_back ({ nextTrackId++, "Audio 1" });

    setAllTracks (tracks);

    // The track order (older songs don't have one: instrument tracks first, then audio).
    rowOrder.clear();
    for (const int track : song.trackOrder)
    {
        if (TrackLayout::isInstrumentTrack (track) ? TrackLayout::instrumentIndex (track) < instrumentTracks.size()
                                                   : track < audioTracks.size())
            rowOrder.push_back (getIdOf (track));
    }

    sections = song.sections;

    // A different song: the old undo history doesn't apply to it any more.
    undoStack.clear();
    redoStack.clear();
    selectOnly (0);
    liveInstrumentIndex = 0;
    setRecordTrack (TrackLayout::instrumentTrack (0)); // start on the first instrument track
    refreshTrackHeaders();
}

//==============================================================================
// Dropping audio files

bool TracksComponent::isInterestedInFileDrag (const juce::StringArray& files)
{
    if (transport.isRecording)
        return false;

    for (const auto& path : files)
        if (AudioImport::canImport (juce::File (path)) || MidiImport::canImport (juce::File (path)))
            return true;

    return false;
}

bool TracksComponent::hasMidiFiles (const juce::StringArray& paths)
{
    for (const auto& path : paths)
        if (MidiImport::canImport (juce::File (path)))
            return true;
    return false;
}

std::optional<TracksComponent::DropTarget> TracksComponent::getMidiDropTarget (int x, int y) const
{
    if (x < TrackLayout::laneLeft)
        return std::nullopt;

    // On an instrument lane: that track. Anywhere else: new tracks at the bottom.
    const int index = getInstrumentTrackAt (y);
    const double beat = juce::jmax (0.0, view.snap (view.xToBeat ((float) (x - TrackLayout::laneLeft)), transport.getQuarterNotesPerClick()));
    return DropTarget { index >= 0 ? TrackLayout::instrumentTrack (index) : audioTracks.size(), beat };
}

std::optional<TracksComponent::DropTarget> TracksComponent::getDropTarget (int x, int y) const
{
    if (x < TrackLayout::laneLeft)
        return std::nullopt;

    // Which track? An audio lane, or anywhere below the last track = a new track.
    int track = getAudioTrackAt (y);
    if (track < 0 && y >= getLaneArea (getNumRows() - 1).getBottom())
        track = audioTracks.size();
    if (track < 0 || track >= AudioTrackList::maxTracks)
        return std::nullopt; // the Piano lane (MIDI only), or no room for another track

    // Snap to the nearest beat.
    const double beat = juce::jmax (0.0, view.snap (view.xToBeat ((float) (x - TrackLayout::laneLeft)), transport.getQuarterNotesPerClick()));
    return DropTarget { track, beat };
}

void TracksComponent::fileDragMove (const juce::StringArray& paths, int x, int y)
{
    const auto target = hasMidiFiles (paths) ? getMidiDropTarget (x, y) : getDropTarget (x, y);
    const bool changed = target.has_value() != dropHighlight.has_value()
                          || (target && (target->track != dropHighlight->track || target->beat != dropHighlight->beat));
    if (changed)
    {
        dropHighlight = target;
        repaint();
    }
}

void TracksComponent::fileDragExit (const juce::StringArray&)
{
    dropHighlight.reset();
    repaint();
}

void TracksComponent::filesDropped (const juce::StringArray& paths, int x, int y)
{
    const auto target = getDropTarget (x, y);
    const auto midiTarget = getMidiDropTarget (x, y);
    dropHighlight.reset();
    repaint();

    juce::Array<juce::File> files, midiFiles;
    for (const auto& path : paths)
    {
        if (MidiImport::canImport (juce::File (path)))
            midiFiles.add (juce::File (path));
        else if (AudioImport::canImport (juce::File (path)))
            files.add (juce::File (path));
    }

    if (midiTarget && ! midiFiles.isEmpty() && onMidiFilesDropped)
        onMidiFilesDropped (midiFiles, TrackLayout::isInstrumentTrack (midiTarget->track) ? TrackLayout::instrumentIndex (midiTarget->track) : -1,
                            midiTarget->beat);

    // Audio dropped on an instrument lane (with MIDI files) goes on a new audio track.
    if (! files.isEmpty() && onFilesDropped)
    {
        if (target)
            onFilesDropped (files, target->track, target->beat);
        else if (midiTarget)
            onFilesDropped (files, audioTracks.size(), midiTarget->beat);
    }
}

bool TracksComponent::hasAnyRegions() const
{
    for (int track = 0; track < audioTracks.size(); ++track)
        if (! audioTracks[track].getRegions().empty())
            return true;
    for (int index = 0; index < instrumentTracks.size(); ++index)
        if (! instrumentTracks[index].midi.getRegions().empty())
            return true;
    return false;
}

int TracksComponent::addImportedMidiParts (const std::vector<MidiImport::Part>& parts, int instrumentIndex, double startBeat)
{
    if (parts.empty() || transport.isRecording)
        return 0;

    saveUndoState(); // one Ctrl+Z takes the whole drop back off (and the tracks it added)

    // A region ends at the end of a bar, so it's easy to copy and loop.
    const double beatsPerBar = transport.getQuarterNotesPerBar();
    const auto makeRegion = [beatsPerBar, startBeat] (const MidiImport::Part& part)
    {
        MidiRegion region;
        region.name = part.name;
        region.notes = std::make_shared<const MidiNotes> (part.notes);
        region.startBeat = startBeat;
        region.contentOffset = 0.0;
        region.length = juce::jmax (beatsPerBar, std::ceil (part.endBeat / beatsPerBar - 1.0e-6) * beatsPerBar);
        return region;
    };

    // Dropped on a track: the first part of the same kind goes there (a drum part
    // on a drum track, a keyboard part on a keyboard track).
    bool usedDropTrack = instrumentIndex < 0 || instrumentIndex >= instrumentTracks.size();
    const bool dropTrackIsDrums = ! usedDropTrack && isDrumTrack (instrumentIndex);
    int lastTrack = -1, notPlaced = 0;

    for (const auto& part : parts)
    {
        if (! usedDropTrack && part.isDrums == dropTrackIsDrums)
        {
            instrumentTracks[instrumentIndex].midi.addRegionOnTop (makeRegion (part));
            usedDropTrack = true;
            lastTrack = instrumentIndex;
            continue;
        }

        const int index = instrumentTracks.size();
        addInstrumentTrack();
        if (index >= instrumentTracks.size())
        {
            ++notPlaced; // (no room for another track)
            continue;
        }

        if (part.isDrums)
        {
            instrumentTracks[index].name = makeUniqueInstrumentName (part.name.isNotEmpty() ? part.name : "Drums");
            chooseInstrument (index, InstrumentTrack::getAcousticKitFile().existsAsFile() ? InstrumentTrack::builtInAcousticKit
                                                                                          : InstrumentTrack::builtInDrums, false);
        }
        else
        {
            auto choice = getDefaultKeyboardInstrument ? getDefaultKeyboardInstrument() : juce::String();
            if (InstrumentTrack::isDrumKit (choice))
                choice = {};
            instrumentTracks[index].name = makeUniqueInstrumentName (part.name.isNotEmpty() ? part.name : "Keys");
            chooseInstrument (index, choice, false);
        }
        instrumentTracks[index].midi.addRegionOnTop (makeRegion (part));
        lastTrack = index;
    }

    if (lastTrack >= 0)
        setRecordTrack (TrackLayout::instrumentTrack (lastTrack));
    refreshTrackHeaders();
    repaint();
    return notPlaced;
}

void TracksComponent::addImportedClips (const std::vector<std::pair<juce::String, std::shared_ptr<const AudioClip>>>& clips,
                                        int trackIndex, double startBeat)
{
    if (clips.empty() || transport.isRecording)
        return;

    saveUndoState(); // one Ctrl+Z takes the whole drop back off (and any tracks it added)

    int track = juce::jmax (0, trackIndex);
    for (const auto& [name, clip] : clips)
    {
        while (track >= audioTracks.size() && audioTracks.size() < AudioTrackList::maxTracks)
            addAudioTrack();
        if (track >= audioTracks.size())
            break; // every track is full

        AudioRegion region;
        region.name = name;
        region.clip = clip;
        region.startBeat = startBeat;
        region.length = clip->getLength();
        audioTracks[track].addRegionOnTop (region, transport.bpm);
        ++track;
    }

    setRecordTrack (juce::jmax (0, trackIndex) < audioTracks.size() ? juce::jmax (0, trackIndex) : 0);
    repaint();
}

//==============================================================================
// Song sections (the sums are in SongSections.h)

void TracksComponent::rearrangeSong (const SongSections::Pieces& wanted)
{
    const auto pieces = SongSections::trimShortTail (wanted, sections, getMusicEnd(), transport.getQuarterNotesPerBar());
    saveUndoState();
    for (int index = 0; index < instrumentTracks.size(); ++index)
    {
        auto& track = instrumentTracks[index];
        track.midi.setRegions (SongSections::rearrange (track.midi.getRegions(), pieces,
            [] (const MidiRegion& region, const SongSections::Piece& piece) { return SongSections::getPart (region, piece); }));
        track.volumeAutomation.setPoints (SongSections::rearrange (track.volumeAutomation.getPoints(), pieces));
    }
    for (int index = 0; index < audioTracks.size(); ++index)
    {
        auto& track = audioTracks[index];
        track.setRegions (SongSections::rearrange (track.getRegions(), pieces,
            [this] (const AudioRegion& region, const SongSections::Piece& piece)
            {
                return SongSections::getPart (region, piece, transport.getSamplesPerBeat (region.clip->sampleRate));
            }));
        track.volumeAutomation.setPoints (SongSections::rearrange (track.volumeAutomation.getPoints(), pieces));
    }
    sections = SongSections::rearrange (sections, pieces);
    notifySongChanged();
    repaint();
}

void TracksComponent::addSection (const juce::String& name, double start, double length)
{
    if (transport.isRecording || length <= 0.0)
        return;
    saveUndoState();
    SongSection section;
    section.name = SongSections::makeName (name, sections);
    section.start = start;
    section.length = length;
    const int id = section.id;
    sections.push_back (std::move (section));
    SongSections::sort (sections);
    notifySongChanged();
    selectSection (id);
}

void TracksComponent::renameSection (int id, const juce::String& name)
{
    for (auto& section : sections)
        if (section.id == id && section.name != name && name.isNotEmpty())
        {
            saveUndoState();
            section.name = name;
            notifySongChanged();
        }
}

void TracksComponent::removeSectionLabel (int id)
{
    if (SongSections::find (sections, id) == nullptr)
        return;
    saveUndoState();
    std::erase_if (sections, [id] (const SongSection& s) { return s.id == id; });
    notifySongChanged();
    selectSection (0);
}

void TracksComponent::deleteSection (int id)
{
    const auto* found = SongSections::find (sections, id);
    if (found == nullptr || transport.isRecording)
        return;
    rearrangeSong (SongSections::remove (found->start, found->getEnd()));
    selectSection (0);
}

void TracksComponent::moveSection (int id, double target)
{
    const auto* found = SongSections::find (sections, id);
    if (found == nullptr || transport.isRecording || (target >= found->start && target <= found->getEnd()))
        return;
    rearrangeSong (SongSections::move (found->start, found->getEnd(), target));
    selectSection (id);
}

void TracksComponent::copySection (int id, bool toEndOfSong)
{
    const auto* found = SongSections::find (sections, id);
    if (found == nullptr || transport.isRecording)
        return;
    const double target = toEndOfSong ? SongSections::getSongEnd (sections, getMusicEnd(), transport.getQuarterNotesPerBar()) : found->getEnd();
    rearrangeSong (SongSections::copyTo (found->start, found->getEnd(), target));
    if (const auto* copy = SongSections::findAt (sections, target + SongSections::tiny))
        selectSection (copy->id);
}

void TracksComponent::setSections (SongSections::List newSections, bool saveUndo)
{
    if (saveUndo)
        saveUndoState();
    sections = std::move (newSections);
    notifySongChanged();
    repaint();
}

void TracksComponent::selectSection (int id)
{
    selectOnly (0);
    selectedSectionId = id;
    repaint();
}

void TracksComponent::setSectionDrag (bool isDraggingNow, std::optional<double> dropTarget)
{
    isDraggingSection = isDraggingNow;
    if (sectionDropTarget != dropTarget)
    {
        sectionDropTarget = dropTarget;
        repaint();
    }
}

//==============================================================================
// Undo / redo
//
// Before each change we save a snapshot of all the tracks onto the "undo stack".
// Undo puts the current state on the "redo stack" and restores the latest
// snapshot. Redo does the opposite. Making a NEW change clears the redo stack
// (you can't redo something after you've gone a different way).

TracksComponent::Snapshot TracksComponent::takeSnapshot() const
{
    Snapshot snapshot;
    for (int track = 0; track < audioTracks.size(); ++track)
        snapshot.tracks.push_back (getTrackState (track));

    for (int index = 0; index < instrumentTracks.size(); ++index)
        snapshot.instruments.push_back (getInstrumentState (index));

    snapshot.rowOrder = rowOrder;
    snapshot.sections = sections;
    return snapshot;
}

void TracksComponent::restoreSnapshot (const Snapshot& snapshot)
{
    // Undo is for EDITS: regions, volume automation, and adding or deleting tracks. Knobs, volume,
    // mute and solo aren't undo steps, so a track that still exists keeps its
    // current settings. Only a track that comes BACK (undoing a delete) gets the
    // settings it had in the snapshot.
    const auto current = takeSnapshot();
    const auto keepCurrentSettings = [] (auto& tracks, const auto& currentTracks)
    {
        for (auto& track : tracks)
            for (const auto& now : currentTracks)
                if (now.id == track.id)
                {
                    auto regions = std::move (track.regions);
                    auto curve = std::move (track.volumeAutomation);
                    track = now;
                    track.regions = std::move (regions);
                    track.volumeAutomation = std::move (curve);
                }
    };

    auto tracks = snapshot.tracks;
    keepCurrentSettings (tracks, current.tracks);
    setAllTracks (tracks);

    auto instruments = snapshot.instruments;
    keepCurrentSettings (instruments, current.instruments);
    setAllInstrumentTracks (instruments);

    rowOrder = snapshot.rowOrder; // (refreshTrackHeaders tidies it up)
    sections = snapshot.sections;
    selectOnly (0);
    refreshTrackHeaders();
    repaint();
}

void TracksComponent::saveUndoState()
{
    pushUndoSnapshot (takeSnapshot());
}

void TracksComponent::pushUndoSnapshot (Snapshot snapshot)
{
    undoStack.push_back (std::move (snapshot));
    redoStack.clear();

    if (undoStack.size() > maxUndoSteps)
        undoStack.erase (undoStack.begin()); // forget the oldest step

    notifySongChanged(); // every edit saves an undo step first, so this catches them all
}

void TracksComponent::undo()
{
    if (transport.isRecording || undoStack.empty())
        return;

    redoStack.push_back (takeSnapshot());
    restoreSnapshot (undoStack.back());
    notifySongChanged();
    undoStack.pop_back();
}

void TracksComponent::redo()
{
    if (transport.isRecording || redoStack.empty())
        return;

    undoStack.push_back (takeSnapshot());
    restoreSnapshot (redoStack.back());
    notifySongChanged();
    redoStack.pop_back();
}

int TracksComponent::getRequiredHeight() const
{
    // All the rows, plus room for the "+ Track" buttons underneath.
    return getRowTop (getNumRows()) + 40;
}

void TracksComponent::updateLayout()
{
    setSize (getWidth(), getRequiredHeight()); // the Viewport scrolls if this is taller than the window
    resized();
}

void TracksComponent::resized()
{
    const auto headerFor = [this] (int row)
    {
        return juce::Rectangle<int> (0, getRowTop (row), TrackLayout::headerWidth, getRowHeight (row));
    };

    for (int i = 0; i < instrumentTracks.size(); ++i)
        instrumentHeaders[(size_t) i].setBounds (headerFor (getRowOf (TrackLayout::instrumentTrack (i))));

    for (int i = 0; i < audioTracks.size(); ++i)
        audioHeaders[(size_t) i].setBounds (headerFor (getRowOf (i)));

    const int buttonsTop = getRowTop (getNumRows());
    newTrackButton.setBounds (0, buttonsTop, TrackLayout::headerWidth, 32);
}

//==============================================================================
// Geometry

juce::Rectangle<int> TracksComponent::getLaneArea (int row) const
{
    return { TrackLayout::laneLeft, getRowTop (row),
             getWidth() - TrackLayout::laneLeft, getRowHeight (row) };
}

//==============================================================================
// Folding: a folded track is half height (click the arrow next to its name).

bool TracksComponent::isFolded (int track) const
{
    return TrackLayout::isInstrumentTrack (track) ? instrumentTracks[TrackLayout::instrumentIndex (track)].folded
                                                  : audioTracks[track].folded;
}

int TracksComponent::getRowHeight (int row) const
{
    return isFolded (getTrackOnRow (row)) ? TrackLayout::foldedHeight : TrackLayout::trackHeight;
}

juce::Rectangle<int> TracksComponent::getTrackRowBounds (int track) const
{
    const int row = getRowOf (track);
    return { 0, getRowTop (row), getWidth(), getRowHeight (row) };
}

int TracksComponent::getRowTop (int row) const
{
    // Each row's height, plus the gap, for every row above it.
    int top = 0;
    for (int above = 0; above < row && above < getNumRows(); ++above)
        top += getRowHeight (above) + TrackLayout::trackGap;
    return top;
}

void TracksComponent::setFolded (int track, bool shouldBeFolded)
{
    if (isFolded (track) == shouldBeFolded)
        return;

    // (Not an undo step: like mute or the volume, it's how you're viewing the song.)
    if (TrackLayout::isInstrumentTrack (track))
    {
        const int index = TrackLayout::instrumentIndex (track);
        instrumentTracks[index].folded = shouldBeFolded;
        instrumentHeaders[(size_t) index].setFolded (shouldBeFolded);
    }
    else
    {
        audioTracks[track].folded = shouldBeFolded;
        audioHeaders[(size_t) track].setFolded (shouldBeFolded);
    }

    updateLayout();
    repaint();
    notifySongChanged(); // (saved with the song)
}

// (The track being recorded always stays open, so you can see the take: it doesn't count.)
bool TracksComponent::areAllTracksFolded() const
{
    for (int row = 0; row < getNumRows(); ++row)
        if (const int track = getTrackOnRow (row); ! isFolded (track) && ! (transport.isRecording && track == recordTrackIndex))
            return false;
    return true;
}

void TracksComponent::setAllTracksFolded (bool shouldBeFolded)
{
    for (int row = 0; row < getNumRows(); ++row)
        if (const int track = getTrackOnRow (row); ! (transport.isRecording && track == recordTrackIndex))
            setFolded (track, shouldBeFolded);
}

int TracksComponent::getRowOf (int track) const
{
    const int id = getIdOf (track);
    for (size_t row = 0; row < rowOrder.size(); ++row)
        if (rowOrder[row] == id)
            return (int) row;

    // Not in the order yet (a brand-new track, a moment before syncRowOrder): at the bottom.
    return (int) rowOrder.size();
}

//==============================================================================
// Track order: which track is on which row. You can drag a track up or down by
// its header; its recordings, instrument and settings all go with it.

int TracksComponent::getIdOf (int track) const
{
    return TrackLayout::isInstrumentTrack (track) ? instrumentTracks[TrackLayout::instrumentIndex (track)].id
                                                  : audioTracks[track].id;
}

int TracksComponent::getTrackWithId (int id) const
{
    for (int index = 0; index < instrumentTracks.size(); ++index)
        if (instrumentTracks[index].id == id)
            return TrackLayout::instrumentTrack (index);
    for (int track = 0; track < audioTracks.size(); ++track)
        if (audioTracks[track].id == id)
            return track;
    return noTrack;
}

void TracksComponent::syncRowOrder()
{
    // Keep the tracks that still exist, in their order; new tracks go at the bottom.
    std::vector<int> order;
    const auto add = [&order] (int id)
    {
        if (std::find (order.begin(), order.end(), id) == order.end())
            order.push_back (id);
    };

    for (const int id : rowOrder)
        if (getTrackWithId (id) != noTrack)
            add (id);
    for (int index = 0; index < instrumentTracks.size(); ++index)
        add (instrumentTracks[index].id);
    for (int track = 0; track < audioTracks.size(); ++track)
        add (audioTracks[track].id);

    rowOrder = std::move (order);
}

std::vector<int> TracksComponent::getTrackOrder() const
{
    std::vector<int> order;
    for (const int id : rowOrder)
        if (const int track = getTrackWithId (id); track != noTrack)
            order.push_back (track);
    return order;
}

void TracksComponent::dragTrackHeader (int track, const juce::MouseEvent& event)
{
    if (transport.isRecording)
        return;

    // Only once the mouse has really moved (so a plain click just selects the track).
    if (! movingTrack.has_value())
    {
        if (event.getDistanceFromDragStart() < 6)
            return;
        movingTrack = track;
        beginDragAutoRepeat (50); // (keeps scrolling while you hold it near the top or bottom)
    }

    // Which gap between the rows is the mouse nearest? 0 = above the first track,
    // getNumRows() = below the last one.
    const auto position = event.getEventRelativeTo (this).position;
    // (Rows can be different heights: folded tracks are half height.)
    moveToGap = 0;
    for (int gap = 1; gap <= getNumRows(); ++gap)
        if (std::abs (position.y - (float) getRowTop (gap)) < std::abs (position.y - (float) getRowTop (moveToGap)))
            moveToGap = gap;

    // Near the top or bottom of the view? Scroll, so you can move a track a long way.
    if (auto* viewport = findParentComponentOfClass<juce::Viewport>())
    {
        const auto inViewport = viewport->getLocalPoint (this, position).toInt();
        viewport->autoScroll (inViewport.x, inViewport.y, 40, 12);
    }

    event.eventComponent->setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    repaint();
}

void TracksComponent::endTrackHeaderDrag (const juce::MouseEvent& event)
{
    event.eventComponent->setMouseCursor (juce::MouseCursor::NormalCursor);
    if (! movingTrack.has_value())
        return;

    const int from = getRowOf (*movingTrack);
    int to = moveToGap;
    movingTrack.reset();
    moveToGap = -1;

    if (from < (int) rowOrder.size() && to != from && to != from + 1) // (dropping it where it was does nothing)
    {
        saveUndoState(); // Ctrl+Z puts it back

        const int id = rowOrder[(size_t) from];
        rowOrder.erase (rowOrder.begin() + from);
        if (to > from)
            --to; // (everything below moved up one when we took it out)
        rowOrder.insert (rowOrder.begin() + to, id);
        updateLayout(); // the headers move to their new rows

        if (onTracksRearranged)
            onTracksRearranged();
    }

    repaint();
}

void TracksComponent::paintOverChildren (juce::Graphics& g)
{
    // The selected section: its whole column lights up, on every track.
    const float lanesBottom = (float) (getRowTop (getNumRows()) - TrackLayout::trackGap);
    if (const auto* section = SongSections::find (sections, selectedSectionId))
    {
        const auto column = juce::Rectangle<float>::leftTopRightBottom (beatToX (section->start), 0.0f, beatToX (section->getEnd()), lanesBottom)
                                .getIntersection ({ (float) TrackLayout::laneLeft, 0.0f, (float) (getWidth() - TrackLayout::laneLeft), lanesBottom });
        if (! column.isEmpty())
        {
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.fillRect (column);
            g.setColour (juce::Colours::white.withAlpha (0.5f));
            g.drawRect (column, 1.0f);
        }
    }
    if (sectionDropTarget.has_value())
        if (const float x = beatToX (*sectionDropTarget); x >= (float) TrackLayout::laneLeft)
        {
            g.setColour (Theme::accent);
            g.fillRect (x - 1.5f, 0.0f, 3.0f, lanesBottom);
        }

    // The box you're selecting with.
    if (selectionBox && selectionBox->visible)
    {
        g.setColour (Theme::accent.withAlpha (0.2f));
        g.fillRect (selectionBox->area);
        g.setColour (Theme::accent.brighter (0.4f));
        g.drawRect (selectionBox->area, 1.0f);
    }

    if (! movingTrack.has_value() || moveToGap < 0)
        return;

    // The track you're moving is dimmed, and a line shows where it will go.
    const auto moving = getLaneArea (getRowOf (*movingTrack)).withLeft (0).toFloat();
    g.setColour (Theme::background.withAlpha (0.5f));
    g.fillRoundedRectangle (moving, 6.0f);

    const float y = juce::jmax (2.0f, (float) getRowTop (moveToGap) - TrackLayout::trackGap * 0.5f);
    g.setColour (Theme::accent);
    g.fillRoundedRectangle (0.0f, y - 1.5f, (float) getWidth(), 3.0f, 1.5f);
}

int TracksComponent::getInstrumentTrackAt (int y) const
{
    for (int index = 0; index < instrumentTracks.size(); ++index)
    {
        const auto lane = getLaneArea (getRowOf (TrackLayout::instrumentTrack (index)));
        if (y >= lane.getY() && y < lane.getBottom())
            return index;
    }

    return -1;
}

int TracksComponent::getAudioTrackAt (int y) const
{
    for (int track = 0; track < audioTracks.size(); ++track)
    {
        const auto lane = getLaneArea (getRowOf (track));
        if (y >= lane.getY() && y < lane.getBottom())
            return track;
    }

    return -1;
}

juce::Rectangle<float> TracksComponent::getRegionBounds (int track, const AudioRegion& region) const
{
    const auto lane = getLaneArea (getRowOf (track));
    const double samplesPerBeat = transport.getSamplesPerBeat (region.clip->sampleRate);
    const float left = beatToX (region.startBeat);
    const float right = beatToX (region.getEndBeat (samplesPerBeat));

    return { left, (float) lane.getY() + 4.0f, right - left, (float) lane.getHeight() - 8.0f };
}

juce::Rectangle<float> TracksComponent::getMidiRegionBounds (int index, const MidiRegion& region) const
{
    const auto lane = getLaneArea (getRowOf (TrackLayout::instrumentTrack (index)));
    const float left = beatToX (region.startBeat);
    const float right = beatToX (region.getEndBeat());

    return { left, (float) lane.getY() + 4.0f, right - left, (float) lane.getHeight() - 8.0f };
}

std::optional<TracksComponent::MidiRegionHit> TracksComponent::findMidiRegionAt (juce::Point<int> position) const
{
    const int index = getInstrumentTrackAt (position.y);
    if (index < 0)
        return std::nullopt;

    const auto regions = instrumentTracks[index].midi.getRegions();

    for (auto it = regions.rbegin(); it != regions.rend(); ++it)
        if (getMidiRegionBounds (index, *it).contains (position.toFloat()))
            return MidiRegionHit { index, *it };

    return std::nullopt;
}

std::optional<TracksComponent::MidiRegionHit> TracksComponent::findSelectedMidiRegion() const
{
    for (int index = 0; index < instrumentTracks.size(); ++index)
        for (const auto& region : instrumentTracks[index].midi.getRegions())
            if (region.id == selectedRegionId)
                return MidiRegionHit { index, region };

    return std::nullopt;
}

std::optional<TracksComponent::RegionHit> TracksComponent::findRegionAt (juce::Point<int> position) const
{
    const int track = getAudioTrackAt (position.y);
    if (track < 0)
        return std::nullopt;

    const auto regions = audioTracks[track].getRegions();

    // Search backwards: regions drawn last are on top, so they win.
    for (auto it = regions.rbegin(); it != regions.rend(); ++it)
        if (getRegionBounds (track, *it).contains (position.toFloat()))
            return RegionHit { track, *it };

    return std::nullopt; // "no region here"
}

TracksComponent::DragMode TracksComponent::getDragModeAt (juce::Rectangle<float> box, juce::Point<int> position) const
{
    // Grabbing within a few pixels of an edge trims; anywhere else in the box moves.
    // (On tiny regions the edge zones shrink, so there's always some middle left to grab.)
    const float edgeZone = juce::jmin (6.0f, box.getWidth() / 4.0f);
    const auto x = (float) position.x;

    // The top-right corner (like GarageBand): drag it to loop the region.
    if (x > box.getRight() - juce::jmax (edgeZone, 10.0f) && (float) position.y < box.getY() + 14.0f)
        return DragMode::loop;

    if (x < box.getX() + edgeZone)     return DragMode::trimStart;
    if (x > box.getRight() - edgeZone) return DragMode::trimEnd;
    return DragMode::move;
}

//==============================================================================
// Drawing

void TracksComponent::paint (juce::Graphics& g)
{
    const double beatsPerBar = transport.getQuarterNotesPerBar();
    const int numRows = getNumRows();

    // Nothing in the lanes may spill left over the track headers when you scroll.
    g.reduceClipRegion (getLocalBounds().withTrimmedLeft (TrackLayout::laneLeft));

    // Lane backgrounds, with faint bar lines so you can see where bars fall.
    for (int row = 0; row < numRows; ++row)
    {
        const auto lane = getLaneArea (row);
        g.setColour (laneColour);
        g.fillRoundedRectangle (lane.toFloat(), 6.0f);

        // Fainter lines for the snap grid (beats, and finer as you zoom in).
        const double beatsPerClick = transport.getQuarterNotesPerClick();
        const double grid = view.gridBeats (beatsPerClick);
        if (view.beatsToWidth (grid) >= 12.0f)
        {
            for (double beat = std::ceil (juce::jmax (0.0, view.scrollBeat) / grid) * grid;
                 beatToX (beat) < (float) lane.getRight(); beat += grid)
            {
                const bool onBeat = std::abs (beat / beatsPerClick - std::round (beat / beatsPerClick)) < 1.0e-6;
                g.setColour (gridColour.withMultipliedAlpha (onBeat ? 0.6f : 0.3f));
                g.fillRect (beatToX (beat), (float) lane.getY() + 6.0f, 1.0f, (float) lane.getHeight() - 12.0f);
            }
        }

        g.setColour (gridColour);
        for (int bar = juce::jmax (1, (int) view.firstVisibleBar (beatsPerBar)); beatToX (bar * beatsPerBar) < (float) lane.getRight(); ++bar)
            g.fillRect (beatToX (bar * beatsPerBar), (float) lane.getY(), 1.0f, (float) lane.getHeight());
    }

    // Instrument tracks: their regions.
    for (int index = 0; index < instrumentTracks.size(); ++index)
    {
        const auto regions = instrumentTracks[index].midi.getRegions();

        if (regions.empty() && ! midiRecorder.isRecording())
        {
            g.setColour (Theme::textMuted);
            g.setFont (juce::FontOptions (Theme::textLabel));
            g.drawText (recordTrackIndex == TrackLayout::instrumentTrack (index) ? "Press R to record your keyboard here"
                        : index == liveInstrumentIndex ? "Your keyboard plays this track  -  click here to record it"
                                                       : "Click here to play this track with your keyboard",
                        getLaneArea (getRowOf (TrackLayout::instrumentTrack (index))).reduced (12, 0), juce::Justification::centredLeft);
        }

        for (const auto& region : regions)
            drawMidiRegion (g, index, region);
    }

    if (midiRecorder.isRecording())
        drawMidiRecording (g);

    // Audio tracks: their regions.
    for (int track = 0; track < audioTracks.size(); ++track)
    {
        const auto regions = audioTracks[track].getRegions();

        if (regions.empty() && track == recordTrackIndex && ! recorder.isRecording())
        {
            g.setColour (Theme::textMuted);
            g.setFont (juce::FontOptions (Theme::textLabel));
            g.drawText ("Click the ruler to pick a start bar, then press R to record",
                        getLaneArea (getRowOf (track)).reduced (12, 0), juce::Justification::centredLeft);
        }

        for (const auto& region : regions)
            drawAudioRegion (g, track, region);
    }

    // The take being recorded, drawn on top.
    if (recorder.isRecording())
        drawRecordingRegion (g);

    // Loop-dragging: outlines where the repeats will go.
    if (loopEndBeat)
    {
        const auto lane = getLaneArea (getRowOf (draggingTrack)).toFloat().reduced (0.0f, 4.0f);
        const double length = getDraggedRegionLengthInBeats();
        const auto colour = TrackLayout::isInstrumentTrack (draggingTrack) ? midiTrackColour : audioTrackColour;

        for (double start = getDraggedRegionEndBeat(); start < *loopEndBeat - 1.0e-6 && length > 0.0; start += length)
        {
            const float left = beatToX (start), right = beatToX (juce::jmin (start + length, *loopEndBeat));
            const auto box = juce::Rectangle<float> (left, lane.getY(), right - left, lane.getHeight()).reduced (1.0f, 0.0f);
            g.setColour (colour.withAlpha (0.15f));
            g.fillRoundedRectangle (box, 6.0f);
            g.setColour (colour.withAlpha (0.8f));
            g.drawRoundedRectangle (box, 6.0f, 1.5f);
        }
    }

    // Dragging files over the tracks: show where they'd land.
    if (dropHighlight)
    {
        const auto lane = getLaneArea (getRowOf (dropHighlight->track)).toFloat();
        g.setColour (audioTrackColour.withAlpha (0.25f));
        g.fillRect (lane.withLeft (beatToX (dropHighlight->beat)));
        g.setColour (audioTrackColour);
        g.drawRect (lane, 2.0f);
        g.fillRect (juce::Rectangle<float> (beatToX (dropHighlight->beat) - 1.0f, lane.getY(), 3.0f, lane.getHeight()));

        if (! TrackLayout::isInstrumentTrack (dropHighlight->track) && dropHighlight->track >= audioTracks.size())
        {
            g.setFont (juce::FontOptions (Theme::textControl));
            g.drawText ("Drop here for a new track", lane.reduced (12.0f, 0.0f).withLeft (beatToX (dropHighlight->beat) + 12.0f),
                        juce::Justification::centredLeft);
        }
    }

    // Muted tracks (or ones silenced by another track's Solo) fade back.
    for (int row = 0; row < numRows; ++row)
        if (isSilenced (getTrackOnRow (row)))
        {
            g.setColour (Theme::background.withAlpha (0.55f));
            g.fillRoundedRectangle (getLaneArea (row).toFloat(), 6.0f);
        }

    // Automation curves, on top of the regions of tracks that show them.
    for (int index = 0; index < instrumentTracks.size(); ++index)
        if (instrumentTracks[index].showAutomation)
            drawAutomation (g, TrackLayout::instrumentTrack (index));
    for (int track = 0; track < audioTracks.size(); ++track)
        if (audioTracks[track].showAutomation)
            drawAutomation (g, track);

    // The playhead: a white line through all the lanes.
    const float playheadX = beatToX (transport.currentPosition.load());
    if (playheadX >= (float) TrackLayout::laneLeft && playheadX <= (float) getWidth())
    {
        g.setColour (juce::Colours::white);
        g.fillRect (playheadX - 0.75f, 0.0f, 1.5f, (float) (getRowTop (numRows) - TrackLayout::trackGap));
    }
}

void TracksComponent::drawAudioRegion (juce::Graphics& g, int track, const AudioRegion& region)
{
    const double samplesPerBeat = transport.getSamplesPerBeat (region.clip->sampleRate);
    const auto box = getRegionBounds (track, region);
    const float left = box.getX();
    const float right = box.getRight();
    const bool selected = isSelected (region.id);

    // The box: a translucent fill with a solid outline, like GarageBand.
    // The selected region is brighter, with a white outline.
    const auto trackColour = audioTracks[track].colour; // (this track's colour)
    g.setColour (trackColour.withAlpha (selected ? 0.5f : 0.25f));
    g.fillRoundedRectangle (box, 5.0f);
    g.setColour (selected ? juce::Colours::white : trackColour);
    g.drawRoundedRectangle (box, 5.0f, selected ? 2.0f : 1.5f);

    g.setFont (juce::FontOptions (Theme::textCaption, juce::Font::bold));
    g.drawText (takeLabel (region), box.reduced (6.0f, 2.0f).withTrimmedLeft (box.getWidth() >= 40.0f ? 10.0f : 0.0f), // (room for the fade-in handle)
                juce::Justification::topLeft);

    // The waveform: one vertical line per pixel, as tall as the loudest sound there.
    g.setColour (trackColour.brighter (selected ? 0.4f : 0.0f));
    const double samplesPerPixel = samplesPerBeat / view.pixelsPerBeat;
    const float centreY = box.getCentreY() + 5.0f; // a bit lower, to leave room for the name
    const float maxHalfHeight = box.getHeight() * 0.38f;

    for (float x = juce::jmax ((float) TrackLayout::laneLeft, left); x < juce::jmin (right, (float) getWidth()); x += 1.0f)
    {
        const auto first = region.clipOffset + (juce::int64) ((x - left) * samplesPerPixel);
        const auto last  = region.clipOffset + (juce::int64) ((x + 1.0f - left) * samplesPerPixel);
        const float halfHeight = juce::jmax (0.5f, juce::jmin (1.0f, region.clip->getPeakBetween (first, last)) * maxHalfHeight);
        g.fillRect (x, centreY - halfHeight, 1.0f, halfHeight * 2.0f);
    }

    // Fades: the part above the fade line is shaded, like the volume "leaning" in or out.
    const float top = box.getY() + 1.0f, bottom = box.getBottom() - 1.0f;
    const auto drawFade = [&] (float silentX, float fullX)
    {
        juce::Path shade;
        shade.addTriangle (silentX, bottom, silentX, top, fullX, top);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillPath (shade);
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.drawLine (silentX, bottom, fullX, top, 1.5f);
    };
    if (region.getFadeIn() > 0)
        drawFade (left, left + view.beatsToWidth ((double) region.getFadeIn() / samplesPerBeat));
    if (region.getFadeOut() > 0)
        drawFade (right, right - view.beatsToWidth ((double) region.getFadeOut() / samplesPerBeat));

    // The fade handles, while the mouse is over the region (or it's selected).
    // Not while the track shows its automation: then clicks edit the curve instead.
    if ((region.id == hoveredAudioRegionId || selected) && ! isInGroup (region.id) && box.getWidth() >= 40.0f && ! audioTracks[track].showAutomation)
    {
        for (const bool fadeIn : { true, false })
        {
            const auto handle = getFadeHandle (track, region, fadeIn);
            g.setColour (juce::Colours::white);
            g.fillEllipse (handle.x - 4.0f, handle.y - 4.0f, 8.0f, 8.0f);
            g.setColour (trackColour.darker (0.3f));
            g.drawEllipse (handle.x - 4.0f, handle.y - 4.0f, 8.0f, 8.0f, 1.0f);
        }
    }
}

void TracksComponent::drawRecordingRegion (juce::Graphics& g)
{
    const auto lane = getLaneArea (getRowOf (recordTrackIndex));
    const double samplesPerBeat = transport.getSamplesPerBeat (recorder.getSampleRate());
    const double startBeat = transport.recordStartPosition.load();

    // Loop recording: show just the pass being recorded now (the earlier ones are
    // in there too; they become takes when you stop).
    const auto passStart = transport.loopRecording
        ? (juce::int64) std::llround (transport.loopPass * (transport.cycleEnd - transport.cycleStart) * samplesPerBeat)
        : (juce::int64) 0;
    const auto shownLength = juce::jmax ((juce::int64) 0, recorder.getLengthInSamples() - passStart);

    const float left = beatToX (startBeat);
    const float right = beatToX (startBeat + shownLength / samplesPerBeat);

    if (right <= left)
        return;

    const auto box = juce::Rectangle<float> (left, (float) lane.getY() + 4.0f, right - left, (float) lane.getHeight() - 8.0f);
    g.setColour (laneColour); // hide any older take underneath (it's about to be replaced there)
    g.fillRoundedRectangle (box, 5.0f);
    g.setColour (recordingColour.withAlpha (0.25f));
    g.fillRoundedRectangle (box, 5.0f);
    g.setColour (recordingColour);
    g.drawRoundedRectangle (box, 5.0f, 1.5f);

    const double samplesPerPixel = samplesPerBeat / view.pixelsPerBeat;
    const float maxHalfHeight = box.getHeight() * 0.4f;

    for (float x = left; x < juce::jmin (right, (float) getWidth()); x += 1.0f)
    {
        const auto first = passStart + (juce::int64) ((x - left) * samplesPerPixel);
        const auto last  = passStart + (juce::int64) ((x + 1.0f - left) * samplesPerPixel);
        const float halfHeight = juce::jmax (0.5f, juce::jmin (1.0f, recorder.getPeakBetween (first, last)) * maxHalfHeight);
        g.fillRect (x, box.getCentreY() - halfHeight, 1.0f, halfHeight * 2.0f);
    }
}

//==============================================================================
// Mouse

void TracksComponent::mouseDown (const juce::MouseEvent& event)
{
    if (transport.isRecording)
        return; // no editing in the middle of a recording

    if (groupMouseDown (event))
        return; // (Shift+click, or a click on one of several selected regions)

    if (! isOnRegionEdgeOverAutomation (event) && automationMouseDown (event))
        return; // (a lane showing automation: clicks edit the curve, not the regions)

    // Right-click a loop-recorded region: pick one of its takes.
    if (event.mods.isPopupMenu())
    {
        if (const auto midiHit = findMidiRegionAt (event.getPosition()))
        {
            // Right-click an instrument region: export it as MIDI, or pick a take.
            juce::PopupMenu menu;
            addRepeatItem (menu, TrackLayout::instrumentTrack (midiHit->index), midiHit->region, midiHit->region.getEndBeat());
            menu.addItem ("Export Region as MIDI...", [this, index = midiHit->index, region = midiHit->region]
            {
                if (onExportMidiRegion)
                    onExportMidiRegion (index, region);
            });

            if (midiHit->region.numTakes > 1)
            {
            menu.addSeparator();
            addTakeItems (menu, midiHit->region.numTakes, midiHit->region.currentTake, [this, index = midiHit->index, id = midiHit->region.id] (int take)
            {
                saveUndoState();
                auto regions = midiOf (index).getRegions();
                for (auto& r : regions)
                    if (r.id == id)
                        r.chooseTake (take);
                midiOf (index).setRegions (std::move (regions));
                notifySongChanged();
                repaint();
            });
            }
            menu.showMenuAsync (juce::PopupMenu::Options());
            return;
        }
        if (const auto hit = findRegionAt (event.getPosition()))
        {
            // Right-click an audio region: make it an instrument, or pick a take.
            juce::PopupMenu menu;
            addHarmonyItem (menu, hit->track, hit->region, view.xToBeat ((float) (event.x - TrackLayout::laneLeft)));
            menu.addSeparator();
            addRepeatItem (menu, hit->track, hit->region,
                           hit->region.getEndBeat (transport.getSamplesPerBeat (hit->region.clip->sampleRate)));
            menu.addItem ("Make Instrument (Sampler)", [this, region = hit->region] { makeInstrumentFromRegion (region); });

            if (hit->region.getNumTakes() > 1)
            {
                menu.addSeparator();
                addTakeItems (menu, hit->region.getNumTakes(), hit->region.currentTake, [this, track = hit->track, id = hit->region.id] (int take)
                {
                    saveUndoState();
                    auto regions = audioTracks[track].getRegions();
                    for (auto& r : regions)
                        if (r.id == id)
                            r.chooseTake (take);
                    audioTracks[track].setRegions (std::move (regions));
                    notifySongChanged();
                    repaint();
                });
            }
            menu.showMenuAsync (juce::PopupMenu::Options());
            return;
        }
    }

    if (const auto midiHit = findMidiRegionAt (event.getPosition()))
    {
        // Clicked an instrument region: select it, and get ready to move or trim it.
        selectOnly (midiHit->region.id);
        isDraggingRegion = true;
        draggingTrack = TrackLayout::instrumentTrack (midiHit->index);
        draggingRegionId = midiHit->region.id;
        dragMode = getDragModeAt (getMidiRegionBounds (midiHit->index, midiHit->region), event.getPosition());
        midiRegionBeforeDrag = midiHit->region;
        snapshotBeforeDrag = takeSnapshot(); // kept for undo, in case this click turns into a drag
        dragChangedSomething = false;
        setRecordTrack (draggingTrack);
    }
    else if (const auto hit = findRegionAt (event.getPosition()))
    {
        // Clicked an audio region: the same.
        selectOnly (hit->region.id);
        isDraggingRegion = true;
        draggingTrack = hit->track;
        draggingRegionId = hit->region.id;
        const auto fadeHandle = isAutomationShown (hit->track) ? std::nullopt // (they're hidden then)
                                                               : getFadeHandleAt (hit->track, hit->region, event.getPosition());
        dragMode = fadeHandle ? *fadeHandle : getDragModeAt (getRegionBounds (hit->track, hit->region), event.getPosition());
        regionBeforeDrag = hit->region;
        snapshotBeforeDrag = takeSnapshot();
        dragChangedSomething = false;
        setRecordTrack (hit->track);
    }
    else
    {
        // Clicked an empty spot: clear the selection. Clicking a lane also
        // makes that track the record track. A drag from here selects with a box.
        auto keep = selectedGroup;
        if (keep.empty() && selectedRegionId != 0)
            keep.insert (selectedRegionId);
        if (! event.mods.isShiftDown() && ! event.mods.isCtrlDown())
            keep.clear();

        if (keep.empty()) // (with Shift or Ctrl, what's selected stays selected)
            selectOnly (0);
        beginSelectionBox (event, std::move (keep));

        if (const int track = getAudioTrackAt (event.y); track >= 0)
            setRecordTrack (track);
        else if (const int index = getInstrumentTrackAt (event.y); index >= 0)
        {
            setRecordTrack (TrackLayout::instrumentTrack (index));

            // Right-click an empty spot on an instrument track: offer a new step pattern
            // there (one bar, starting at the bar you clicked in).
            if (event.mods.isPopupMenu() && event.x >= TrackLayout::laneLeft)
            {
                const double beatsPerBar = transport.getQuarterNotesPerBar();
                const double clickedBeat = juce::jmax (0.0, view.xToBeat ((float) (event.x - TrackLayout::laneLeft)));
                const double barStart = std::floor (clickedBeat / beatsPerBar) * beatsPerBar;

                juce::PopupMenu menu;
                menu.addItem ("New Step Pattern (bar " + juce::String ((int) (barStart / beatsPerBar) + 1) + ")", [this, index, barStart, beatsPerBar]
                {
                    MidiRegion pattern;
                    pattern.name = "Pattern";
                    pattern.notes = std::make_shared<const MidiNotes>();
                    pattern.startBeat = barStart;
                    pattern.length = beatsPerBar;

                    saveUndoState();
                    midiOf (index).addRegionOnTop (pattern);
                    selectOnly (pattern.id);
                    notifySongChanged();
                    repaint();

                    if (onStepPatternCreated)
                        onStepPatternCreated (midiOf (index), pattern.id, instrumentTracks[index].name);
                });
                menu.showMenuAsync (juce::PopupMenu::Options());
            }
        }
    }

    repaint();
}

void TracksComponent::mouseDrag (const juce::MouseEvent& event)
{
    if (isDraggingAutomation)
    {
        dragAutomationPoint (event);
        return;
    }

    if (selectionBox)
    {
        dragSelectionBox (event);
        return;
    }

    if (! isDraggingRegion)
        return;

    if (isDraggingGroup)
    {
        dragGroup (event);
        return;
    }

    if (dragMode == DragMode::loop)
    {
        // Don't change anything yet: just show where the repeats would go.
        const double dragBeats = event.getDistanceFromDragStartX() / view.pixelsPerBeat;
        double end = getDraggedRegionEndBeat() + dragBeats;
        if (! event.mods.isAltDown())
            end = view.snap (end, transport.getQuarterNotesPerClick());

        if (end > getDraggedRegionEndBeat() + 1.0e-6)
            loopEndBeat = end;
        else
            loopEndBeat.reset();

        repaint();
        return;
    }

    if (TrackLayout::isInstrumentTrack (draggingTrack))
        dragMidiRegion (event);
    else
        dragAudioRegion (event);
}

void TracksComponent::dragMidiRegion (const juce::MouseEvent& event)
{
    // The same three drags as audio (see dragAudioRegion), but simpler: MIDI
    // regions are measured in beats already, so there's no converting to samples.
    const auto& before = midiRegionBeforeDrag;
    constexpr double minimumLength = 1.0 / 8.0; // a 32nd note
    const bool snap = ! event.mods.isAltDown();
    const double dragBeats = event.getDistanceFromDragStartX() / view.pixelsPerBeat;
    const auto snapped = [&] (double beat) { return snap ? view.snap (beat, transport.getQuarterNotesPerClick()) : beat; };

    MidiRegion changed = before;

    if (dragMode == DragMode::move)
    {
        changed.startBeat = juce::jmax (0.0, snapped (before.startBeat + dragBeats));
    }
    else if (dragMode == DragMode::trimEnd)
    {
        // The right edge can go past the last note (you just get some empty space).
        changed.length = juce::jmax (minimumLength, snapped (before.getEndBeat() + dragBeats) - before.startBeat);
    }
    else if (dragMode == DragMode::trimStart)
    {
        // Move the left edge, keeping every note where it is in time.
        const double shift = juce::jlimit (-before.getFurthestLeft(), // not before bar 1
                                           before.length - minimumLength,
                                           snapped (before.startBeat + dragBeats) - before.startBeat);
        changed.moveLeftEdge (shift);
    }

    if (changed.startBeat != before.startBeat || changed.length != before.length)
        dragChangedSomething = true;

    auto& midi = midiOf (TrackLayout::instrumentIndex (draggingTrack));
    auto regions = midi.getRegions();
    for (auto& region : regions)
        if (region.id == draggingRegionId)
            region = changed;

    midi.setRegions (std::move (regions));
    repaint();
}

void TracksComponent::dragAudioRegion (const juce::MouseEvent& event)
{
    const auto& before = regionBeforeDrag;
    const double samplesPerBeat = transport.getSamplesPerBeat (before.clip->sampleRate);
    const auto minimumLength = (juce::int64) (samplesPerBeat / 8.0); // never shorter than a 32nd note
    const bool snap = ! event.mods.isAltDown();                       // hold Alt for fine adjustments

    // How far has the mouse moved since the click, in beats?
    const double dragBeats = event.getDistanceFromDragStartX() / view.pixelsPerBeat;

    AudioRegion changed = before;

    if (dragMode == DragMode::move)
    {
        double newStart = before.startBeat + dragBeats;
        if (snap)
            newStart = view.snap (newStart, transport.getQuarterNotesPerClick());

        changed.startBeat = juce::jmax (0.0, newStart); // can't go before bar 1
    }
    else if (dragMode == DragMode::trimEnd)
    {
        // Move the right edge: just change how much of the clip we play.
        double newEnd = before.getEndBeat (samplesPerBeat) + dragBeats;
        if (snap)
            newEnd = view.snap (newEnd, transport.getQuarterNotesPerClick());

        const auto newLength = (juce::int64) std::llround ((newEnd - before.startBeat) * samplesPerBeat);
        const auto longestAllowed = before.clip->getLength() - before.clipOffset; // can't go past the end of the recording
        changed.length = juce::jlimit (minimumLength, longestAllowed, newLength);
    }
    else if (dragMode == DragMode::trimStart)
    {
        // Move the left edge. The audio must stay where it is in time, so when the
        // start moves right by N samples, we also skip N more samples of the clip.
        double newStart = before.startBeat + dragBeats;
        if (snap)
            newStart = view.snap (newStart, transport.getQuarterNotesPerClick());

        auto shift = (juce::int64) std::llround ((newStart - before.startBeat) * samplesPerBeat);

        const auto mostLeft = -juce::jmin (before.clipOffset,                                          // not before the recording began
                                           (juce::int64) std::floor (before.startBeat * samplesPerBeat)); // and not before bar 1
        const auto mostRight = before.length - minimumLength;
        shift = juce::jlimit (mostLeft, mostRight, shift);

        changed.startBeat = before.startBeat + shift / samplesPerBeat;
        changed.clipOffset = before.clipOffset + shift;
        changed.length = before.length - shift;
    }

    else if (dragMode == DragMode::fadeIn)
    {
        // Fades don't snap: slide them wherever sounds right.
        const auto moved = (juce::int64) std::llround (dragBeats * samplesPerBeat);
        changed.fadeIn = juce::jlimit ((juce::int64) 0, before.length - before.getFadeOut(), before.getFadeIn() + moved);
    }
    else if (dragMode == DragMode::fadeOut)
    {
        const auto moved = (juce::int64) std::llround (dragBeats * samplesPerBeat);
        changed.fadeOut = juce::jlimit ((juce::int64) 0, before.length - before.getFadeIn(), before.getFadeOut() - moved);
    }

    if (changed.startBeat != before.startBeat || changed.clipOffset != before.clipOffset || changed.length != before.length
         || changed.fadeIn != before.fadeIn || changed.fadeOut != before.fadeOut)
        dragChangedSomething = true;

    // Put the changed region back on its track. (The audio thread hears it on its next block.)
    auto regions = audioTracks[draggingTrack].getRegions();
    for (auto& region : regions)
        if (region.id == draggingRegionId)
            region = changed;

    audioTracks[draggingTrack].setRegions (std::move (regions));
    repaint();
}

void TracksComponent::mouseUp (const juce::MouseEvent& event)
{
    if (selectionBox)
    {
        selectionBox.reset(); // (what it touched is already selected)
        repaint();
        return;
    }

    if (isDraggingGroup)
    {
        endGroupDrag (event);
        return;
    }

    if (isDraggingAutomation)
    {
        if (dragChangedSomething)
        {
            pushUndoSnapshot (snapshotBeforeDrag);
            notifySongChanged();
        }
        isDraggingAutomation = false;
        dragChangedSomething = false;
        repaint();
        return;
    }

    if (isDraggingRegion && dragMode == DragMode::loop && loopEndBeat)
        placeLoopRepeats();
    loopEndBeat.reset();

    if (isDraggingRegion && dragChangedSomething)
    {
        // 1. Remember how things were before the drag, so Ctrl+Z can undo it.
        pushUndoSnapshot (snapshotBeforeDrag);

        // 2. Like a new recording, the region you dropped wins: any region it now
        //    overlaps is trimmed or split around it, so they never play at once.
        if (TrackLayout::isInstrumentTrack (draggingTrack))
        {
            auto& midi = midiOf (TrackLayout::instrumentIndex (draggingTrack));
            const auto regions = midi.getRegions();
            for (const auto& region : regions)
                if (region.id == draggingRegionId)
                    midi.setRegions (MidiTrack::placeOnTop (regions, region));
        }
    }

    if (isDraggingRegion && dragChangedSomething && ! TrackLayout::isInstrumentTrack (draggingTrack))
    {
        auto& track = audioTracks[draggingTrack];
        const auto regions = track.getRegions();

        for (const auto& region : regions)
            if (region.id == draggingRegionId)
            {
                track.setRegions (AudioTrack::placeOnTop (regions, region, transport.bpm));
                break;
            }
    }

    isDraggingRegion = false; // drag finished; the zoom can adjust again
    draggingRegionId = 0;
    dragMode = DragMode::none;
    dragChangedSomething = false;
    repaint();
}

//==============================================================================
// Several regions at once: Ctrl+A or Shift+click selects them, and dragging any
// one of them slides them all (see RegionGroup.h for the sums).

void TracksComponent::selectOnly (int regionId)
{
    selectedRegionId = regionId;
    selectedGroup.clear();
    selectedSectionId = 0; // (a region or a whole section, never both)
}

void TracksComponent::selectGroup (RegionGroup::Ids ids)
{
    if (ids.size() < 2) // one region is just an ordinary selection
    {
        selectOnly (ids.empty() ? 0 : *ids.begin());
    }
    else
    {
        if (ids.count (selectedRegionId) == 0)
            selectedRegionId = *ids.begin();
        selectedGroup = std::move (ids);
        selectedSectionId = 0;
    }
    repaint();
}

void TracksComponent::beginSelectionBox (const juce::MouseEvent& event, RegionGroup::Ids alreadySelected)
{
    if (event.mods.isPopupMenu() || event.x < TrackLayout::laneLeft)
        return;

    selectionBox = SelectionBox { view.xToBeat ((float) (event.x - TrackLayout::laneLeft)), event.y, std::move (alreadySelected) };
}

void TracksComponent::dragSelectionBox (const juce::MouseEvent& event)
{
    if (transport.isRecording)
    {
        selectionBox.reset(); // (you pressed R in the middle of it)
        repaint();
        return;
    }

    if (! selectionBox->visible)
    {
        if (event.getDistanceFromDragStart() < 5)
            return;
        selectionBox->visible = true;
        beginDragAutoRepeat (50); // (keeps scrolling while you hold it near the top or bottom)
    }

    // Near the top or bottom of the view? Scroll, to reach tracks you can't see yet.
    if (auto* viewport = findParentComponentOfClass<juce::Viewport>())
    {
        const auto inViewport = viewport->getLocalPoint (this, event.position).toInt();
        viewport->autoScroll (viewport->getWidth() / 2, inViewport.y, 40, 12);
    }

    // The box never reaches over the track headers. (1 pixel at least, so a straight line counts too.)
    const float left = (float) TrackLayout::laneLeft, right = (float) getWidth();
    const float x1 = juce::jlimit (left, right, beatToX (selectionBox->startBeat)), x2 = juce::jlimit (left, right, event.position.x);
    const float y1 = (float) selectionBox->startY, y2 = juce::jlimit (0.0f, (float) getHeight(), event.position.y);
    selectionBox->area = { juce::jmin (x1, x2), juce::jmin (y1, y2),
                           juce::jmax (1.0f, std::abs (x2 - x1)), juce::jmax (1.0f, std::abs (y2 - y1)) };

    // Everything it touches, plus whatever was selected already if you're holding Shift or Ctrl.
    auto ids = selectionBox->alreadySelected;
    for (int index = 0; index < instrumentTracks.size(); ++index)
        for (const auto& region : midiOf (index).getRegions())
            if (getMidiRegionBounds (index, region).intersects (selectionBox->area))
                ids.insert (region.id);
    for (int track = 0; track < audioTracks.size(); ++track)
        for (const auto& region : audioTracks[track].getRegions())
            if (getRegionBounds (track, region).intersects (selectionBox->area))
                ids.insert (region.id);

    selectGroup (std::move (ids));
}

void TracksComponent::selectAllRegions()
{
    if (transport.isRecording || isDraggingRegion)
        return;

    RegionGroup::Ids ids;
    for (int index = 0; index < instrumentTracks.size(); ++index)
        for (const auto& region : midiOf (index).getRegions())
            ids.insert (region.id);
    for (int track = 0; track < audioTracks.size(); ++track)
        for (const auto& region : audioTracks[track].getRegions())
            ids.insert (region.id);

    selectGroup (std::move (ids));
}

void TracksComponent::clearGroup()
{
    if (hasGroup() && ! isDraggingRegion)
    {
        selectOnly (0);
        repaint();
    }
}

int TracksComponent::getRegionIdAt (juce::Point<int> position) const
{
    if (position.x < TrackLayout::laneLeft)
        return 0;
    if (const auto midiHit = findMidiRegionAt (position))
        return midiHit->region.id;
    if (const auto hit = findRegionAt (position))
        return hit->region.id;
    return 0;
}

bool TracksComponent::groupMouseDown (const juce::MouseEvent& event)
{
    if (event.mods.isPopupMenu())
        return false;

    const int id = getRegionIdAt (event.getPosition());
    if (id == 0)
        return false;

    if (event.mods.isShiftDown() || event.mods.isCtrlDown())
    {
        // Shift+click (or Ctrl+click): add this region to the selection, or take it out.
        auto ids = selectedGroup;
        if (ids.empty() && selectedRegionId != 0)
            ids.insert (selectedRegionId);
        if (ids.erase (id) == 0)
            ids.insert (id);
        selectGroup (std::move (ids));
        return true;
    }

    if (! isInGroup (id))
        return false;

    // One of several selected regions: get ready to slide them all.
    isDraggingRegion = isDraggingGroup = true;
    draggingRegionId = id;
    dragMode = DragMode::move;
    snapshotBeforeDrag = takeSnapshot();
    groupShift = 0.0;

    const int audioTrack = getAudioTrackAt (event.y);
    setRecordTrack (audioTrack >= 0 ? audioTrack : TrackLayout::instrumentTrack (getInstrumentTrackAt (event.y)));
    repaint();
    return true;
}

void TracksComponent::dragGroup (const juce::MouseEvent& event)
{
    const auto& before = snapshotBeforeDrag;

    double earliest = std::numeric_limits<double>::max();
    const auto findEarliest = [&] (const auto& tracks)
    {
        for (const auto& track : tracks)
            for (const auto& region : track.regions)
                if (isInGroup (region.id))
                    earliest = juce::jmin (earliest, region.startBeat);
    };
    findEarliest (before.instruments);
    findEarliest (before.tracks);

    const double grid = event.mods.isAltDown() ? 0.0 : view.gridBeats (transport.getQuarterNotesPerClick());
    const double shift = RegionGroup::getShift (event.getDistanceFromDragStartX() / view.pixelsPerBeat, earliest, grid);
    if (shift == groupShift)
        return;
    groupShift = shift;

    // Always worked out from how things were when the drag began.
    for (int index = 0; index < instrumentTracks.size(); ++index)
    {
        const auto& track = before.instruments[(size_t) index];
        std::vector<RegionGroup::Span> spans;
        for (const auto& region : track.regions)
            spans.push_back ({ region.startBeat, region.getEndBeat(), isInGroup (region.id) });

        midiOf (index).setRegions (RegionGroup::slide (track.regions, selectedGroup, shift));
        instrumentTracks[index].volumeAutomation.setPoints (RegionGroup::slideAutomation (track.volumeAutomation, spans, shift));
    }

    for (int i = 0; i < audioTracks.size(); ++i)
    {
        const auto& track = before.tracks[(size_t) i];
        std::vector<RegionGroup::Span> spans;
        for (const auto& region : track.regions)
            spans.push_back ({ region.startBeat, region.getEndBeat (transport.getSamplesPerBeat (region.clip->sampleRate)), isInGroup (region.id) });

        audioTracks[i].setRegions (RegionGroup::slide (track.regions, selectedGroup, shift));
        audioTracks[i].volumeAutomation.setPoints (RegionGroup::slideAutomation (track.volumeAutomation, spans, shift));
    }

    repaint();
}

void TracksComponent::endGroupDrag (const juce::MouseEvent& event)
{
    if (groupShift != 0.0)
    {
        pushUndoSnapshot (snapshotBeforeDrag); // one Ctrl+Z puts everything back

        for (int index = 0; index < instrumentTracks.size(); ++index)
            midiOf (index).setRegions (RegionGroup::settle (midiOf (index).getRegions(), selectedGroup,
                [] (const auto& regions, const auto& region) { return MidiTrack::placeOnTop (regions, region); }));

        for (int track = 0; track < audioTracks.size(); ++track)
            audioTracks[track].setRegions (RegionGroup::settle (audioTracks[track].getRegions(), selectedGroup,
                [this] (const auto& regions, const auto& region) { return AudioTrack::placeOnTop (regions, region, transport.bpm); }));
    }
    else if (! event.mouseWasDraggedSinceMouseDown())
    {
        selectOnly (draggingRegionId); // just a click: back to that one region
    }

    isDraggingRegion = isDraggingGroup = false;
    draggingRegionId = 0;
    dragMode = DragMode::none;
    groupShift = 0.0;
    repaint();
}

void TracksComponent::splitGroupAtPlayhead (double playhead)
{
    // Cuts every selected region the playhead crosses, and leaves everything after the
    // playhead selected: ready to slide along and open a gap in the middle of a song.
    const auto before = takeSnapshot();
    RegionGroup::Ids after;
    bool cutSomething = false;

    const auto split = [&] (auto regions, auto&& cutRegion)
    {
        auto result = regions;
        result.clear();
        for (auto& region : regions)
        {
            const bool inGroup = isInGroup (region.id);
            auto right = decltype (cutRegion (region)) {};
            if (inGroup)
                right = cutRegion (region);

            result.push_back (region);
            if (right)
            {
                result.push_back (*right);
                after.insert (right->id);
                cutSomething = true;
            }
            else if (inGroup && region.startBeat >= playhead - RegionGroup::tiny)
                after.insert (region.id);
        }
        return result;
    };

    for (int index = 0; index < instrumentTracks.size(); ++index)
        midiOf (index).setRegions (split (midiOf (index).getRegions(),
            [&] (MidiRegion& region) { return RegionGroup::cut (region, playhead); }));

    for (int track = 0; track < audioTracks.size(); ++track)
        audioTracks[track].setRegions (split (audioTracks[track].getRegions(),
            [&] (AudioRegion& region) { return RegionGroup::cut (region, playhead, transport.getSamplesPerBeat (region.clip->sampleRate)); }));

    if (! cutSomething)
        return; // (nothing was under the playhead)

    pushUndoSnapshot (before);
    selectGroup (std::move (after));
}

//==============================================================================
// Loop-dragging (the top-right corner of a region)

double TracksComponent::getDraggedRegionLengthInBeats() const
{
    if (TrackLayout::isInstrumentTrack (draggingTrack))
        return midiRegionBeforeDrag.length;

    return (double) regionBeforeDrag.length / transport.getSamplesPerBeat (regionBeforeDrag.clip->sampleRate);
}

double TracksComponent::getDraggedRegionEndBeat() const
{
    if (TrackLayout::isInstrumentTrack (draggingTrack))
        return midiRegionBeforeDrag.getEndBeat();

    return regionBeforeDrag.getEndBeat (transport.getSamplesPerBeat (regionBeforeDrag.clip->sampleRate));
}

void TracksComponent::placeLoopRepeats()
{
    if (getDraggedRegionLengthInBeats() <= 0.0)
        return;

    saveUndoState();
    if (TrackLayout::isInstrumentTrack (draggingTrack))
        placeRepeats (draggingTrack, midiRegionBeforeDrag, *loopEndBeat);
    else
        placeRepeats (draggingTrack, regionBeforeDrag, *loopEndBeat);
}

// The repeats are ordinary copies placed back to back (they share the original's
// audio or notes, so they cost nothing). The last one is cut short at untilBeat.
void TracksComponent::placeRepeats (int track, const MidiRegion& region, double untilBeat)
{
    for (double start = region.getEndBeat(); region.length > 0.0 && start < untilBeat - 1.0e-6; start += region.length)
    {
        auto copy = region;
        copy.id = AudioRegion::makeNewId();
        copy.startBeat = start;
        copy.length = juce::jmin (region.length, untilBeat - start);
        midiOf (TrackLayout::instrumentIndex (track)).addRegionOnTop (copy);
    }
}

void TracksComponent::placeRepeats (int track, const AudioRegion& region, double untilBeat)
{
    const double samplesPerBeat = transport.getSamplesPerBeat (region.clip->sampleRate);
    const double length = (double) region.length / samplesPerBeat;
    for (double start = region.getEndBeat (samplesPerBeat); length > 0.0 && start < untilBeat - 1.0e-6; start += length)
    {
        auto copy = region;
        copy.id = AudioRegion::makeNewId();
        copy.startBeat = start;
        copy.length = juce::jmin (region.length, (juce::int64) std::llround ((untilBeat - start) * samplesPerBeat));
        audioTracks[track].addRegionOnTop (copy, transport.bpm);
    }
}

// Right-click > Repeat to End of Song: the same part, over and over, until the last
// bar of the song. If nothing comes after it (you're just starting), 8 more times.
template <typename Region>
void TracksComponent::addRepeatItem (juce::PopupMenu& menu, int track, const Region& region, double regionEnd)
{
    const double bar = transport.getQuarterNotesPerBar();
    const double songEnd = std::ceil (getSongEndBeat (-1) / bar - 1.0e-6) * bar;
    const bool toSongEnd = songEnd >= std::ceil (regionEnd / bar - 1.0e-6) * bar + bar - 1.0e-6;
    const double until = toSongEnd ? songEnd : regionEnd + 8.0 * (regionEnd - region.startBeat);
    menu.addItem (toSongEnd ? "Repeat to End of Song" : "Repeat 8 More Times", ! transport.isRecording, false,
                  [this, track, region, until]
    {
        saveUndoState();
        placeRepeats (track, region, until);
        notifySongChanged();
        repaint();
    });
}

void TracksComponent::mouseMove (const juce::MouseEvent& event)
{
    // Over one of several selected regions: a hand (a drag moves them all).
    if (isInGroup (getRegionIdAt (event.getPosition())))
    {
        hoveredAutomationPoint = -1;
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        return;
    }

    // Over a lane showing automation: a + pointer (click adds a point), or a hand over a point.
    // (At a region's edge: <->, because there a drag still trims or stretches it.)
    if (const int track = getAutomationTrackAt (event.getPosition()); track != noTrack && ! isOnRegionEdgeOverAutomation (event))
    {
        const int point = findAutomationPointAt (track, event.getPosition());
        setMouseCursor (point >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::CrosshairCursor);
        if (track != hoveredAutomationTrack || point != hoveredAutomationPoint)
        {
            hoveredAutomationTrack = track;
            hoveredAutomationPoint = point;
            repaint();
        }
        return;
    }
    if (hoveredAutomationPoint >= 0)
    {
        hoveredAutomationPoint = -1;
        repaint();
    }

    // The pointer shows what a drag will do: <-> at the edges (trim), a hand in the middle (move).
    auto pointer = juce::MouseCursor::NormalCursor;

    std::optional<juce::Rectangle<float>> box;
    std::optional<DragMode> fadeHandle;
    int hoveredAudio = 0;

    if (const auto midiHit = findMidiRegionAt (event.getPosition()))
        box = getMidiRegionBounds (midiHit->index, midiHit->region);
    else if (const auto hit = findRegionAt (event.getPosition()))
    {
        box = getRegionBounds (hit->track, hit->region);
        if (! audioTracks[hit->track].showAutomation)
            fadeHandle = getFadeHandleAt (hit->track, hit->region, event.getPosition());
        hoveredAudio = hit->region.id;
    }

    if (hoveredAudio != hoveredAudioRegionId)
    {
        hoveredAudioRegionId = hoveredAudio; // show (or hide) its fade handles
        repaint();
    }

    if (fadeHandle)
        pointer = juce::MouseCursor::PointingHandCursor; // a fade handle
    else if (box)
    {
        const auto mode = getDragModeAt (*box, event.getPosition());
        pointer = mode == DragMode::move ? juce::MouseCursor::DraggingHandCursor
                : mode == DragMode::loop ? juce::MouseCursor::CopyingCursor // the "+" pointer: repeat it
                                         : juce::MouseCursor::LeftRightResizeCursor;
    }

    setMouseCursor (pointer);
}

//==============================================================================
// Editing

void TracksComponent::splitAtPlayhead()
{
    if (transport.isRecording)
        return;

    const double playhead = transport.currentPosition.load();

    if (hasGroup())
    {
        splitGroupAtPlayhead (playhead);
        return;
    }

    // A Piano region? (If one is selected and under the playhead, that's the one.)
    if (splitMidiRegionAtPlayhead (playhead))
        return;

    // Which audio region do we split? The selected one if the playhead crosses it,
    // otherwise the first region (top track first) that the playhead crosses.
    int targetTrack = -1;
    int targetIndex = -1;

    for (int track = 0; track < audioTracks.size(); ++track)
    {
        const auto regions = audioTracks[track].getRegions();

        for (int i = 0; i < (int) regions.size(); ++i)
        {
            const auto& region = regions[(size_t) i];
            const double samplesPerBeat = transport.getSamplesPerBeat (region.clip->sampleRate);
            const bool crossesPlayhead = region.startBeat < playhead && playhead < region.getEndBeat (samplesPerBeat);

            if (crossesPlayhead && (targetTrack < 0 || region.id == selectedRegionId))
            {
                targetTrack = track;
                targetIndex = i;
            }
        }
    }

    if (targetTrack < 0)
        return; // the playhead isn't over any region

    auto regions = audioTracks[targetTrack].getRegions();
    auto& region = regions[(size_t) targetIndex];
    const double samplesPerBeat = transport.getSamplesPerBeat (region.clip->sampleRate);

    const auto before = takeSnapshot();
    const auto rightPiece = RegionGroup::cut (region, playhead, samplesPerBeat);
    if (! rightPiece)
        return;
    pushUndoSnapshot (before);

    regions.insert (regions.begin() + targetIndex + 1, *rightPiece);
    selectOnly (rightPiece->id); // select the right half, ready to move or delete

    audioTracks[targetTrack].setRegions (std::move (regions));
    repaint();
}

void TracksComponent::copySelectedRegion()
{
    if (selectedRegionId == 0 || hasGroup()) // (copying is one region at a time)
        return;

    if (const auto midi = getSelectedMidiRegion())
    {
        copiedMidiRegion = midi;
        copiedAudioRegion.reset();
        return;
    }

    for (int track = 0; track < audioTracks.size(); ++track)
        for (const auto& region : audioTracks[track].getRegions())
            if (region.id == selectedRegionId)
            {
                copiedAudioRegion = region;
                copiedMidiRegion.reset();
                return;
            }
}

void TracksComponent::placeCopy (int track, double startBeat)
{
    if (transport.isRecording)
        return;

    saveUndoState();

    if (copiedMidiRegion && TrackLayout::isInstrumentTrack (track)
         && TrackLayout::instrumentIndex (track) < instrumentTracks.size())
    {
        auto copy = *copiedMidiRegion;
        copy.id = AudioRegion::makeNewId(); // a copy is a new region with its own ID
        copy.startBeat = startBeat;
        midiOf (TrackLayout::instrumentIndex (track)).addRegionOnTop (copy);
        selectOnly (copy.id);
    }
    else if (copiedAudioRegion && track >= 0 && track < audioTracks.size())
    {
        auto copy = *copiedAudioRegion;
        copy.id = AudioRegion::makeNewId();
        copy.startBeat = startBeat;
        audioTracks[track].addRegionOnTop (copy, transport.bpm);
        selectOnly (copy.id);
    }

    repaint();
}

void TracksComponent::pasteAtPlayhead()
{
    if (! copiedAudioRegion && ! copiedMidiRegion)
        return;

    // Onto the selected track if it's the right kind: instrument regions onto an
    // instrument track (or the one your keyboard plays), audio onto an audio track (or Audio 1).
    const bool instrumentSelected = TrackLayout::isInstrumentTrack (recordTrackIndex);
    const int track = copiedMidiRegion ? (instrumentSelected ? recordTrackIndex : TrackLayout::instrumentTrack (liveInstrumentIndex))
                                       : (instrumentSelected ? 0 : recordTrackIndex);
    placeCopy (track, transport.currentPosition.load());
}

void TracksComponent::duplicateSelectedRegion()
{
    if (selectedRegionId == 0 || hasGroup())
        return;

    // Remember what was on the clipboard, so Duplicate doesn't replace your copy.
    const auto savedAudio = copiedAudioRegion;
    const auto savedMidi = copiedMidiRegion;
    copySelectedRegion();

    if (const auto hit = findSelectedMidiRegion(); copiedMidiRegion && hit)
    {
        placeCopy (TrackLayout::instrumentTrack (hit->index), copiedMidiRegion->getEndBeat());
    }
    else if (copiedAudioRegion)
    {
        const double samplesPerBeat = copiedAudioRegion->clip->sampleRate * 60.0 / transport.bpm;
        for (int track = 0; track < audioTracks.size(); ++track)
            for (const auto& region : audioTracks[track].getRegions())
                if (region.id == copiedAudioRegion->id)
                {
                    placeCopy (track, region.getEndBeat (samplesPerBeat));
                    track = audioTracks.size(); // done
                    break;
                }
    }

    copiedAudioRegion = savedAudio;
    copiedMidiRegion = savedMidi;
}

void TracksComponent::deleteSelectedRegion()
{
    if (transport.isRecording || selectedRegionId == 0)
        return;

    saveUndoState();

    for (int index = 0; index < instrumentTracks.size(); ++index)
    {
        auto regions = midiOf (index).getRegions();
        if (std::erase_if (regions, [this] (const MidiRegion& region) { return isSelected (region.id); }) > 0)
            midiOf (index).setRegions (std::move (regions));
    }

    for (int track = 0; track < audioTracks.size(); ++track)
    {
        auto regions = audioTracks[track].getRegions();
        const auto removed = std::erase_if (regions, [this] (const AudioRegion& region) { return isSelected (region.id); });

        if (removed > 0)
            audioTracks[track].setRegions (std::move (regions));
    }

    selectOnly (0);
    repaint();
}

bool TracksComponent::splitMidiRegionAtPlayhead (double playhead)
{
    // If the SELECTED region is an audio region under the playhead, it wins:
    // leave it to the audio code.
    for (int track = 0; track < audioTracks.size(); ++track)
        for (const auto& audioRegion : audioTracks[track].getRegions())
            if (audioRegion.id == selectedRegionId && audioRegion.startBeat < playhead
                 && playhead < audioRegion.getEndBeat (transport.getSamplesPerBeat (audioRegion.clip->sampleRate)))
                return false;

    // Otherwise: the selected instrument region if the playhead crosses it, or
    // else the first instrument region it crosses (top track first).
    int targetTrack = -1, target = -1;

    for (int index = 0; index < instrumentTracks.size(); ++index)
    {
        const auto trackRegions = midiOf (index).getRegions();
        for (int i = 0; i < (int) trackRegions.size(); ++i)
        {
            const auto& region = trackRegions[(size_t) i];
            if (region.startBeat < playhead && playhead < region.getEndBeat()
                 && (targetTrack < 0 || region.id == selectedRegionId))
            {
                targetTrack = index;
                target = i;
            }
        }
    }

    if (target < 0)
        return false;

    auto regions = midiOf (targetTrack).getRegions();

    const auto before = takeSnapshot();
    const auto rightPiece = RegionGroup::cut (regions[(size_t) target], playhead);
    if (! rightPiece)
        return false;
    pushUndoSnapshot (before);

    regions.insert (regions.begin() + target + 1, *rightPiece);
    selectOnly (rightPiece->id);

    midiOf (targetTrack).setRegions (std::move (regions));
    repaint();
    return true;
}

//==============================================================================
// Drawing MIDI

void TracksComponent::drawMidiRegion (juce::Graphics& g, int index, const MidiRegion& region)
{
    const auto box = getMidiRegionBounds (index, region);
    const bool selected = isSelected (region.id);

    const auto trackColour = instrumentTracks[index].colour; // (this track's colour)
    g.setColour (trackColour.withAlpha (selected ? 0.5f : 0.25f));
    g.fillRoundedRectangle (box, 5.0f);
    g.setColour (selected ? juce::Colours::white : trackColour);
    g.drawRoundedRectangle (box, 5.0f, selected ? 2.0f : 1.5f);

    g.setFont (juce::FontOptions (Theme::textCaption, juce::Font::bold));
    g.drawText (takeLabel (region), box.reduced (6.0f, 2.0f), juce::Justification::topLeft);

    drawNotes (g, box, region, trackColour.brighter (selected ? 0.6f : 0.3f));
}

void TracksComponent::drawMidiRecording (juce::Graphics& g)
{
    const auto lane = getLaneArea (getRowOf (recordTrackIndex));
    const double startBeat = midiRecorder.getStartBeat();

    // Loop recording: show just the pass being recorded now.
    const double passOffset = transport.loopRecording ? transport.loopPass * (transport.cycleEnd - transport.cycleStart) : 0.0;
    const double endBeat = midiRecorder.getEndBeat() - passOffset;
    const float left = beatToX (startBeat);
    const float right = beatToX (endBeat);

    if (right <= left)
        return;

    const auto box = juce::Rectangle<float> (left, (float) lane.getY() + 4.0f, right - left, (float) lane.getHeight() - 8.0f);
    if (! transport.layering)
    {
        g.setColour (laneColour); // hide what's underneath (it's about to be replaced)
        g.fillRoundedRectangle (box, 5.0f);
    }
    g.setColour (recordingColour.withAlpha (0.25f));
    g.fillRoundedRectangle (box, 5.0f);
    g.setColour (recordingColour);
    g.drawRoundedRectangle (box, 5.0f, 1.5f);

    if (transport.layering)
        return; // (building a beat in layers: the notes are already in the region underneath)

    // Show the notes so far, as a temporary region.
    MidiRegion recording;
    recording.notes = std::make_shared<const MidiNotes> (midiRecorder.getNotes());
    recording.startBeat = startBeat;
    recording.contentOffset = passOffset;
    recording.length = endBeat - startBeat;
    drawNotes (g, box, recording, recordingColour.brighter (0.3f));
}

void TracksComponent::drawNotes (juce::Graphics& g, juce::Rectangle<float> box, const MidiRegion& region, juce::Colour colour)
{
    // A mini piano roll: one small bar per note. Higher notes are drawn higher up,
    // scaled so the lowest and highest notes in view fit the box.
    const auto isInRegion = [&region] (const MidiNote& note)
    {
        return note.startBeat >= region.contentOffset && note.startBeat < region.contentOffset + region.length;
    };

    int lowest = 127, highest = 0;
    for (const auto& note : *region.notes)
        if (isInRegion (note) && ! note.isPedal())
        {
            lowest = juce::jmin (lowest, note.noteNumber);
            highest = juce::jmax (highest, note.noteNumber);
        }

    // Show at least an octave, so a few notes don't look huge.
    const int range = juce::jmax (12, highest - lowest + 1);
    lowest = juce::jmax (0, (lowest + highest) / 2 - range / 2);

    const auto area = box.reduced (4.0f).withTrimmedTop (12.0f).withTrimmedBottom (3.0f); // room for the name and pedal line
    const float rowHeight = area.getHeight() / (float) range;

    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (box.toNearestInt()); // nothing draws outside the region

    for (const auto& note : *region.notes)
    {
        if (! isInRegion (note))
            continue;

        const float x = beatToX (region.getNoteStart (note)); // where it PLAYS (after quantize)
        const float width = juce::jmax (2.0f, (float) (note.lengthInBeats * view.pixelsPerBeat));

        if (note.isPedal())
        {
            // Sustain pedal: a thin line along the bottom while it's held down.
            g.setColour (colour.withAlpha (0.6f));
            g.fillRect (x, box.getBottom() - 4.0f, width, 2.0f);
            continue;
        }

        const float y = area.getBottom() - (float) (note.noteNumber - lowest + 1) * rowHeight;
        g.setColour (colour);
        g.fillRect (x, y, width, juce::jmax (1.5f, rowHeight - 1.0f));
    }
}

//==============================================================================
// Quantize

std::optional<MidiRegion> TracksComponent::getSelectedMidiRegion() const
{
    if (hasGroup())
        return std::nullopt; // (its timing menus are for one region)

    if (const auto hit = findSelectedMidiRegion())
        return hit->region;

    return std::nullopt;
}

void TracksComponent::setSelectedRegionQuantize (double grid, float strength)
{
    const auto selected = getSelectedMidiRegion();
    if (transport.isRecording || ! selected
         || (selected->quantizeGrid == grid && selected->quantizeStrength == strength))
        return;

    saveUndoState();

    // Only the region's SETTINGS change. Its notes stay exactly as you played
    // them, which is why switching from 1/8 to 1/16 (or back to Off) is lossless.
    auto& midi = midiOf (findSelectedMidiRegion()->index);
    auto regions = midi.getRegions();
    for (auto& region : regions)
        if (region.id == selectedRegionId)
        {
            region.quantizeGrid = grid;
            region.quantizeStrength = strength;
        }

    midi.setRegions (std::move (regions));
    repaint();
}

void TracksComponent::mouseDoubleClick (const juce::MouseEvent& event)
{
    if (event.mods.isShiftDown() || event.mods.isCtrlDown())
        return; // (two quick Shift+clicks)

    // Double-click an automation point: delete it.
    if (const int track = getAutomationTrackAt (event.getPosition()); track != noTrack)
    {
        if (const int point = findAutomationPointAt (track, event.getPosition()); point >= 0)
            deleteAutomationPoint (track, point);
        return;
    }

    if (const auto midiHit = findMidiRegionAt (event.getPosition()); midiHit && onMidiRegionDoubleClicked)
        onMidiRegionDoubleClicked (midiOf (midiHit->index), midiHit->region.id, instrumentTracks[midiHit->index].name);
}

void TracksComponent::showTakeMenu (int numTakes, int currentTake, std::function<void (int take)> choose)
{
    juce::PopupMenu menu;
    addTakeItems (menu, numTakes, currentTake, std::move (choose));
    menu.showMenuAsync (juce::PopupMenu::Options());
}

void TracksComponent::addTakeItems (juce::PopupMenu& menu, int numTakes, int currentTake, std::function<void (int take)> choose)
{
    menu.addSectionHeader ("Takes");
    for (int take = 0; take < numTakes; ++take)
        menu.addItem ("Take " + juce::String (take + 1), true, take == currentTake,
                      [choose, take] { choose (take); });
}

//==============================================================================
// Add Harmony (the singing itself is in Harmony.cpp)

void TracksComponent::addHarmonyItem (juce::PopupMenu& menu, int track, const AudioRegion& region, double beat)
{
    const int trackId = audioTracks[track].id;
    const auto choices = [this, trackId] (juce::PopupMenu& to, double from, double until)
    {
        using Voice = Harmony::Voice;
        const auto add = [&] (const juce::String& text, std::vector<Voice> voices)
        {
            to.addItem (text, [this, trackId, from, until, voices]
            {
                if (onAddHarmony)
                    onAddHarmony ({ trackId, from, until, voices });
            });
        };
        add ("High", { Voice::high });
        add ("Low", { Voice::low });
        add ("High and Low", { Voice::high, Voice::low });
    };

    // Just the part of the song you clicked in, if it has a name. Otherwise, this recording.
    const double regionEnd = region.getEndBeat (transport.getSamplesPerBeat (region.clip->sampleRate));
    double from = region.startBeat, until = regionEnd;
    juce::String where = "In this recording";
    if (const auto* section = SongSections::findAt (sections, beat))
    {
        from = section->start;
        until = section->getEnd();
        where = SongSections::splitName (section->name).second > 0 ? "In " + section->name : "In this " + section->name;
    }

    juce::PopupMenu harmony;
    harmony.addSectionHeader (where);
    choices (harmony, from, until);

    // The whole song, if there's more singing than that on the track.
    bool isMore = false;
    for (const auto& r : audioTracks[track].getRegions())
        isMore = isMore || r.startBeat < from - 0.01 || r.getEndBeat (transport.getSamplesPerBeat (r.clip->sampleRate)) > until + 0.01;
    if (isMore)
    {
        juce::PopupMenu whole;
        choices (whole, 0.0, std::numeric_limits<double>::max());
        harmony.addSeparator();
        harmony.addSubMenu ("Whole Song", whole);
    }
    menu.addSubMenu ("Add Harmony", harmony, ! transport.isRecording);
}

// Harmony tracks sit right under their voice. So "is there one already?" just looks there
// (if you've moved or renamed it, it's yours now, and the next harmony gets a new track).
// The whole name has to match, so one singer's harmony never lands on another's track.
int TracksComponent::findHarmonyTrack (int trackId, Harmony::Voice voice) const
{
    const int source = getTrackWithId (trackId);
    if (source == noTrack)
        return -1;
    for (int row = getRowOf (source) + 1; row < getNumRows(); ++row)
    {
        const int track = getTrackOnRow (row);
        if (TrackLayout::isInstrumentTrack (track)
            || ! (audioTracks[track].name.endsWith ("Harmony High") || audioTracks[track].name.endsWith ("Harmony Low")))
            break;
        if (audioTracks[track].name == getHarmonyName (audioTracks[source].name, voice))
            return track;
    }
    return -1;
}

bool TracksComponent::hasRoomForHarmony (const HarmonyRequest& request) const
{
    int needed = 0;
    for (const auto voice : request.voices)
        needed += findHarmonyTrack (request.trackId, voice) < 0;
    return audioTracks.size() + needed <= AudioTrackList::maxTracks;
}

void TracksComponent::addHarmonyParts (int trackId, const std::vector<HarmonyPart>& parts)
{
    const int source = getTrackWithId (trackId);
    if (source == noTrack || TrackLayout::isInstrumentTrack (source) || parts.empty() || transport.isRecording)
        return;

    saveUndoState(); // one Ctrl+Z takes it all off again, tracks and all
    const auto voiceState = getTrackState (source);
    int above = trackId; // the new track goes under this one

    for (const auto& part : parts)
    {
        const bool high = part.voice == Harmony::Voice::high;
        int track = findHarmonyTrack (trackId, part.voice);
        if (track < 0)
        {
            track = audioTracks.size();
            if (track >= AudioTrackList::maxTracks)
                break;

            // It sounds like the voice it came from, but behind it: quieter, to one side, a little more Space.
            constexpr float quieter = 0.5f;
            TrackState fresh;
            fresh.id = nextTrackId++;
            fresh.name = getHarmonyName (voiceState.name, part.voice);
            fresh.colour = high ? voiceState.colour.brighter (0.35f) : voiceState.colour.darker (0.25f);
            fresh.volume = voiceState.volume * quieter;
            fresh.pan = high ? 0.4f : -0.45f;
            fresh.knobs = voiceState.knobs;
            fresh.knobs[TrackEffects::space] = juce::jmin (1.0f, fresh.knobs[TrackEffects::space] + 0.1f);
            fresh.volumeAutomation = voiceState.volumeAutomation; // (on top of the volume, so it isn't made quieter too)
            fresh.inputChannel = voiceState.inputChannel;
            fresh.folded = voiceState.folded;

            setTrackState (track, fresh); // (first this, then the count: see addAudioTrack)
            audioTracks.count = track + 1;
            audioHeaders[(size_t) track].setVisible (true);
            refreshTrackHeaders(); // (puts it at the bottom...)
            std::erase (rowOrder, fresh.id);
            const auto place = std::find (rowOrder.begin(), rowOrder.end(), above);
            rowOrder.insert (place == rowOrder.end() ? place : place + 1, fresh.id); // ...so move it up
        }
        for (const auto& region : part.regions)
            audioTracks[track].addRegionOnTop (region, transport.bpm);
        above = audioTracks[track].id;
    }

    selectOnly (0);
    refreshTrackHeaders();
    if (onTracksRearranged)
        onTracksRearranged();
    notifySongChanged();
    repaint();
}

//==============================================================================
// The Sampler
//
// "Make Instrument" saves the region's sound as a WAV file, plus a tiny SFZ
// file that says "play this sound on every key: at its own pitch on C3 (middle
// C), higher on higher keys, lower on lower keys". Both belong to the song: they go
// in its Samplers folder (next to its Audio folder; for a song that hasn't been
// saved yet, in Recordings\Samplers until it is). Its menus list it under
// "This song's samplers"; other songs don't see it.
// A new instrument track is made, already playing it.

void TracksComponent::makeInstrumentFromRegion (const AudioRegion& region)
{
    const auto showProblem = [] (const juce::String& message)
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::WarningIcon)
                                          .withTitle ("Make Instrument").withMessage (message).withButton ("OK", 0), nullptr);
    };

    if (instrumentTracks.size() >= InstrumentTrackList::maxTracks)
        return showProblem ("There's no room for another instrument track (the most is "
                            + juce::String (InstrumentTrackList::maxTracks) + "). Delete one first.");

    // --- The sound: the part of the clip the region plays, minus silence at either end ---
    const auto& audio = region.clip->audio;
    const int channels = audio.getNumChannels();
    auto first = region.clipOffset;
    auto last = juce::jmin (region.clipOffset + region.length, region.clip->getLength()); // (one past the end)

    const auto isQuiet = [&] (juce::int64 i)
    {
        for (int c = 0; c < channels; ++c)
            if (std::abs (audio.getSample (c, (int) i)) > 0.003f) // about -50 dB
                return false;
        return true;
    };
    while (first < last && isQuiet (first))    ++first;
    while (last > first && isQuiet (last - 1)) --last;

    const int length = (int) (last - first);
    if (length < 64)
        return showProblem ("This region is silent, so there's nothing to play.");

    // Start a tiny bit before the sound (so its attack isn't clipped), with short fades: no clicks.
    const int lead = (int) juce::jmin ((juce::int64) 64, first - region.clipOffset);
    juce::AudioBuffer<float> sample (channels, length + lead);
    for (int c = 0; c < channels; ++c)
        sample.copyFrom (c, 0, audio, c, (int) first - lead, length + lead);
    const int fade = juce::jmin (64, sample.getNumSamples() / 4);
    sample.applyGainRamp (0, fade, 0.0f, 1.0f);
    sample.applyGainRamp (sample.getNumSamples() - fade, fade, 1.0f, 0.0f);

    // --- Save it, with its SFZ file ---
    const auto name = region.name + " Sampler";
    if (! getSongSamplersFolder)
        return;
    const auto folder = getSongSamplersFolder()
                            .getNonexistentChildFile (juce::File::createLegalFileName (name), {}, false);
    if (! folder.createDirectory())
        return showProblem ("Couldn't make the folder " + folder.getFullPathName());

    const AudioClip clip (std::move (sample), region.clip->sampleRate);
    if (clip.saveToWavFile (folder, "sample") == juce::File())
        return showProblem ("Couldn't save the sound in " + folder.getFullPathName());

    const auto sfzFile = folder.getChildFile (folder.getFileName() + ".sfz");
    const juce::String sfz =
        "// Made by BandSketch from \"" + region.name + "\".\n"
        "// The sound plays at its own pitch on C3 (middle C); higher keys play it higher.\n"
        "// You can edit this file (it's plain text): see https://sfzformat.com\n"
        "\n"
        "<global>\n"
        "ampeg_attack=0.002\n"
        "ampeg_release=0.25   // fade out this fast (seconds) when you let go of the key\n"
        "amp_veltrack=70      // harder = louder, but soft notes are still heard\n"
        "\n"
        "<region> sample=sample.wav pitch_keycenter=60 lokey=0 hikey=127\n";
    if (! sfzFile.replaceWithText (sfz))
        return showProblem ("Couldn't save " + sfzFile.getFullPathName());

    // --- A new instrument track, playing it ---
    addInstrumentTrack();
    const int index = instrumentTracks.size() - 1;
    instrumentTracks[index].name = name;
    chooseInstrument (index, InstrumentTrack::songSamplerPrefix
                                 + sfzFile.getRelativePathFrom (getSongSamplersFolder()).replaceCharacter ('\\', '/'), false);
    redrawInstrumentHeader (index); // (its new name)
    notifySongChanged();
    if (onTracksRearranged)
        onTracksRearranged();
}

//==============================================================================
// Track colours

juce::Colour TracksComponent::pickNewTrackColour() const
{
    juce::Array<juce::Colour> inUse;
    for (int i = 0; i < audioTracks.size(); ++i)
        inUse.add (audioTracks[i].colour);
    for (int i = 0; i < instrumentTracks.size(); ++i)
        inUse.add (instrumentTracks[i].colour);
    return TrackColours::leastUsed (inUse);
}

void TracksComponent::addColourMenu (juce::PopupMenu& menu, juce::Colour current, std::function<void (juce::Colour)> choose)
{
    juce::PopupMenu colours;
    for (size_t i = 0; i < TrackColours::palette.size(); ++i)
    {
        const auto colour = TrackColours::get (i);

        // A little square of the colour next to its name.
        juce::Image swatch (juce::Image::ARGB, 14, 14, true);
        {
            juce::Graphics g (swatch);
            g.setColour (colour);
            g.fillRoundedRectangle (1.0f, 1.0f, 12.0f, 12.0f, 3.0f);
        }

        juce::PopupMenu::Item item (TrackColours::palette[i].name);
        item.setImage (std::make_unique<juce::DrawableImage> (swatch));
        item.setTicked (colour == current);
        item.setAction ([this, choose, colour]
        {
            choose (colour);
            notifySongChanged();
            repaint(); // (the regions)
            if (onTracksRearranged)
                onTracksRearranged(); // (the Smart Controls title)
        });
        colours.addItem (std::move (item));
    }
    menu.addSubMenu ("Colour", colours);
}

//==============================================================================
// Zooming and scrolling: Ctrl + wheel (or a touchpad pinch) zooms, a sideways
// swipe or Shift + wheel scrolls through the song, and a plain wheel scrolls
// the tracks up and down as before.

void TracksComponent::mouseWheelMove (const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
    const float laneX = (float) (event.x - TrackLayout::laneLeft);

    if (event.mods.isCtrlDown() || event.mods.isCommandDown())
    {
        if (onZoom) onZoom (laneX, wheel.deltaY);
    }
    else if (event.mods.isShiftDown())
    {
        if (onScroll) onScroll (-(wheel.deltaY != 0.0f ? wheel.deltaY : wheel.deltaX));
    }
    else if (std::abs (wheel.deltaX) > std::abs (wheel.deltaY))
    {
        if (onScroll) onScroll (-wheel.deltaX);
    }
    else
        juce::Component::mouseWheelMove (event, wheel); // up/down: the Viewport handles it
}

void TracksComponent::mouseMagnify (const juce::MouseEvent& event, float scaleFactor)
{
    if (onZoomBy) onZoomBy ((float) (event.x - TrackLayout::laneLeft), scaleFactor);
}

//==============================================================================
// Fades: a round handle at each top corner of an audio region (the fade-out one
// sits just left of the loop corner). Drag them inwards to fade in or out.

juce::Point<float> TracksComponent::getFadeHandle (int track, const AudioRegion& region, bool fadeIn) const
{
    const auto box = getRegionBounds (track, region);
    const double samplesPerBeat = transport.getSamplesPerBeat (region.clip->sampleRate);
    const float y = box.getY() + 5.0f;

    if (fadeIn)
        return { box.getX() + juce::jmax (6.0f, view.beatsToWidth ((double) region.getFadeIn() / samplesPerBeat)), y };

    return { box.getRight() - juce::jmax (18.0f, view.beatsToWidth ((double) region.getFadeOut() / samplesPerBeat)), y };
}

std::optional<TracksComponent::DragMode> TracksComponent::getFadeHandleAt (int track, const AudioRegion& region,
                                                                            juce::Point<int> position) const
{
    if (getRegionBounds (track, region).getWidth() < 40.0f)
        return std::nullopt; // too small to have handles: leave room to move and trim it

    const auto mouse = position.toFloat();
    constexpr float grabRadius = 7.0f;

    if (mouse.getDistanceFrom (getFadeHandle (track, region, true)) <= grabRadius)  return DragMode::fadeIn;
    if (mouse.getDistanceFrom (getFadeHandle (track, region, false)) <= grabRadius) return DragMode::fadeOut;
    return std::nullopt;
}

void TracksComponent::mouseExit (const juce::MouseEvent&)
{
    if (hoveredAudioRegionId != 0)
    {
        hoveredAudioRegionId = 0;
        repaint();
    }
}

//==============================================================================
// MIDI export

bool TracksComponent::isDrumTrack (int index) const
{
    return InstrumentTrack::isDrumKit (instrumentTracks[index].instrumentChoice);
}

std::vector<TracksComponent::MidiPart> TracksComponent::getMidiParts() const
{
    std::vector<MidiPart> parts;
    for (int index = 0; index < instrumentTracks.size(); ++index)
        if (auto regions = instrumentTracks[index].midi.getRegions(); ! regions.empty())
            parts.push_back ({ instrumentTracks[index].name, std::move (regions), isDrumTrack (index) });
    return parts;
}

void TracksComponent::refreshHeaderControls()
{
    // dontSendNotification: we're SHOWING the settings, not changing them.
    for (int i = 0; i < instrumentTracks.size(); ++i)
    {
        auto& header = instrumentHeaders[(size_t) i];
        header.volumeSlider.setValue (instrumentTracks[i].volume.load(), juce::dontSendNotification);
        header.muteButton.setToggleState (instrumentTracks[i].midi.muted.load(), juce::dontSendNotification);
        header.soloButton.setToggleState (instrumentTracks[i].midi.soloed.load(), juce::dontSendNotification);
    }

    for (int i = 0; i < audioTracks.size(); ++i)
    {
        auto& header = audioHeaders[(size_t) i];
        header.volumeSlider.setValue (audioTracks[i].volume.load(), juce::dontSendNotification);
        header.muteButton.setToggleState (audioTracks[i].muted.load(), juce::dontSendNotification);
        header.soloButton.setToggleState (audioTracks[i].soloed.load(), juce::dontSendNotification);
    }
}

//==============================================================================
// Volume automation: with a track's A button on, its curve is drawn over the
// regions. Click to add a point, drag points to move them (they snap to the
// grid; hold Alt for free movement), double-click or right-click to delete.

TrackAutomation& TracksComponent::automationOf (int track)
{
    return TrackLayout::isInstrumentTrack (track) ? instrumentTracks[TrackLayout::instrumentIndex (track)].volumeAutomation
                                                  : audioTracks[track].volumeAutomation;
}

bool TracksComponent::isAutomationShown (int track) const
{
    return TrackLayout::isInstrumentTrack (track) ? instrumentTracks[TrackLayout::instrumentIndex (track)].showAutomation
                                                  : audioTracks[track].showAutomation;
}

void TracksComponent::toggleAutomation (int track)
{
    const bool show = ! isAutomationShown (track);

    if (TrackLayout::isInstrumentTrack (track))
    {
        const int index = TrackLayout::instrumentIndex (track);
        instrumentTracks[index].showAutomation = show;
        instrumentHeaders[(size_t) index].automationButton.setToggleState (show, juce::dontSendNotification);
    }
    else
    {
        audioTracks[track].showAutomation = show;
        audioHeaders[(size_t) track].automationButton.setToggleState (show, juce::dontSendNotification);
    }
    repaint();
}

int TracksComponent::getAutomationTrackAt (juce::Point<int> position) const
{
    if (position.x < TrackLayout::laneLeft)
        return noTrack;

    int track = noTrack;
    if (const int index = getInstrumentTrackAt (position.y); index >= 0)
        track = TrackLayout::instrumentTrack (index);
    else if (const int audio = getAudioTrackAt (position.y); audio >= 0)
        track = audio;

    return track != noTrack && isAutomationShown (track) ? track : noTrack;
}

// The curve uses the lane's height: 100% near the top, silent near the bottom.
float TracksComponent::automationValueToY (juce::Rectangle<int> lane, float value) const
{
    return (float) lane.getBottom() - 10.0f - value * ((float) lane.getHeight() - 26.0f);
}

float TracksComponent::yToAutomationValue (juce::Rectangle<int> lane, float y) const
{
    return juce::jlimit (0.0f, 1.0f, ((float) lane.getBottom() - 10.0f - y) / ((float) lane.getHeight() - 26.0f));
}

int TracksComponent::findAutomationPointAt (int track, juce::Point<int> position) const
{
    const auto lane = getLaneArea (getRowOf (track));
    const auto points = const_cast<TracksComponent*> (this)->automationOf (track).getPoints();
    const auto mouse = position.toFloat();

    for (int i = (int) points.size(); --i >= 0;) // (topmost first)
        if (mouse.getDistanceFrom ({ beatToX (points[(size_t) i].beat), automationValueToY (lane, points[(size_t) i].value) }) <= 7.0f)
            return i;
    return -1;
}

double TracksComponent::automationBeatAt (const juce::MouseEvent& event) const
{
    double beat = view.xToBeat ((float) (event.x - TrackLayout::laneLeft));
    if (! event.mods.isAltDown())
        beat = view.snap (beat, transport.getQuarterNotesPerClick());
    return juce::jmax (0.0, beat);
}

bool TracksComponent::isOnRegionEdgeOverAutomation (const juce::MouseEvent& event) const
{
    const auto position = event.getPosition();
    const int track = getAutomationTrackAt (position);
    if (track == noTrack || event.mods.isPopupMenu() || findAutomationPointAt (track, position) >= 0)
        return false; // (a volume point right on the edge wins)

    std::optional<juce::Rectangle<float>> box;
    if (const auto midiHit = findMidiRegionAt (position))
        box = getMidiRegionBounds (midiHit->index, midiHit->region);
    else if (const auto hit = findRegionAt (position))
        box = getRegionBounds (hit->track, hit->region);
    if (! box)
        return false;

    const auto mode = getDragModeAt (*box, position);
    return mode == DragMode::trimStart || mode == DragMode::trimEnd;
}

bool TracksComponent::automationMouseDown (const juce::MouseEvent& event)
{
    const int track = getAutomationTrackAt (event.getPosition());
    if (track == noTrack)
        return false;

    const auto lane = getLaneArea (getRowOf (track));
    auto points = automationOf (track).getPoints();
    const int hit = findAutomationPointAt (track, event.getPosition());

    if (event.mods.isPopupMenu())
    {
        juce::PopupMenu menu;
        if (hit >= 0)
            menu.addItem ("Delete Point", [this, track, hit] { deleteAutomationPoint (track, hit); });
        menu.addItem ("Clear Volume Automation", ! points.empty(), false, [this, track]
        {
            saveUndoState();
            automationOf (track).setPoints ({});
            notifySongChanged();
            repaint();
        });
        menu.addSeparator();
        menu.addItem ("Hide Automation", [this, track] { toggleAutomation (track); });
        menu.showMenuAsync (juce::PopupMenu::Options());
        return true;
    }

    snapshotBeforeDrag = takeSnapshot(); // (for undo, if this click changes anything)
    dragChangedSomething = false;
    int index = hit;

    if (hit < 0)
    {
        // Clicked somewhere else in the lane: add a point there, and keep dragging it.
        const AutomationPoint added { automationBeatAt (event), yToAutomationValue (lane, (float) event.y) };
        points.push_back (added);
        AutomationCurve::sort (points);

        for (int i = (int) points.size(); --i >= 0;)
            if (points[(size_t) i].beat == added.beat && points[(size_t) i].value == added.value)
            {
                index = i;
                break;
            }

        automationOf (track).setPoints (points);
        dragChangedSomething = true;
    }

    isDraggingAutomation = true;
    automationDragTrack = track;
    automationDragPoint = index;
    hoveredAutomationTrack = track;
    hoveredAutomationPoint = index;
    repaint();
    return true;
}

void TracksComponent::dragAutomationPoint (const juce::MouseEvent& event)
{
    auto points = automationOf (automationDragTrack).getPoints();
    if (automationDragPoint < 0 || automationDragPoint >= (int) points.size())
        return;

    // A point can't pass its neighbours (so the curve always reads left to right).
    const auto i = (size_t) automationDragPoint;
    const double earliest = i > 0 ? points[i - 1].beat : 0.0;
    const double latest = i + 1 < points.size() ? points[i + 1].beat : std::numeric_limits<double>::max();

    AutomationPoint moved { juce::jlimit (earliest, latest, automationBeatAt (event)),
                            yToAutomationValue (getLaneArea (getRowOf (automationDragTrack)), (float) event.y) };

    if (moved.beat != points[i].beat || moved.value != points[i].value)
    {
        points[i] = moved;
        automationOf (automationDragTrack).setPoints (points); // (still in order: no re-sorting needed)
        dragChangedSomething = true;
        repaint();
    }
}

void TracksComponent::deleteAutomationPoint (int track, int pointIndex)
{
    auto points = automationOf (track).getPoints();
    if (pointIndex < 0 || pointIndex >= (int) points.size())
        return;

    saveUndoState();
    points.erase (points.begin() + pointIndex);
    automationOf (track).setPoints (points);
    hoveredAutomationPoint = -1;
    notifySongChanged();
    repaint();
}

void TracksComponent::drawAutomation (juce::Graphics& g, int track)
{
    const auto laneInt = getLaneArea (getRowOf (track));
    const auto lane = laneInt.toFloat();
    const auto points = automationOf (track).getPoints();
    const auto yellow = juce::Colour (0xffe8c547);

    // Dim the regions, so the curve stands out.
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillRoundedRectangle (lane, 6.0f);

    // A "VOLUME" tag in the lane's top-right corner (clear of the region names on the left).
    {
        const juce::Font font { juce::FontOptions (Theme::textCaption, juce::Font::bold) };
        const float width = juce::GlyphArrangement::getStringWidth (font, "VOLUME") + 14.0f;
        const auto tag = juce::Rectangle<float> (lane.getRight() - width - 6.0f, lane.getY() + 4.0f, width, 16.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (tag, 4.0f);
        g.setColour (yellow);
        g.setFont (font);
        g.drawText ("VOLUME", tag, juce::Justification::centred);
    }

    if (points.empty())
    {
        // No points yet: the track plays at its fader level (100%).
        const float y = automationValueToY (laneInt, 1.0f);
        const float dashes[] = { 6.0f, 4.0f };
        g.setColour (yellow.withAlpha (0.7f));
        g.drawDashedLine ({ lane.getX(), y, lane.getRight(), y }, dashes, 2, 1.5f);
        g.setColour (juce::Colours::lightgrey);
        g.setFont (juce::FontOptions (Theme::textBody));
        g.drawText ("Click to add volume points, then drag them (double-click one to delete it)",
                    lane.reduced (12.0f, 0.0f).withTrimmedTop (lane.getHeight() * 0.35f), juce::Justification::centredLeft);
        return;
    }

    // The curve: flat before the first point and after the last, straight lines between.
    juce::Path curve;
    const auto pointAt = [&] (const AutomationPoint& p) { return juce::Point<float> (beatToX (p.beat), automationValueToY (laneInt, p.value)); };
    curve.startNewSubPath (juce::jmin (lane.getX(), pointAt (points.front()).x), pointAt (points.front()).y);
    for (const auto& point : points)
        curve.lineTo (pointAt (point));
    curve.lineTo (juce::jmax (lane.getRight(), pointAt (points.back()).x), pointAt (points.back()).y);

    g.setColour (yellow);
    g.strokePath (curve, juce::PathStrokeType (2.0f));

    // The points (bigger when the mouse is on one, with its level shown).
    for (int i = 0; i < (int) points.size(); ++i)
    {
        const auto centre = pointAt (points[(size_t) i]);
        const bool active = track == hoveredAutomationTrack && i == hoveredAutomationPoint;
        const float radius = active ? 6.0f : 4.5f;
        g.setColour (yellow);
        g.fillEllipse (centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f);
        g.setColour (juce::Colour (0xff1c1d21));
        g.drawEllipse (centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f, 1.5f);

        if (active)
        {
            const float value = points[(size_t) i].value;
            const auto text = value <= 0.0001f ? juce::String ("Silent")
                                               : juce::String (juce::roundToInt (value * 100.0f)) + "%  ("
                                                     + juce::String (juce::Decibels::gainToDecibels (value), 1) + " dB)";
            g.setColour (juce::Colours::white);
            g.setFont (juce::FontOptions (Theme::textSmall, juce::Font::bold));
            g.drawText (text, juce::Rectangle<float> (centre.x + 9.0f, centre.y - 18.0f, 140.0f, 16.0f), juce::Justification::centredLeft);
        }
    }
}

//==============================================================================
// The Drummer

bool TracksComponent::hasDrummerPart (int index) const
{
    for (const auto& region : instrumentTracks[index].midi.getRegions())
        if (region.byDrummer)
            return true;
    return false;
}

bool TracksComponent::willFillLoop() const
{
    return transport.cycleEnabled && transport.cycleEnd > transport.cycleStart;
}

void TracksComponent::setDrummerSettings (int index, DrumGrooveSettings settings) // (a copy: see DrummerPanel::changed)
{
    if (index < 0 || index >= instrumentTracks.size() || transport.isRecording)
        return;

    const bool rewrite = hasDrummerPart (index);
    if (rewrite)
        saveUndoState();

    instrumentTracks[index].drummer = settings;
    if (rewrite)
        writeDrummerPart (index, 0.0, 0.0); // the same bars as before, in the new style

    notifySongChanged();
    repaint();
}

void TracksComponent::fillWithDrummer (int index)
{
    if (index < 0 || index >= instrumentTracks.size() || transport.isRecording)
        return;

    saveUndoState();

    // The loop, if it's on. Otherwise the whole song (to the end of the last
    // region on any track), or 8 bars if the song is still empty.
    const double beatsPerBar = transport.getQuarterNotesPerBar();
    double start = 0.0, end = 0.0;
    if (willFillLoop())
    {
        start = transport.cycleStart;
        end = transport.cycleEnd;
    }
    else
    {
        end = getSongEndBeat (index);
        if (end <= 0.0)
            end = 8 * beatsPerBar;   // (an empty song: 8 bars to play along to, no ending)
        else
            end = std::ceil (end / beatsPerBar - 1.0e-6) * beatsPerBar + beatsPerBar; // + the bar of the final hit
    }

    // Whole bars only.
    start = std::floor (start / beatsPerBar + 1.0e-6) * beatsPerBar;
    end = std::ceil (end / beatsPerBar - 1.0e-6) * beatsPerBar;

    writeDrummerPart (index, start, end);
    notifySongChanged();
    repaint();
}

double TracksComponent::getSongEndBeat (int ignoringDrummerOfTrack) const
{
    double end = 0.0;
    for (int track = 0; track < audioTracks.size(); ++track)
        for (const auto& region : audioTracks[track].getRegions())
            if (region.clip != nullptr)
                end = juce::jmax (end, region.getEndBeat (transport.getSamplesPerBeat (region.clip->sampleRate)));

    for (int index = 0; index < instrumentTracks.size(); ++index)
        for (const auto& region : instrumentTracks[index].midi.getRegions())
            if (! (region.byDrummer && index == ignoringDrummerOfTrack))
                end = juce::jmax (end, region.getEndBeat());

    return end;
}

// "4 bars" / "8 bars": a block of drums where the playhead is, snapped to the
// 4-bar grid (so it starts on bar 1, 5, 9...). Copy or drag it wherever you like.
void TracksComponent::addDrummerBars (int index, int bars)
{
    if (index < 0 || index >= instrumentTracks.size() || transport.isRecording || bars <= 0)
        return;

    saveUndoState();
    const double beatsPerBar = transport.getQuarterNotesPerBar();
    const double playhead = transport.isPlaying ? transport.currentPosition.load() : transport.startPosition.load();
    const int startBar = (int) std::floor (playhead / beatsPerBar + 1.0e-6) / 4 * 4;
    writeDrummerPart (index, startBar * beatsPerBar, (startBar + bars) * beatsPerBar);
    notifySongChanged();
    repaint();
}

// Writes the Drummer's part again, with the track's current settings: over the
// bars its regions cover now, plus extraStart-extraEnd. Bars where one of YOUR
// regions is are skipped. It's written as one region per phrase (4 or 8 bars),
// so it's easy to move, copy or delete a section. Phrases are on a fixed grid
// from bar 1 (bars 1-4, 5-8, ...), so fills and crashes land where your ear
// expects them.
void TracksComponent::writeDrummerPart (int index, double extraStart, double extraEnd)
{
    auto& track = instrumentTracks[index];
    const double beatsPerBar = transport.getQuarterNotesPerBar();

    std::vector<MidiRegion> yours;
    std::vector<std::pair<double, double>> drummerSpans;
    for (const auto& region : track.midi.getRegions())
    {
        if (region.byDrummer)
            drummerSpans.push_back ({ region.startBeat, region.getEndBeat() });
        else
            yours.push_back (region);
    }
    if (extraEnd > extraStart)
        drummerSpans.push_back ({ extraStart, extraEnd });

    double last = 0.0;
    for (const auto& span : drummerSpans)
        last = juce::jmax (last, span.second);
    const int numBars = (int) std::ceil (last / beatsPerBar - 1.0e-6);

    // Which bars get drums: covered (at least half) by the Drummer's spans, and none of yours there.
    std::vector<bool> drumsInBar ((size_t) juce::jmax (0, numBars), false);
    for (int bar = 0; bar < numBars; ++bar)
    {
        const double barStart = bar * beatsPerBar, barEnd = barStart + beatsPerBar;
        double covered = 0.0;
        for (const auto& span : drummerSpans)
            covered += juce::jmax (0.0, juce::jmin (span.second, barEnd) - juce::jmax (span.first, barStart));

        bool yoursHere = false;
        for (const auto& region : yours)
            yoursHere = yoursHere || (region.startBeat < barEnd - 1.0e-6 && region.getEndBeat() > barStart + 1.0e-6);

        drumsInBar[(size_t) bar] = covered >= beatsPerBar * 0.5 - 1.0e-6 && ! yoursHere;
    }

    // The drums, from the start of the song (so the fills land at the end of every 4 or 8 bars).
    auto settings = track.drummer;
    settings.tempo = transport.bpm;
    settings.timeSigNumerator = transport.timeSigNumerator;
    settings.timeSigDenominator = transport.timeSigDenominator;

    // An ending (a fill, then one big hit) when the drums run exactly to the end of
    // your song, as "Fill my song" writes them. Blocks you add yourself (4 or 8
    // bars) past the end just keep the groove going.
    const double songEnd = getSongEndBeat (index);
    const int songBars = (int) std::ceil (songEnd / beatsPerBar - 1.0e-6);
    settings.sectionStartBars.clear();
    settings.endingBar = (songEnd > 0.0 && numBars == songBars + 1) ? songBars : 0;
    const auto hits = DrumGroove::generate (settings, numBars);

    const int phrase = settings.fillEvery > 0 ? settings.fillEvery : 4;
    const juce::String regionName = juce::String (DrumGroove::getStyleName (settings.style)) + " Drummer";

    auto regions = yours;
    for (int bar = 0; bar < numBars;)
    {
        if (! drumsInBar[(size_t) bar])
        {
            ++bar;
            continue;
        }

        // One region per phrase, on the grid from bar 1 like the fills (and one for the final hit).
        int endBar = bar + 1;
        while (endBar < numBars && drumsInBar[(size_t) endBar] && endBar % phrase != 0
               && endBar != settings.endingBar)
            ++endBar;

        // (Bars after the final hit stay empty.)
        if (settings.endingBar > 0 && bar > settings.endingBar)
            break;

        MidiRegion region;
        region.name = regionName;
        region.startBeat = bar * beatsPerBar;
        region.length = (endBar - bar) * beatsPerBar;
        region.byDrummer = true;

        MidiNotes notes;
        for (const auto& hit : hits)
            if (hit.startBeat >= region.startBeat && hit.startBeat < region.getEndBeat())
                notes.push_back ({ hit.noteNumber, hit.velocity, hit.startBeat - region.startBeat, hit.lengthInBeats });
        region.notes = std::make_shared<const MidiNotes> (std::move (notes));
        regions.push_back (std::move (region));

        bar = endBar;
    }

    std::sort (regions.begin(), regions.end(), [] (const MidiRegion& a, const MidiRegion& b) { return a.startBeat < b.startBeat; });
    track.midi.setRegions (std::move (regions));
}

//==============================================================================
// Inputs

void TracksComponent::updateInputButtons()
{
    const bool hasAChoice = ! getNumInputChannels || getNumInputChannels() >= 2;
    for (int i = 0; i < audioTracks.size(); ++i)
    {
        auto& header = audioHeaders[(size_t) i];
        const bool show = hasAChoice || audioTracks[i].inputChannel.load() != 0;
        if (header.inputButton.isVisible() != show)
            header.setShowsInputButton (show);
    }
}

void TracksComponent::showInputMenu (int track)
{
    if (track < 0 || track >= audioTracks.size())
        return;

    const int available = getNumInputChannels ? getNumInputChannels() : 2;
    const int current = audioTracks[track].inputChannel.load();

    juce::PopupMenu menu;
    menu.addSectionHeader ("Record from");
    for (int channel = 0; channel < 2; ++channel)
    {
        juce::String label = "Input " + juce::String (channel + 1);
        if (channel >= available)
            label << " (your device has only " << available << (available == 1 ? " input)" : " inputs)");

        menu.addItem (label, channel < available && ! transport.isRecording, channel == current, [this, track, channel]
        {
            if (audioTracks[track].inputChannel.load() == channel)
                return;
            saveUndoState();
            audioTracks[track].inputChannel = channel;
            audioHeaders[(size_t) track].setInputChannel (channel);
            notifySongChanged();
        });
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&audioHeaders[(size_t) track].inputButton));
}
