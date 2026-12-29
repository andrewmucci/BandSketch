#include "MainComponent.h"
#include "SpeakerCheck.h"
#include "TopBarLayout.h"
#include "Theme.h"
#include "MidiExport.h"
#include "LeadIn.h"
#include "Loudness.h"
#include "MixCheck.h"
#include <optional>
#include "Mp3Writer.h"

MainComponent::MainComponent()
{
    // --- The top bar ---
    // Left: the File menu. Middle: transport and the position display. Right: audio settings.
    addAndMakeVisible (fileButton);
    fileButton.onClick = [this] { showFileMenu(); };
    fileButton.setTooltip ("New, Open, Save and Export");

    addAndMakeVisible (settingsButton);
    settingsButton.onClick = [this] { showAudioSettings(); };
    settingsButton.setTooltip ("Audio settings: your microphone, speakers and MIDI keyboard");

    tracksBody.onAddHarmony = [this] (const TracksComponent::HarmonyRequest& request) { addHarmony (request); };
    tracksBody.onExportMidiRegion = [this] (int index, const MidiRegion& region)
    {
        std::vector<MidiExport::Part> parts { { tracksBody.getInstrumentTrackName (index), { region }, tracksBody.isDrumTrack (index) } };
        chooseMidiFileAndWrite ("Export the region as a MIDI file", region.name.isNotEmpty() ? region.name : juce::String ("Region"),
                                std::move (parts), region.startBeat);
    };

    // Transport buttons.
    addAndMakeVisible (toStartButton);
    toStartButton.onClick = [this] { goToStart(); };
    toStartButton.setTooltip ("Go to the start (Enter)");

    addAndMakeVisible (playButton);
    playButton.onClick = [this] { togglePlay(); };
    playButton.setColours (Theme::play.darker (0.25f), Theme::text, juce::Colours::white);

    addAndMakeVisible (recordButton);
    recordButton.onClick = [this] { toggleRecord(); };
    recordButton.setColours (Theme::record, Theme::record, juce::Colours::white);
    recordButton.setTooltip ("Record on the highlighted track (R)");

    addAndMakeVisible (cycleButton);
    cycleButton.onClick = [this] { toggleCycle(); };
    cycleButton.setColours (Theme::cycle, Theme::textMuted, juce::Colour (0xff1a1a1a));
    cycleButton.setTooltip ("Cycle: loop a section (C). Drag along the top of the ruler to set where.");
    updateTransportButtons();

    // The position display: bar.beat, tempo (drag or double-click), time signature (click).
    addAndMakeVisible (positionDisplay);
    positionDisplay.onTempoChanged = [this] (double) { markSongChanged(); };
    tracksBody.getNumInputChannels = [this]
    {
        auto* device = deviceManager.getCurrentAudioDevice();
        if (device == nullptr)
            return 0;
        const int channels = device->getActiveInputChannels().countNumberOfSetBits();

        // A USB mic or a laptop's mic array is ONE microphone, even though Windows gives it
        // 2 channels (the same sound twice). Windows names those "Microphone (...)";
        // an interface's inputs are "Line (...)", "Analogue 1 + 2 (...)" and so on.
        if (device->getTypeName().startsWith ("Windows Audio")
             && deviceManager.getAudioDeviceSetup().inputDeviceName.startsWithIgnoreCase ("Microphone"))
            return juce::jmin (channels, 1);
        return channels;
    };
    positionDisplay.isTempoLocked = [this]
    {
        for (int i = 0; i < audioTracks.size(); ++i)
            if (audioTracks[i].hasRegions())
                return true;
        return false;
    };
    positionDisplay.onTimeSignatureChanged = [this] (int, int) { markSongChanged(); repaint(); };
    positionDisplay.onKeyChanged = [this] { markSongChanged(); }; // (pitch correction follows it: see updatePitchCorrection)
    positionDisplay.onSuggestKey = [this] { suggestSongKey(); };
    positionDisplay.onEditingFinished = [this] { grabKeyboardFocus(); };

    // Count-in: an on/off pill, right next to the click (in the position display).
    addAndMakeVisible (countInToggle);
    countInToggle.setClickingTogglesState (true);
    countInToggle.setWantsKeyboardFocus (false);
    countInToggle.setColour (juce::TextButton::buttonOnColourId, Theme::accent.withAlpha (0.85f));
    countInToggle.onClick = [this]
    {
        transport.countInEnabled = countInToggle.getToggleState();
        if (appSettings != nullptr)
            appSettings->setValue ("countIn", countInToggle.getToggleState());
    };
    countInToggle.setTooltip ("Count in: one bar of clicks before recording starts");

    addAndMakeVisible (tunerButton);
    tunerButton.setClickingTogglesState (true);
    tunerButton.setWantsKeyboardFocus (false);
    tunerButton.setColour (juce::TextButton::buttonOnColourId, Theme::accent.withAlpha (0.85f));
    tunerButton.setTooltip ("Tune your guitar (T)");
    tunerButton.onClick = [this] { showTuner (tunerButton.getToggleState()); };
    addChildComponent (tunerPanel);
    tunerPanel.onClose = [this] { showTuner (false); };

    addChildComponent (beatPanel);
    positionDisplay.getBeatNumbersMode = [this] { return (int) beatNumbersMode; };
    positionDisplay.onBeatNumbersModeChosen = [this] (int mode)
    {
        beatNumbersMode = BeatNumbers::modeFrom (mode);
        appSettings->setValue ("beatNumbers", mode);
        updateBeatPanel();
    };

    // --- Quantize (for the selected Piano region) ---
    // Each menu item's ID is the grid size in 1/1000ths of a beat (0 = Off),
    // or the strength in percent.
    addAndMakeVisible (regionLabel);
    regionLabel.setFont (juce::FontOptions (Theme::textLabel));
    regionLabel.setColour (juce::Label::textColourId, Theme::textMuted);

    addAndMakeVisible (quantizeMenu);
    quantizeMenu.addItem ("Quantize: Off", 1);
    quantizeMenu.addItem ("Quantize: 1/4", 1000);
    quantizeMenu.addItem ("Quantize: 1/8", 500);
    quantizeMenu.addItem ("Quantize: 1/16", 250);
    quantizeMenu.addItem ("Quantize: 1/8 triplet", 333);
    quantizeMenu.addItem ("Quantize: 1/16 triplet", 167);
    quantizeMenu.setWantsKeyboardFocus (false);
    quantizeMenu.onChange = [this] { applyQuantizeFromControls(); };

    addAndMakeVisible (strengthMenu);
    for (int percent : { 100, 75, 50, 25 })
        strengthMenu.addItem ("Strength: " + juce::String (percent) + "%", percent);
    strengthMenu.setSelectedId (100, juce::dontSendNotification);
    strengthMenu.setWantsKeyboardFocus (false);
    strengthMenu.onChange = [this] { applyQuantizeFromControls(); };

    // --- Timeline: the ruler, and the tracks inside a scrolling viewport ---
    addAndMakeVisible (ruler);
    addAndMakeVisible (foldAllButton);
    foldAllButton.onClick = [this]
    {
        tracksBody.setAllTracksFolded (! tracksBody.areAllTracksFolded());
        foldAllButton.setFolded (tracksBody.areAllTracksFolded());
    };
    addChildComponent (sectionStrip);
    sectionStrip.onMovePlayhead = [this] (double beat) { movePlayheadTo (beat); };
    sectionStrip.onCycleChanged = [this] { ruler.repaint(); markSongChanged(); };
    sectionStrip.onSectionsChanged = [this] { updateSectionStrip(); };
    addAndMakeVisible (addSectionsButton);
    addSectionsButton.setWantsKeyboardFocus (false);
    addSectionsButton.setTooltip ("Name the parts of your song (Intro, Verse, Chorus...), then move or copy a whole part at once");
    addSectionsButton.onClick = [this] { sectionStrip.showAddMenu (addSectionsButton.getScreenBounds()); };
    addAndMakeVisible (tracksViewport);
    tracksViewport.setViewedComponent (&tracksBody, false); // false = we own tracksBody, not the viewport
    tracksViewport.setScrollBarsShown (true, false);         // vertical scrolling only
    tracksViewport.setWantsKeyboardFocus (false);            // keep keyboard shortcuts going to MainComponent

    tracksBody.onSongChanged = [this]
    {
        markSongChanged();
        if (drummerShown)
            refreshDrummerPanel(); // (e.g. after undo: the settings and drums it shows)
    };
    ruler.onCycleChanged = [this] { markSongChanged(); };

    // Zooming: wheel on the ruler, Ctrl + wheel or pinch on the tracks. Scrolling:
    // a sideways swipe, Shift + wheel, or the scrollbar under the tracks.
    const auto wheelZoom = [this] (float x, float wheelAmount) { zoomAround (x, std::exp (wheelAmount * 2.0)); };
    const auto pinchZoom = [this] (float x, float scaleFactor) { zoomAround (x, scaleFactor); };
    const auto wheelScroll = [this] (float wheelAmount) { scrollTimelineBy (wheelAmount * 400.0f); };
    ruler.onZoom = wheelZoom;        tracksBody.onZoom = wheelZoom;
    ruler.onZoomBy = pinchZoom;      tracksBody.onZoomBy = pinchZoom;
    ruler.onScroll = wheelScroll;    tracksBody.onScroll = wheelScroll;

    addAndMakeVisible (timelineScrollBar);
    timelineScrollBar.setAutoHide (false);
    timelineScrollBar.addListener (this);
    addAndMakeVisible (zoomFitButton);
    zoomFitButton.setWantsKeyboardFocus (false);
    zoomFitButton.setTooltip ("Show the whole song (Z)");
    zoomFitButton.onClick = [this] { zoomToFit(); };

    // The mixer, and the button that switches to it (or press X).
    addChildComponent (mixer);
    mixer.onChanged = [this]
    {
        tracksBody.refreshHeaderControls();
        markSongChanged();
    };
    mixer.onSelect = [this] (int position)
    {
        const auto order = tracksBody.getTrackOrder();
        if (position >= 0 && position < (int) order.size())
            tracksBody.setRecordTrack (order[(size_t) position]);
        updateMixerStrips();
        updateSongStrip();
    };
    addChildComponent (songStrip);
    songStrip.onMove = [this] (double beat) { movePlayheadTo (beat); };
    addAndMakeVisible (mixerButton);
    mixerButton.setWantsKeyboardFocus (false);
    mixerButton.setTooltip ("Switch between the tracks and the mixer (X)");
    mixerButton.onClick = [this] { showMixer (! showingMixer); };

    // "Check my mix": a list beside the tracks (hidden until you ask for it).
    addChildComponent (mixCheckPanel);
    mixCheckPanel.onAction = [this] (const MixCheck::Finding& finding, MixCheckPanel::Action action, int moment)
    {
        followMixCheckFinding (finding, action, moment);
    };
    mixCheckPanel.onVolume = [this] (const MixCheck::Finding& finding, float volume) { setMixCheckVolume (finding, volume); };
    mixCheckPanel.onCheckAgain = [this] { checkMyMix(); };
    mixCheckPanel.onClose = [this] { closeMixCheck(); };

    // --- Smart Controls ---
    addAndMakeVisible (smartControls);
    smartControls.onKnobChanged = [this] { markSongChanged(); };
    smartControls.getOtherTracks = [this] { return getOtherTrackSounds(); };
    smartControls.onShowDrummer = [this] { drumsShowSound = false; shownSmartControlsTrack = -2; };

    // --- The Drummer ---
    addChildComponent (drummerPanel);
    smartControls.onPlay = drummerPanel.onPlay = [this] { showKeyboard (true); };
    drummerPanel.onChange = [this] (DrumGrooveSettings settings, bool fillIfEmpty)
    {
        const int index = getSelectedDrumTrack();
        if (index < 0)
            return;
        tracksBody.setDrummerSettings (index, settings);
        if (fillIfEmpty && ! tracksBody.hasDrummerPart (index))
            tracksBody.fillWithDrummer (index); // you picked a style: here are your drums
        refreshDrummerPanel();
        closeEditorIfItsRegionIsGone();
    };
    drummerPanel.onFill = [this]
    {
        if (const int index = getSelectedDrumTrack(); index >= 0)
        {
            tracksBody.fillWithDrummer (index);
            refreshDrummerPanel();
            closeEditorIfItsRegionIsGone();
        }
    };
    drummerPanel.onAddBars = [this] (int bars)
    {
        if (const int index = getSelectedDrumTrack(); index >= 0)
        {
            tracksBody.addDrummerBars (index, bars);
            refreshDrummerPanel();
            closeEditorIfItsRegionIsGone();
        }
    };
    drummerPanel.onShowSmartControls = [this] { drumsShowSound = true; shownSmartControlsTrack = -2; };
    tracksBody.onDrumsTrackAdded = [this]
    {
        // A new Drums track: open the Drummer, so you can pick a style straight away.
        drumsShowSound = false;
        shownSmartControlsTrack = -2;
        if (! smartControlsShown)
            showSmartControlsPanel (true);
    };

    // --- Piano Roll (double-click a MIDI region) ---
    addChildComponent (pianoRoll);
    pianoRoll.onCloseClicked = [this] { closePianoRoll(); };
    pianoRoll.onBeforeEdit = [this] { tracksBody.saveUndoState(); };
    pianoRoll.onEdited = [this] { markSongChanged(); tracksBody.repaint(); };
    pianoRoll.onPreviewNote = [this] (int noteNumber, int velocity) { previewNoteOn (pianoRoll.getShownTrack(), noteNumber, velocity); };
    pianoRoll.onSwitchToStepSequencer = [this]
    {
        if (auto* track = pianoRoll.getShownTrack())
            openStepSequencer (*track, pianoRoll.getShownRegionId(), pianoRoll.getTrackName());
    };

    // --- Step Sequencer ---
    addChildComponent (stepSequencer);
    stepSequencer.onCloseClicked = [this] { closePianoRoll(); };
    stepSequencer.onBeforeEdit = [this] { tracksBody.saveUndoState(); };
    stepSequencer.onEdited = [this] { markSongChanged(); tracksBody.repaint(); };
    stepSequencer.onPreviewNote = [this] (int noteNumber, int velocity) { previewNoteOn (stepSequencer.getShownTrack(), noteNumber, velocity); };
    stepSequencer.onSwitchToPianoRoll = [this]
    {
        if (auto* track = stepSequencer.getShownTrack())
            openPianoRoll (*track, stepSequencer.getShownRegionId(), stepSequencer.getTrackName());
    };

    // Double-click a region: drum tracks open in the Step Sequencer, everything else in the Piano Roll.
    tracksBody.onMidiRegionDoubleClicked = [this] (MidiTrack& track, int regionId, const juce::String& name)
    {
        bool isDrumTrack = false;
        for (int index = 0; index < instrumentTracks.size(); ++index)
            if (&instrumentTracks[index].midi == &track)
                isDrumTrack = instrumentTracks[index].builtIn.load() == InstrumentTrack::drumsSound;

        if (isDrumTrack)
            openStepSequencer (track, regionId, name);
        else
            openPianoRoll (track, regionId, name);
    };
    tracksBody.onStepPatternCreated = [this] (MidiTrack& track, int regionId, const juce::String& name)
    {
        openStepSequencer (track, regionId, name);
    };
    tracksBody.onTracksRearranged = [this] { shownSmartControlsTrack = -2; }; // show the right track's knobs
    tracksBody.onFilesDropped = [this] (juce::Array<juce::File> files, int track, double beat) { importFiles (files, track, beat); };
    tracksBody.onMidiFilesDropped = [this] (juce::Array<juce::File> files, int index, double beat) { importMidiFiles (files, index, beat); };

    // --- Status ---
    statusLabel.setFont (juce::FontOptions (Theme::textBody));
    statusLabel.setJustificationType (juce::Justification::centredLeft);
    statusLabel.setColour (juce::Label::textColourId, Theme::textMuted);
    addAndMakeVisible (statusLabel);

    addAndMakeVisible (deviceStatus);
    deviceStatus.onClick = [this] { showAudioSettings(); };
    deviceStatus.onNoMidiClick = [this] { showKeyboard (! keyboardShown); };
    addChildComponent (keyboardPanel);
    keyboardPanel.onClose = [this] { showKeyboard (false); };
    keyboardPanel.onNote = [this] (int note, int velocity)
    {
        // Exactly like a MIDI keyboard's notes, stamped with when you pressed the key.
        auto message = velocity > 0 ? juce::MidiMessage::noteOn (1, note, (juce::uint8) velocity) : juce::MidiMessage::noteOff (1, note);
        message.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001);
        handleIncomingMidiMessage (nullptr, message);
    };

    // Smart Controls: shown or tucked away (B), remembered between sessions.
    addAndMakeVisible (smartControlsButton);
    smartControlsButton.setWantsKeyboardFocus (false);
    smartControlsButton.setClickingTogglesState (true);
    smartControlsButton.setColour (juce::TextButton::buttonOnColourId, Theme::raisedDown);
    smartControlsButton.setTooltip ("Show or hide the Smart Controls (B)");
    smartControlsButton.onClick = [this] { showSmartControlsPanel (smartControlsButton.getToggleState()); };

    addChildComponent (shortcutOverlay); // (on top of everything; shown by the ? key)

    midiCollector.reset (48000.0); // a safe default; updated with the real rate in prepareToPlay()
    previewCollector.reset (48000.0);

    setWantsKeyboardFocus (true);
    setSize (1100, 880);

    // Load our settings file (it's created automatically the first time).
    juce::PropertiesFile::Options options;
    options.applicationName = "BandSketch";
    options.folderName = "BandSketch";
    options.filenameSuffix = ".settings";
    appSettings = std::make_unique<juce::PropertiesFile> (options);
    countInToggle.setToggleState (appSettings->getBoolValue ("countIn", true), juce::dontSendNotification);
    smartControlsShown = appSettings->getBoolValue ("showSmartControls", true);
    beatNumbersMode = BeatNumbers::modeFrom (appSettings->getIntValue ("beatNumbers", 0));
    // Interface size: yours if you've picked one. Otherwise 125% on a big screen
    // (where 100% looks small), 100% on smaller ones (laptops, where Windows
    // usually enlarges everything already).
    {
        double size = 1.0;
        if (appSettings->containsKey ("interfaceSize"))
            size = appSettings->getDoubleValue ("interfaceSize", 1.0);
        else if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            if (display->userBounds.getWidth() >= 1800.0f && display->userBounds.getHeight() >= 1000.0f)
                size = 1.25;
        juce::Desktop::getInstance().setGlobalScaleFactor ((float) size);
    }
    smartControlsButton.setToggleState (smartControlsShown, juce::dontSendNotification);
    transport.countInEnabled = countInToggle.getToggleState();

    // Open the audio device: 2 input channels (mic), 2 output channels.
    // If you picked a device last time, reuse it. Otherwise use the Windows default.
    const auto savedAudioState = appSettings->getXmlValue ("audioDeviceState");
    setAudioChannels (2, 2, savedAudioState.get());
    rememberAudioDeviceLists(); // (so we can tell when something new is plugged in)
    deviceManager.addChangeListener (this);

    // Plug-and-play MIDI: switch on every connected MIDI input, and listen to all of them.
    // (An empty identifier {} means "every enabled MIDI input".)
    enableAllMidiInputs();
    deviceManager.addMidiInputDeviceCallback ({}, this);

    // If a keyboard gets plugged in later, switch it on too.
    midiDeviceListConnection = juce::MidiDeviceListConnection::make ([this]
    {
        enableAllMidiInputs();
        updateStatusText();
    });

    updateStatusText();

    // Reopen the song you had open last time (if it's still there).
    const juce::File lastSong (appSettings->getValue ("lastSongFile"));
    // The instrument you pick from a track's menu becomes the Piano for new songs
    // (but not a drum kit: picking drums for a Drums track doesn't change the Piano).
    tracksBody.getDefaultKeyboardInstrument = [this] { return getDefaultPianoInstrument(); };
    tracksBody.getSongSamplersFolder = [this] { return getSamplersFolder(); };

    // Samplers made in a song that was never saved are left over in Recordings\Samplers:
    // no song uses them, so they go to the Recycle Bin (you can restore them from there).
    // (Not if there's work to recover: an unsaved song's samplers live there.)
    if (const auto leftovers = SongFile::getRecordingsFolder().getChildFile ("Samplers");
        leftovers.isDirectory() && ! getRecoveryFile().existsAsFile())
        leftovers.moveToTrash();
    tracksBody.onInstrumentChosen = [this] (const juce::String& choice)
    {
        if (InstrumentTrack::isDrumKit (choice) || choice.startsWith (InstrumentTrack::songSamplerPrefix))
            return; // (drums, and samplers that belong to one song, don't count)
        appSettings->setValue ("defaultPianoInstrument", choice);
        appSettings->saveIfNeeded();
    };

    // A song given on the command line opens instead (e.g. BandSketch.exe "C:\...\My Song.bandsketch").
    // --dont-remember: don't make it the "last song" (for testing with a copy).
    juce::File songToOpen = lastSong;
    for (const auto& argument : juce::JUCEApplicationBase::getCommandLineParameterArray())
    {
        if (argument == "--dont-remember")
            dontRememberSongs = true;
        else if (argument.startsWith ("--autosave-every="))
            autosaveEvery = (juce::uint32) juce::jmax (1, argument.fromFirstOccurrenceOf ("=", false, false).getIntValue()) * 1000;
        else if (juce::File::isAbsolutePath (argument.unquoted()) && argument.unquoted().endsWithIgnoreCase (".bandsketch"))
            songToOpen = juce::File (argument.unquoted());
    }

    if (songToOpen.existsAsFile() && (songToOpen != lastSong || appSettings->getValue ("lastSongFile").isNotEmpty()))
        loadSongFrom (songToOpen);
    else
        tracksBody.chooseInstrument (0, getDefaultPianoInstrument(), false);

    startTimerHz (30);
    lastAutosaveTime = juce::Time::getMillisecondCounter();

    // A recovery copy left over: BandSketch didn't close properly last time.
    // Otherwise: has your interface got its own (ASIO) driver we haven't offered yet?
    juce::MessageManager::callAsync ([safeThis = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safeThis == nullptr)
            return;
        if (safeThis->getRecoveryFile().existsAsFile())
            safeThis->offerToRecover();
        else
            safeThis->useAsioDriverIfAvailable();
    });
}

MainComponent::~MainComponent()
{
    stopTimer();
    if (pitchThread.joinable())
        pitchThread.join(); // (a recording being pitch-corrected: at most a second or two)
    if (keyThread.joinable())
        keyThread.join();   // (listening for the song's key: a few seconds at most)
    removeRecoveryCopy (false); // a normal close: nothing to recover next time
    deviceManager.removeMidiInputDeviceCallback ({}, this);
    deviceManager.removeChangeListener (this);
    shutdownAudio(); // always close the audio device before we're destroyed
}

//==============================================================================
// Audio

void MainComponent::prepareToPlay (int samplesPerBlockExpected, double sampleRate)
{
    // Called before audio starts (and again if you change the audio device).
    currentSampleRate = sampleRate;
    metronome.prepare (sampleRate);

    midiCollector.reset (sampleRate);
    previewCollector.reset (sampleRate);
    previewMidiBlock.ensureSize (1024);
    liveMidiBlock.ensureSize (2048); // reserve space up front
    trackMidi.ensureSize (4096);
    juce::ignoreUnused (samplesPerBlockExpected);

    recorder.prepare (sampleRate); // reserves memory for up to 5 minutes of recording
    pitchDetector.prepare (sampleRate);

    // A stereo scratch buffer each track is made in, then the track effects.
    const int maxBlock = juce::jmax (samplesPerBlockExpected * 2, 4096);
    trackBuffer.setSize (2, maxBlock);
    for (auto& track : instrumentTracks.tracks)
    {
        track.prepareBuiltIns (sampleRate);
        track.sfz.prepare (sampleRate, samplesPerBlockExpected);
        track.effects.prepare (sampleRate, maxBlock);
    }
    for (auto& track : audioTracks.tracks)
        track.effects.prepare (sampleRate, maxBlock);
}

void MainComponent::getNextAudioBlock (const juce::AudioSourceChannelInfo& bufferToFill)
{
    ++audioBlocks; // (the device is working: see SoundWatch.h)

    // Export is using the instruments and effects right now? Then play silence
    // (TRY to lock: the audio thread must never wait).
    const juce::SpinLock::ScopedTryLockType engine (engineLock);
    if (! engine.isLocked())
    {
        bufferToFill.clearActiveBufferRegion();
        return;
    }

    // Measuring the recording delay (Audio Settings)? Then only its clicks play.
    if (latencyMeasurer.isActive())
    {
        latencyMeasurer.process (*bufferToFill.buffer, bufferToFill.startSample, bufferToFill.numSamples);
        return;
    }

    // Cycle: if the cycle's end falls INSIDE this block, split the block there:
    // play up to the end, jump back to the start, and play the rest. That way
    // the loop is exact to the sample, not just to the nearest block.
    // (Recording ignores the cycle, unless it's loop recording.)
    const double cycleEnd = transport.cycleEnd;
    if (transport.isPlaying && wasPlaying && (! transport.isRecording || transport.loopRecording) && transport.cycleEnabled
         && cycleEnd > transport.cycleStart && songPositionInBeats < cycleEnd)
    {
        const double samplesPerBeat = transport.getSamplesPerBeat (currentSampleRate);
        const int samplesToEnd = (int) std::ceil ((cycleEnd - songPositionInBeats) * samplesPerBeat - 1.0e-6);

        if (samplesToEnd <= 0)
            transport.jumpRequest = transport.cycleStart.load(); // right at the end already (rounding)
        else if (samplesToEnd < bufferToFill.numSamples)
        {
            processBlock (juce::AudioSourceChannelInfo (bufferToFill.buffer, bufferToFill.startSample, samplesToEnd));
            transport.jumpRequest = transport.cycleStart.load();
            processBlock (juce::AudioSourceChannelInfo (bufferToFill.buffer, bufferToFill.startSample + samplesToEnd,
                                                        bufferToFill.numSamples - samplesToEnd));
            clipPreview.addTo (*bufferToFill.buffer, bufferToFill.startSample, bufferToFill.numSamples, currentSampleRate);
            return;
        }
    }

    processBlock (bufferToFill);
    clipPreview.addTo (*bufferToFill.buffer, bufferToFill.startSample, bufferToFill.numSamples, currentSampleRate);
}

void MainComponent::processBlock (const juce::AudioSourceChannelInfo& bufferToFill)
{
    auto& buffer = *bufferToFill.buffer;
    const int startSample = bufferToFill.startSample;
    const int numSamples = bufferToFill.numSamples;

    const bool playing = transport.isPlaying;
    const bool recording = transport.isRecording;
    const int recordTrack = recordingTrackIndex;
    const bool recordingPiano = recording && TrackLayout::isInstrumentTrack (recordTrack); // (any instrument track)
    const bool recordingAudio = recording && ! recordingPiano;

    // How many samples make one beat, e.g. 120 BPM at 48000 Hz = 24000 samples per beat.
    const double samplesPerBeat = transport.getSamplesPerBeat (currentSampleRate);
    const double beatsPerSample = 1.0 / samplesPerBeat;

    // --- Start, stop, or jump ---
    bool releasePianoNotes = false; // the instrument tracks must let go of any keys they're holding

    if (playing && ! wasPlaying)
    {
        metronome.reset();
        transport.jumpRequest = -1.0;
        songPositionInBeats = transport.startPosition;

        if (recording)
        {
            // Count-in: start one bar early, so you get a bar of clicks before recording begins.
            if (transport.countInEnabled)
                songPositionInBeats -= transport.getQuarterNotesPerBar();

            if (recordingPiano)
                midiRecorder.startRecording (transport.recordStartPosition, transport.recordStartPosition - songPositionInBeats);
            else
                recorder.startRecording (recordLatencySamples);
        }
    }
    else if (playing)
    {
        // Did you click the ruler while playing?
        const double jump = transport.jumpRequest.exchange (-1.0);
        if (jump >= 0.0 && recording && transport.loopRecording)
        {
            // Loop recording: back to the cycle's start for the next pass. (The mic
            // keeps recording without a break; we just count the passes.)
            songPositionInBeats = jump;
            transport.loopPass = transport.loopPass + 1;
            metronome.reset();
            releasePianoNotes = true;
        }
        else if (jump >= 0.0 && ! recording)
        {
            songPositionInBeats = jump;
            metronome.reset();
            releasePianoNotes = true;
        }
    }
    else if (wasPlaying)
    {
        releasePianoNotes = true; // just stopped
    }
    wasPlaying = playing;

    if (! (playing && recording))
    {
        recorder.finishRecording();     // these do nothing unless
        midiRecorder.finishRecording(); // a recording was in progress
    }

    // Which input do we listen to? The record track's (In 1 / In 2 on its header).
    const int listenChannel = juce::jlimit (0, juce::jmax (0, buffer.getNumChannels() - 1), monitoredInputChannel.load());

    // --- Mic level for the meter (always, so you can check your mic before recording) ---
    if (buffer.getNumChannels() > 0)
        micInputLevel = buffer.getMagnitude (listenChannel, startSample, numSamples);

    // --- The tuner hears the mic too, while it's showing ---
    if (tunerListening && buffer.getNumChannels() > 0)
        pitchDetector.pushSamples (buffer.getReadPointer (listenChannel, startSample), numSamples);

    // --- 1. RECORD the mic ---
    // Right now the buffer holds the microphone's sound (channel 0), so grab it
    // before we clear the buffer. The count-in is recorded too (as the take's lead-in),
    // so a word sung a moment early isn't lost.
    if (playing && recordingAudio && buffer.getNumChannels() > 0)
    {
        const double beatsUntilRecordStart = transport.recordStartPosition - songPositionInBeats;
        const int countInSamples = juce::jlimit (0, numSamples, (int) std::ceil (beatsUntilRecordStart * samplesPerBeat - 1.0e-6));

        const int channel = juce::jlimit (0, buffer.getNumChannels() - 1, recordInputChannel.load());
        recorder.recordSamples (buffer.getReadPointer (channel, startSample), numSamples, countInSamples);
    }

    // If we left the mic sound in the buffer you'd hear yourself late in the headphones
    // (and maybe feedback). So we start from silence and ADD the sounds we want.
    bufferToFill.clearActiveBufferRegion();

    // --- 2. The piano: your keyboard (always live), plus the Piano track's regions ---
    liveMidiBlock.clear();
    midiCollector.removeNextBlockOfMessages (liveMidiBlock, numSamples);
    previewMidiBlock.clear();
    previewCollector.removeNextBlockOfMessages (previewMidiBlock, numSamples);

    if (playing && recordingPiano)
    {
        // Record the keys you play. You play in time with what you HEAR, which
        // reaches your ears a little late, so we move each key back by that delay.
        const double latencyBeats = midiRecordLatencySamples.load() / samplesPerBeat;

        // Loop recording: each pass is stored after the last one ("unwrapped"), so
        // pass 2's notes come after pass 1's. They're split into takes when you stop.
        const double passOffset = transport.loopRecording ? transport.loopPass * loopRecordLength : 0.0;

        for (const auto metadata : liveMidiBlock)
        {
            const auto message = metadata.getMessage();
            const double beat = songPositionInBeats + passOffset + metadata.samplePosition / samplesPerBeat - latencyBeats;
            if (beat < transport.recordStartPosition - midiRecorder.getLeadIn())
                continue; // before the count-in even started

            if (message.isNoteOnOrOff())
                midiRecorder.addKey (beat, message.getNoteNumber(), message.isNoteOn() ? message.getVelocity() : 0);
            else if (message.isSustainPedalOn() || message.isSustainPedalOff())
                midiRecorder.addKey (beat, MidiNote::sustainPedal, message.isSustainPedalOn() ? 127 : 0);
        }

        midiRecorder.setCurrentBeat (songPositionInBeats + passOffset + numSamples / samplesPerBeat);
    }

    // Your keyboard plays the selected instrument track (or, while recording, the one being recorded).
    const int liveInstrument = recordingPiano ? TrackLayout::instrumentIndex (recordTrack) : liveInstrumentIndex.load();

    mixTracks (buffer, startSample, numSamples, liveMidiBlock, liveInstrument, releasePianoNotes,
               songPositionInBeats, samplesPerBeat, playing,
               recording && ! transport.layering ? recordTrack : noTrack, // (in layers: keep hearing what's there)
               transport.recordStartPosition.load());

    if (! playing)
    {
        // Stopped: the playhead waits where you last started (or clicked).
        songPositionInBeats = transport.startPosition;
        transport.currentPosition = songPositionInBeats;
        metronome.reset();
        return;
    }

    // --- 4. The metronome (no effects on it) ---
    if (transport.clickEnabled)
        metronome.render (buffer, startSample, numSamples, songPositionInBeats, beatsPerSample,
                          transport.timeSigNumerator.load(), transport.timeSigDenominator.load(),
                          recording && quietClick ? transport.recordStartPosition.load() : std::numeric_limits<double>::infinity());

    // Move the song forward by the length of this block.
    songPositionInBeats += beatsPerSample * numSamples;
    transport.currentPosition = songPositionInBeats;
}

//==============================================================================
// Mixing: the Piano and every audio track, each through its own Smart Controls.
// Used by the audio thread, and by Export (which renders the song much faster
// than real time while the live audio waits).
//
// liveMidi goes to instrument track `liveInstrument` only (-1 = none).
// releaseNotes: let go of every note the tracks are playing (stop, or a jump).
// silentFromTrack / silentFromBeat: while recording, the track being recorded on
// plays only up to where the new take starts.

void MainComponent::mixTracks (juce::AudioBuffer<float>& buffer, int startSample, int numSamples,
                               const juce::MidiBuffer& liveMidi, int liveInstrument, bool releaseNotes,
                               double songPosition, double samplesPerBeat,
                               bool playing, int silentFromTrack, double silentFromBeat)
{
    // Each track is made in its own scratch buffer, sent through that track's
    // effects (the Smart Controls), and then added to the output.
    // Pan: turning right turns the left side down (and the other way round),
    // so the middle stays at full volume.
    const auto mixTrackIntoOutput = [&] (float pan)
    {
        const bool stereoOut = buffer.getNumChannels() >= 2;
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        {
            const float panGain = ! stereoOut ? 1.0f : channel == 0 ? juce::jmin (1.0f, 1.0f - pan) : juce::jmin (1.0f, 1.0f + pan);
            buffer.addFrom (channel, startSample, trackBuffer, juce::jmin (channel, 1), 0, numSamples, panGain);
        }
    };

    if (numSamples > trackBuffer.getNumSamples())
        return; // (never happens: the scratch buffer is made bigger than any block)

    // Volume automation: slide smoothly from the curve's level at the start of
    // this block to its level at the end (blocks are a few milliseconds long).
    const auto applyAutomation = [&] (const TrackAutomation& automation)
    {
        if (! automation.isActive())
            return;
        const float startLevel = automation.valueAt (songPosition);
        const float endLevel = playing ? automation.valueAt (songPosition + numSamples / samplesPerBeat) : startLevel;
        trackBuffer.applyGainRamp (0, numSamples, startLevel, endLevel);
    };

    // Mute and Solo: if ANY track is soloed, only soloed tracks are heard.
    // A muted track still runs (so it's ready the moment you unmute); we just don't add it to the mix.
    bool anySolo = false;
    for (int index = 0; index < instrumentTracks.size(); ++index)
        anySolo = anySolo || instrumentTracks[index].midi.soloed.load();
    for (int track = 0; track < audioTracks.size(); ++track)
        anySolo = anySolo || audioTracks[track].soloed.load();

    const auto isHeard = [anySolo] (bool muted, bool soloed) { return ! muted && (soloed || ! anySolo); };

    // Instrument tracks.
    const bool liveSwitched = liveInstrument != lastLiveInstrument;

    for (int index = 0; index < instrumentTracks.size(); ++index)
    {
        auto& track = instrumentTracks[index];

        // This track's notes for this block: your keyboard (if it's the live track),
        // plus its regions on the timeline.
        trackMidi.clear();
        if (index == liveInstrument)
            trackMidi.addEvents (liveMidi, 0, numSamples, 0);

        for (const auto metadata : previewMidiBlock) // the Piano Roll's preview notes for this track
            if (metadata.getMessage().getChannel() == index + 1)
                trackMidi.addEvent (metadata.getMessage(), metadata.samplePosition);

        if (liveSwitched && index == lastLiveInstrument)
        {
            // You switched tracks: let go of the keys you were holding on this one.
            for (int key = 0; key < 128; ++key)
                if (liveKeysDown[(size_t) key])
                    trackMidi.addEvent (juce::MidiMessage::noteOff (1, key), 0);
            if (livePedalDown)
                trackMidi.addEvent (juce::MidiMessage::controllerEvent (1, 64, 0), 0);
        }

        if (releaseNotes)
            track.midi.releaseAllNotes (trackMidi);

        if (playing)
            track.midi.addPlayback (trackMidi, numSamples, songPosition, samplesPerBeat,
                                    silentFromTrack == TrackLayout::instrumentTrack (index) ? silentFromBeat
                                                                                             : std::numeric_limits<double>::max());

        // The chosen SFZ instrument plays the notes; if none is loaded, the
        // chosen built-in sound does (Simple Keys, the 808...).
        trackBuffer.clear (0, numSamples);
        int engine = InstrumentTrack::sfzSound;
        if (! track.sfz.render (trackBuffer, 0, numSamples, trackMidi))
        {
            engine = track.builtIn.load();
            track.renderBuiltIn (engine, trackBuffer, numSamples, trackMidi);
        }
        else if (track.borrowsCowbell.load())
            track.drums.render (trackBuffer, 0, numSamples, trackMidi, DrumMachine808::cowbell, InstrumentTrack::borrowedCowbellLevel);
        else
            track.drums.allNotesOff(); // (you changed kits: don't leave half a cowbell for later)

        if (engine != track.lastEngine)
        {
            // Switched instruments: silence any notes left on the built-in ones.
            track.silenceBuiltIns();
            track.lastEngine = engine;
        }

        trackBuffer.applyGain (0, numSamples, track.volume.load());
        applyAutomation (track.volumeAutomation);
        track.effects.process (trackBuffer, numSamples, samplesPerBeat);

        if (isHeard (track.midi.muted, track.midi.soloed))
        {
            mixTrackIntoOutput (track.pan.load());
            track.outputLevel = trackBuffer.getMagnitude (0, numSamples);
        }
        else
        {
            track.outputLevel = 0.0f;
        }
    }

    // Remember which keys you're holding on the live track.
    if (liveSwitched)
    {
        liveKeysDown.fill (false);
        livePedalDown = false;
        lastLiveInstrument = liveInstrument;
    }

    for (const auto metadata : liveMidi)
    {
        const auto message = metadata.getMessage();
        if (message.isNoteOnOrOff())
            liveKeysDown[(size_t) message.getNoteNumber()] = message.isNoteOn();
        else if (message.isSustainPedalOn() || message.isSustainPedalOff())
            livePedalDown = message.isSustainPedalOn();
    }

    // Every audio track's regions.
    // While recording, the track being recorded on plays only up to where the new
    // take starts (handy during the count-in). The OTHER tracks play normally, so
    // you can record along with them. (Even when stopped we still run the effects,
    // so echoes and reverb fade out naturally instead of freezing.)
    for (int track = 0; track < audioTracks.size(); ++track)
    {
        trackBuffer.clear (0, numSamples);

        if (playing)
            audioTracks[track].addPlayback (trackBuffer, 0, numSamples, songPosition, samplesPerBeat, currentSampleRate,
                                            track == silentFromTrack ? silentFromBeat : std::numeric_limits<double>::max());

        auto& audioTrack = audioTracks[track];
        applyAutomation (audioTrack.volumeAutomation);
        audioTrack.effects.process (trackBuffer, numSamples, samplesPerBeat);
        if (isHeard (audioTrack.muted, audioTrack.soloed))
        {
            mixTrackIntoOutput (audioTrack.pan.load());
            audioTrack.outputLevel = trackBuffer.getMagnitude (0, numSamples);
        }
        else
        {
            audioTrack.outputLevel = 0.0f;
        }
    }

    // The Master fader: the whole mix, louder or quieter.
    buffer.applyGain (startSample, numSamples, masterVolume.load());
    float masterPeak = 0.0f;
    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        masterPeak = juce::jmax (masterPeak, buffer.getMagnitude (channel, startSample, numSamples));
    masterLevel = masterPeak;
}

void MainComponent::releaseResources()
{
}

//==============================================================================
// MIDI

void MainComponent::enableAllMidiInputs()
{
    for (const auto& device : juce::MidiInput::getAvailableDevices())
        if (! deviceManager.isMidiInputDeviceEnabled (device.identifier))
            deviceManager.setMidiInputDeviceEnabled (device.identifier, true);
}

void MainComponent::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message)
{
    // IMPORTANT: this runs on the MIDI thread, not the UI thread, so we must NOT
    // touch labels or buttons here. We just store the numbers; the timer shows them.

    // Post the message to the audio thread's mailbox so the piano plays it.
    midiCollector.addMessageToQueue (message);

    if (message.isNoteOn())
    {
        lastNoteNumber = message.getNoteNumber();
        lastVelocity = message.getVelocity();
        ++noteOnCount;
    }
}

//==============================================================================
// Transport

void MainComponent::togglePlay()
{
    if (! transport.isPlaying && soundWatch.isLost())
    {
        showStatusMessage ("No sound right now. BandSketch is reconnecting...");
        return;
    }

    transport.isRecording = false;
    transport.isPlaying = ! transport.isPlaying;
    updateTransportButtons();
}

void MainComponent::toggleRecord()
{
    if (transport.isPlaying)
    {
        togglePlay(); // pressing Record while playing/recording stops everything
        return;
    }

    if (soundWatch.isLost())
    {
        showStatusMessage ("Can't record right now. BandSketch is reconnecting the sound...");
        return;
    }

    // A new audio device we've never measured? Offer to measure it first (once).
    if (offerToMeasureBeforeRecording())
        return;

    // Measure how late the recording will be (see AudioRecorder.h), so it lines up with the click.
    if (auto* device = deviceManager.getCurrentAudioDevice())
    {
        // What Windows reports, plus the fix for these devices (measured in Audio Settings).
        const auto fixSamples = juce::roundToInt (getRecordingDelayFixMs() * device->getCurrentSampleRate() / 1000.0);
        recordLatencySamples = juce::jmax (0, device->getInputLatencyInSamples() + device->getOutputLatencyInSamples() + fixSamples);

        // For MIDI: the click reaches your ears after the output delay, and your keys
        // reach the audio thread about one audio block after you press them.
        midiRecordLatencySamples = device->getOutputLatencyInSamples() + device->getCurrentBufferSizeSamples();
    }

    // The take goes on the highlighted (record) track, starting where the playhead is.
    recordingTrackIndex = tracksBody.getRecordTrackIndex();
    if (! TrackLayout::isInstrumentTrack (recordingTrackIndex))
        recordInputChannel = audioTracks[recordingTrackIndex].inputChannel.load(); // its In 1 / In 2

    // Cycle on? Then it's LOOP recording: start at the cycle's start and keep
    // going round; every pass becomes a take you can pick from afterwards.
    const bool loop = transport.cycleEnabled && transport.cycleEnd > transport.cycleStart;
    if (loop)
    {
        transport.startPosition = transport.cycleStart.load();
        transport.currentPosition = transport.cycleStart.load();
        loopRecordLength = transport.cycleEnd - transport.cycleStart;
    }
    transport.loopRecording = loop;

    // On an instrument track, each pass adds to the loop instead (see LayerRecording.h).
    transport.layering = loop && TrackLayout::isInstrumentTrack (recordingTrackIndex);
    if (transport.layering)
    {
        layers.start (instrumentTracks[TrackLayout::instrumentIndex (recordingTrackIndex)].midi.getRegions(),
                      transport.cycleStart, loopRecordLength, "Take " + juce::String (takeNumber + 1));
        layersShown = -1;
    }
    pianoRoll.setEnabled (! transport.layering); // (no editing the notes while more are being added)
    stepSequencer.setEnabled (! transport.layering);
    transport.loopPass = 0;
    transport.recordStartPosition = transport.startPosition.load();

    // Recording with just the computer? Then the mic hears its speakers: the click only
    // counts you in, and the big beat numbers take over.
    const auto devices = deviceManager.getAudioDeviceSetup();
    const bool recordingAudio = ! TrackLayout::isInstrumentTrack (recordingTrackIndex);
    noHeadphones = recordingAudio && SpeakerCheck::isRecordingWithoutHeadphones (devices.inputDeviceName, devices.outputDeviceName);
    quietClick = BeatNumbers::shouldQuietClick (beatNumbersMode, { true, recordingAudio, noHeadphones });

    // Order matters: set isRecording BEFORE isPlaying, so the audio thread never
    // sees "playing" without also seeing "recording".
    transport.isRecording = true;
    transport.isPlaying = true;
    updateTransportButtons();
}

void MainComponent::goToStart()
{
    transport.startPosition = 0.0;

    if (transport.isPlaying)
    {
        if (! transport.isRecording)
            transport.jumpRequest = 0.0;
    }
    else
    {
        transport.currentPosition = 0.0;
    }
}

void MainComponent::updateTransportButtons()
{
    const bool playing = transport.isPlaying;
    const bool recording = transport.isRecording;

    // Play turns green and shows Stop while playing; Record fills red while recording.
    playButton.setIcon (playing ? IconButton::Icon::stop : IconButton::Icon::play);
    playButton.setToggleState (playing, juce::dontSendNotification);
    playButton.setTooltip (playing ? "Stop (Space)" : "Play (Space)");
    recordButton.setToggleState (recording, juce::dontSendNotification);
    updateTopBar();
    updateBeatPanel();
}

void MainComponent::updateBeatPanel()
{
    const bool recordingAudio = transport.isRecording && ! TrackLayout::isInstrumentTrack (recordingTrackIndex);
    const BeatNumbers::Situation now { transport.isPlaying, recordingAudio, noHeadphones };
    quietClick = BeatNumbers::shouldQuietClick (beatNumbersMode, now);

    if (transport.isRecording)
        beatPanel.setTrackName (recordingAudio ? audioTracks[recordingTrackIndex].name
                                               : instrumentTracks[TrackLayout::instrumentIndex (recordingTrackIndex)].name);

    if (const bool show = BeatNumbers::shouldShow (beatNumbersMode, now); show != beatPanelShown)
    {
        beatPanelShown = show;
        resized();
    }
}

void MainComponent::addFinishedTakeToTimeline()
{
    if (! recorder.takeNeedsSaving())
        return;

    // Loop recording: work out how many passes ("takes") there were. A last pass
    // shorter than a beat doesn't count (you just stopped a moment late).
    const bool loop = transport.loopRecording;
    const double samplesPerBeat = transport.getSamplesPerBeat (recorder.getSampleRate());
    const auto spacing = (juce::int64) std::llround (loopRecordLength * samplesPerBeat);
    const auto recorded = recorder.getLengthInSamples();
    int passes = 1;
    if (loop && spacing > 0)
    {
        passes = (int) (recorded / spacing);
        if (recorded - passes * spacing >= (juce::int64) samplesPerBeat)
            ++passes; // a partial last pass, long enough to keep (padded with silence)
        passes = juce::jmax (1, passes);
    }

    const auto clip = recorder.createClip (loop ? passes * spacing : 0);
    if (clip == nullptr)
        return;

    // Put the new take on its track as a region, where the recording started.
    // Older takes underneath it get trimmed or split around it.
    const int trackIndex = recordingTrackIndex;

    AudioRegion region;
    region.name = "Take " + juce::String (++takeNumber);
    region.clip = clip;
    region.startBeat = transport.recordStartPosition;
    region.clipOffset = recorder.getLeadInSamples(); // the count-in is in there too: drag the left edge out to hear it
    region.length = clip->getLength() - region.clipOffset;

    if (loop && spacing > 0)
    {
        // One cycle long, showing the LAST pass (usually your best); the others are a right-click away.
        region.length = juce::jmin (spacing, region.length);
        for (int pass = 0; pass < passes; ++pass)
            region.takes.push_back ({ clip, pass * spacing });
        region.currentTake = 0;
        region.chooseTake (passes - 1);
    }

    // Recording over a region doesn't throw it away: what was there becomes the
    // earlier takes of the new region (right-click it to switch between them).
    region = AudioTrack::keepOverlapsAsTakes (audioTracks[trackIndex].getRegions(), region, transport.bpm);

    tracksBody.saveUndoState(); // so Ctrl+Z can take the recording back off the timeline
    audioTracks[trackIndex].addRegionOnTop (region, transport.bpm);

    // "Sounds fine" was about the recordings you had then: Check My Mix judges a new one afresh.
    auto& onPurpose = mixCheckOnPurpose[audioTracks[trackIndex].id];
    onPurpose.removeString (MixCheck::getTopicName (MixCheck::Finding::Topic::clipped));
    onPurpose.removeString (MixCheck::getTopicName (MixCheck::Finding::Topic::recordedQuietly));

    // Also save it to a WAV file straight away, so it's never lost: into the
    // song's Audio folder if the song has been saved, otherwise into Recordings
    // (it gets copied into the song's folder when you save the song).
    const auto fileName = currentSongFile.existsAsFile()
                              ? region.name
                              : region.name + " " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S");
    const auto file = clip->saveToWavFile (getRecordingsFolder(), fileName);

    tracksBody.getAudioHeader (trackIndex)
        .setDescription (file.existsAsFile() ? "Saved " + file.getFileName() : "Couldn't save the WAV file");
}

void MainComponent::addFinishedMidiTakeToTimeline()
{
    if (! midiRecorder.takeNeedsSaving())
        return;

    if (transport.layering)
    {
        finishLayers();
        return;
    }

    auto region = midiRecorder.createRegion();
    if (region.notes->empty())
        return; // you didn't play anything

    // Put the notes on the instrument track you recorded on, as a region from where
    // the recording started to where you stopped. Older regions underneath get trimmed.
    region.name = "Take " + juce::String (++takeNumber);

    if (transport.loopRecording && loopRecordLength > 0.0)
    {
        // Loop recording: one take per pass (a last pass shorter than a beat doesn't count).
        const double recorded = midiRecorder.getEndBeat() - midiRecorder.getStartBeat();
        int passes = (int) std::floor (recorded / loopRecordLength + 1.0e-9);
        if (recorded - passes * loopRecordLength >= 1.0)
            ++passes;

        region.length = loopRecordLength;
        region.numTakes = juce::jmax (1, passes);
        region.takeSpacing = loopRecordLength;
        region.currentTake = 0;
        region.chooseTake (region.numTakes - 1); // show the last pass
    }

    const int index = TrackLayout::instrumentIndex (recordingTrackIndex);
    if (index < 0 || index >= instrumentTracks.size())
        return;

    tracksBody.saveUndoState();
    instrumentTracks[index].midi.addRegionOnTop (region);
}

//==============================================================================
// Building a beat in layers

void MainComponent::updateLayers()
{
    const int index = TrackLayout::instrumentIndex (recordingTrackIndex);
    if (! transport.layering || ! midiRecorder.isRecording() || index < 0 || index >= instrumentTracks.size())
        return;

    // Only notes you've let go of, and that the song is already past: otherwise it
    // would play them again right on top of you.
    const auto notes = midiRecorder.getNotes (false);
    const double now = getLayersNow() - 0.05;
    const int count = layers.countNotes (notes, now);
    if (count == layersShown)
        return;

    layersShown = count;
    instrumentTracks[index].midi.setRegions (layers.build (notes, now, midiRecorder.getLeadIn()));
}

void MainComponent::undoLayer (bool redo)
{
    if (redo ? layers.redo() : layers.undo (midiRecorder.getNotes(), getLayersNow()))
    {
        layersShown = -1;
        updateLayers();
        showStatusMessage (redo ? "Put the layer back" : "Took off the last layer  -  Ctrl+Y puts it back");
    }
}

void MainComponent::finishLayers()
{
    transport.layering = false;
    pianoRoll.setEnabled (true);
    stepSequencer.setEnabled (true);

    const int index = TrackLayout::instrumentIndex (recordingTrackIndex);
    if (index < 0 || index >= instrumentTracks.size())
        return;

    auto& midi = instrumentTracks[index].midi;
    const auto notes = midiRecorder.getNotes();
    const double now = getLayersNow();
    const auto passes = layers.getLayers (notes, now);

    midi.setRegions (layers.getOriginal());
    for (const int pass : passes)
    {
        tracksBody.saveUndoState(); // one Ctrl+Z per layer
        midi.setRegions (layers.build (notes, now, midiRecorder.getLeadIn(), pass));
    }
    if (! passes.empty() && ! layers.addsToExisting())
        ++takeNumber;
}

//==============================================================================
// Songs

juce::File MainComponent::getRecordingsFolder() const
{
    if (currentSongFile.existsAsFile())
        return currentSongFile.getParentDirectory().getChildFile ("Audio");

    return SongFile::getRecordingsFolder();
}

void MainComponent::updateWindowTitle()
{
    const auto songName = currentSongFile.existsAsFile() ? currentSongFile.getFileNameWithoutExtension()
                                                         : juce::String ("Untitled");

    // A dot after the name means "changed since you last saved".
    if (auto* window = findParentComponentOfClass<juce::DocumentWindow>())
        window->setName (songName + (hasUnsavedChanges ? juce::String (juce::CharPointer_UTF8 (" \xe2\x80\xa2")) : juce::String()) + " - BandSketch");
}

void MainComponent::markSongChanged()
{
    if (loadingSong)
        return;

    songChangedSinceAutosave = true;
    changedSinceMixCheck = true;
    if (hasUnsavedChanges)
        return;

    hasUnsavedChanges = true;
    updateWindowTitle();
}

void MainComponent::rememberLastSong()
{
    if (dontRememberSongs)
        return;

    // Stored in the settings file, so the next launch can reopen it.
    appSettings->setValue ("lastSongFile", currentSongFile.getFullPathName());
    appSettings->saveIfNeeded();
}

void MainComponent::askToSaveChanges (std::function<void()> continueWith)
{
    if (transport.isRecording)
    {
        // Stop first, and give the audio thread a moment to finish the take,
        // so it's part of what gets saved. Then ask.
        togglePlay();
        juce::Timer::callAfterDelay (250, [safeThis = juce::Component::SafePointer<MainComponent> (this), continueWith]
        {
            if (safeThis != nullptr)
                safeThis->askToSaveChanges (continueWith);
        });
        return;
    }

    if (! hasUnsavedChanges)
    {
        continueWith(); // nothing to lose: carry straight on
        return;
    }

    const auto songName = currentSongFile.existsAsFile() ? currentSongFile.getFileNameWithoutExtension()
                                                         : juce::String ("Untitled");

    // Each button returns its own number, which the lambda below receives as `result`.
    enum { cancelButton = 0, saveButton = 1, dontSaveButton = 2 };

    const auto options = juce::MessageBoxOptions()
                             .withIconType (juce::MessageBoxIconType::QuestionIcon)
                             .withTitle ("Unsaved changes")
                             .withMessage ("Save changes to \"" + songName + "\" first?")
                             .withButton ("Save", saveButton)
                             .withButton ("Don't Save", dontSaveButton)
                             .withButton ("Cancel", cancelButton)
                             .withAssociatedComponent (this);

    juce::AlertWindow::showAsync (options, [this, continueWith] (int result)
    {
        if (result == saveButton)
            saveSong (continueWith); // carries on only if the save actually happens
        else if (result == dontSaveButton)
            continueWith();
        // Cancel: do nothing, you stay where you were.
    });
}

void MainComponent::newSong()
{
    askToSaveChanges ([this]
    {
        if (transport.isPlaying)
            togglePlay();

        removeRecoveryCopy (false); // (you chose not to keep the old song's changes)
        currentSongFile = juce::File();
        SongState song;
        song.tracks.push_back ({ "Audio 1", 1.0f, {} });
        song.instrumentTracks.emplace_back(); // a Piano...
        song.instrumentTracks[0].instrument = getDefaultPianoInstrument(); // ...with the instrument you last picked
        applySong (song);
        rememberLastSong(); // (an empty path: next time, start with a new song too)
    });
}

void MainComponent::applySong (const SongState& song)
{
    closeMixCheck(); // (it was about the other song)
    fitWholeSong = true; // a song opens showing all of it
    // Setting the controls below triggers their "changed" callbacks, which would
    // mark the song as unsaved. Opening a song isn't a change, so we pause that.
    loadingSong = true;

    // Tempo and time signature: setting the controls WITH notification also updates the transport.
    transport.bpm = song.bpm;
    transport.timeSigNumerator = song.timeSigNumerator;
    transport.timeSigDenominator = song.timeSigDenominator;
    transport.songKey = song.key;

    tracksBody.setSongTracks (song); // every track, with its regions, knobs, instrument, mute and solo

    clipPreview.stop();
    exportSilenceBefore = song.exportSilenceBefore;
    mixCheckOnPurpose.clear();
    mixCheckOnPurpose[-1] = song.mixCheckOnPurpose;
    for (int i = 0; i < juce::jmin (audioTracks.size(), (int) song.tracks.size()); ++i)
        mixCheckOnPurpose[audioTracks[i].id] = song.tracks[(size_t) i].mixCheckOnPurpose;
    for (int i = 0; i < juce::jmin (instrumentTracks.size(), (int) song.instrumentTracks.size()); ++i)
        mixCheckOnPurpose[instrumentTracks[i].id] = song.instrumentTracks[(size_t) i].mixCheckOnPurpose;
    transport.cycleEnabled = song.cycleEnabled;
    masterVolume = song.masterVolume;
    transport.cycleStart = song.cycleStart;
    transport.cycleEnd = song.cycleEnd;
    ruler.repaint();
    shownSmartControlsTrack = -2; // refresh the Smart Controls panel

    // Carry on the take numbers: if the song has "Take 7", the next take is "Take 8".
    takeNumber = 0;
    const auto checkTakeNumber = [this] (const juce::String& name)
    {
        if (name.startsWith ("Take "))
            takeNumber = juce::jmax (takeNumber, name.fromFirstOccurrenceOf ("Take ", false, false).getIntValue());
    };

    for (const auto& track : song.tracks)
        for (const auto& region : track.regions)
            checkTakeNumber (region.name);

    for (const auto& track : song.instrumentTracks)
        for (const auto& region : track.regions)
            checkTakeNumber (region.name);

    transport.startPosition = 0.0;
    transport.currentPosition = 0.0;

    loadingSong = false;
    hasUnsavedChanges = false;
    updateWindowTitle();
    repaint();
}

void MainComponent::openSong()
{
    askToSaveChanges ([this]
    {
        // Windows' own Open window. It runs "asynchronously": this function returns
        // straight away, and the code in the lambda runs later, when you pick a file.
        fileChooser = std::make_unique<juce::FileChooser> ("Open a song", SongFile::getDefaultSongsFolder(),
                                                           "*" + SongFile::fileExtension);

        fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& chooser)
                                  {
                                      const auto file = chooser.getResult();
                                      if (file != juce::File()) // empty = you pressed Cancel
                                      {
                                          removeRecoveryCopy (false); // (you chose not to keep the old song's changes)
                                          loadSongFrom (file);
                                      }
                                  });
    });
}

void MainComponent::loadSongFrom (const juce::File& songFile)
{
    if (transport.isPlaying)
        togglePlay();

    SongState song;
    juce::StringArray missingFiles;
    const auto result = SongFile::load (songFile, song, missingFiles);

    if (result.failed())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't open the song",
                                                result.getErrorMessage());
        return;
    }

    currentSongFile = songFile;
    applySong (song);
    rememberLastSong();

    if (! missingFiles.isEmpty())
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Some audio is missing",
                                                "These files couldn't be found, so their regions were left out:\n\n"
                                                    + missingFiles.joinIntoString ("\n"));
}

void MainComponent::saveSong (std::function<void()> afterSaving)
{
    if (transport.isRecording)
        return; // finish the take first

    if (currentSongFile.existsAsFile())
    {
        if (writeSongTo (currentSongFile) && afterSaving)
            afterSaving();
    }
    else
    {
        saveSongAs (afterSaving); // never saved yet: ask for a name
    }
}

void MainComponent::saveSongAs (std::function<void()> afterSaving)
{
    if (transport.isRecording)
        return;

    const auto suggested = SongFile::getDefaultSongsFolder()
                               .getChildFile (currentSongFile.existsAsFile() ? currentSongFile.getFileName()
                                                                             : "My Song" + SongFile::fileExtension);
    SongFile::getDefaultSongsFolder().createDirectory();

    fileChooser = std::make_unique<juce::FileChooser> ("Save the song", suggested, "*" + SongFile::fileExtension);

    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, afterSaving] (const juce::FileChooser& chooser)
                              {
                                  auto file = chooser.getResult();
                                  if (file == juce::File())
                                      return; // cancelled (so whatever was waiting on the save doesn't happen either)

                                  // Every song gets its own folder: "Songs\My Song\My Song.bandsketch".
                                  // (Unless you're already saving inside a folder with that name.)
                                  const auto name = file.getFileNameWithoutExtension();
                                  auto folder = file.getParentDirectory();
                                  if (folder.getFileName() != name)
                                      folder = folder.getChildFile (name);

                                  if (writeSongTo (folder.getChildFile (name + SongFile::fileExtension)) && afterSaving)
                                      afterSaving();
                              });
}

SongState MainComponent::makeSongState() const
{
    SongState song;
    song.bpm = transport.bpm;
    song.timeSigNumerator = transport.timeSigNumerator;
    song.timeSigDenominator = transport.timeSigDenominator;
    song.key = transport.songKey;
    song.tracks = tracksBody.getSongTracks();
    song.instrumentTracks = tracksBody.getSongInstrumentTracks();
    song.trackOrder = tracksBody.getTrackOrder();
    song.cycleEnabled = transport.cycleEnabled;
    song.masterVolume = masterVolume.load();
    song.sections = tracksBody.getSections();
    song.exportSilenceBefore = exportSilenceBefore;
    song.cycleStart = transport.cycleStart;
    song.cycleEnd = transport.cycleEnd;

    // Check My Mix findings you said are fine.
    const auto onPurpose = [this] (int id)
    {
        const auto found = mixCheckOnPurpose.find (id);
        return found != mixCheckOnPurpose.end() ? found->second : juce::StringArray();
    };
    song.mixCheckOnPurpose = onPurpose (-1);
    for (size_t i = 0; i < song.tracks.size(); ++i)
        song.tracks[i].mixCheckOnPurpose = onPurpose (audioTracks[(int) i].id);
    for (size_t i = 0; i < song.instrumentTracks.size(); ++i)
        song.instrumentTracks[i].mixCheckOnPurpose = onPurpose (instrumentTracks[(int) i].id);
    return song;
}

bool MainComponent::writeSongTo (const juce::File& songFile)
{
    const auto song = makeSongState();

    // The song's samplers go with it: a first save, or "Save As" somewhere new, copies them over.
    const auto oldSamplers = getSamplersFolder();
    const auto newSamplers = songFile.getParentDirectory().getChildFile ("Samplers");
    const bool samplersMove = oldSamplers != newSamplers;
    if (samplersMove)
        for (const auto& track : song.instrumentTracks)
            if (track.instrument.startsWith (InstrumentTrack::songSamplerPrefix))
            {
                const auto folderName = track.instrument.fromFirstOccurrenceOf (":", false, false).upToFirstOccurrenceOf ("/", false, false);
                const auto destination = newSamplers.getChildFile (folderName);
                if (! destination.exists())
                    oldSamplers.getChildFile (folderName).copyDirectoryTo (destination);
            }

    SongFile::CleanupReport cleanup;
    const auto result = SongFile::save (song, songFile, cleanup);

    if (result.failed())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't save the song",
                                                result.getErrorMessage());
        return false;
    }

    currentSongFile = songFile;
    if (samplersMove)
        tracksBody.reloadSongSamplers(); // (play them from the song's own folder now)
    hasUnsavedChanges = false;
    removeRecoveryCopy (false); // (it's all safely in the song now)
    updateWindowTitle();
    rememberLastSong();

    // Show "Saved ..." in the status bar for a few seconds, then the device info again.
    juce::String message = "Saved " + songFile.getFullPathName();
    if (cleanup.filesRecycled > 0)
        message << "\nMoved " << cleanup.filesRecycled << " unused take" << (cleanup.filesRecycled == 1 ? "" : "s")
                << " (" << juce::File::descriptionOfSizeInBytes (cleanup.bytesRecycled) << ") to the Recycle Bin";

    statusLabel.setText (message, juce::dontSendNotification);
    juce::Timer::callAfterDelay (4000, [safeThis = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safeThis != nullptr)
            safeThis->updateStatusText();
    });

    return true;
}

void MainComponent::parentHierarchyChanged()
{
    updateWindowTitle(); // we've just been put inside the window: give it the song's name
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    if (shortcutOverlay.isVisible())              { showShortcuts (false); return true; } // any key closes the list
    if (key.getTextCharacter() == '?' || key == juce::KeyPress::F1Key) { showShortcuts (true); return true; }

    // Playing with the computer keyboard: its letters are notes now, not shortcuts.
    if (keyboardShown)
    {
        if (key == juce::KeyPress::escapeKey)     { showKeyboard (false); return true; }
        if (keyboardPanel.handleKeyPress (key))   return true;
    }
    if (key == juce::KeyPress ('k'))              { showKeyboard (true); return true; }

    // Interface size: Ctrl + / Ctrl - step through the sizes, Ctrl 0 goes back to 100%.
    {
        const auto ctrlKey = juce::ModifierKeys::ctrlModifier;
        const auto ctrlShiftKey = juce::ModifierKeys::ctrlModifier | juce::ModifierKeys::shiftModifier;
        const float current = juce::Desktop::getInstance().getGlobalScaleFactor();
        const auto step = [&] (int direction)
        {
            // The next size up (or down) from where we are now.
            float next = current;
            if (direction > 0) { for (auto size : interfaceSizes) if (size > current + 0.01f) { next = size; break; } }
            else               { for (auto size : interfaceSizes) if (size < current - 0.01f) next = size; }
            setInterfaceSize (next);
        };
        if (key == juce::KeyPress ('=', ctrlKey, 0) || key == juce::KeyPress ('=', ctrlShiftKey, 0)
             || key == juce::KeyPress ('+', ctrlKey, 0) || key == juce::KeyPress (juce::KeyPress::numberPadAdd, ctrlKey, 0))
                                                      { step (+1); return true; }
        if (key == juce::KeyPress ('-', ctrlKey, 0) || key == juce::KeyPress (juce::KeyPress::numberPadSubtract, ctrlKey, 0))
                                                      { step (-1); return true; }
        if (key == juce::KeyPress ('0', ctrlKey, 0))  { setInterfaceSize (1.0f); return true; }
    }
    if (key == juce::KeyPress::escapeKey && mixCheckPanel.isVisible()) { closeMixCheck(); return true; }
    if (key == juce::KeyPress::escapeKey && tracksBody.getSelectedSection() != 0) { tracksBody.selectSection (0); return true; }
    if (key == juce::KeyPress::escapeKey && tracksBody.hasGroup()) { tracksBody.clearGroup(); return true; }
    if (key == juce::KeyPress ('b'))              { showSmartControlsPanel (! smartControlsShown); return true; }
    if (key == juce::KeyPress ('t'))              { showTuner (! tunerShown); return true; }
    if (key == juce::KeyPress::spaceKey)          { togglePlay();   return true; } // true = "we handled this key"
    if (key == juce::KeyPress ('r'))              { toggleRecord(); return true; }
    if (key == juce::KeyPress ('q'))              { toggleQuantize(); return true; }
    if (key == juce::KeyPress ('z'))              { zoomToFit();      return true; }
    if (key == juce::KeyPress ('x'))              { showMixer (! showingMixer); return true; }
    if (key == juce::KeyPress ('=') || key == juce::KeyPress ('+'))
                                                  { zoomAround (ruler.getWidth() / 2.0f, 1.5); return true; }
    if (key == juce::KeyPress ('-'))              { zoomAround (ruler.getWidth() / 2.0f, 1.0 / 1.5); return true; }
    if (key == juce::KeyPress ('c'))              { toggleCycle(); return true; }
    if (key == juce::KeyPress::returnKey
         || key == juce::KeyPress::homeKey)       { goToStart();    return true; }

    // A bar at a time. (While playing, a jump you just asked for may not have happened yet: count from there.)
    if (key == juce::KeyPress::leftKey || key == juce::KeyPress::rightKey)
    {
        const double asked = transport.jumpRequest;
        const double from = transport.isPlaying && asked >= 0.0 ? asked : transport.currentPosition.load();
        movePlayheadTo (key == juce::KeyPress::rightKey ? transport.getNextBar (from) : transport.getPreviousBar (from, transport.isPlaying));
        return true;
    }

    // Editing the timeline.
    if (key == juce::KeyPress ('t', juce::ModifierKeys::ctrlModifier, 0)
         || key == juce::KeyPress ('s'))          { tracksBody.splitAtPlayhead();      return true; }
    if ((key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey) && tracksBody.getSelectedSection() != 0)
    {
        // A whole part of the song (only where you can see which one).
        if (const auto* section = SongSections::find (tracksBody.getSections(), tracksBody.getSelectedSection());
            section != nullptr && sectionStrip.isVisible() && ! transport.isRecording)
        {
            const auto name = section->name; // (deleting it changes the list)
            tracksBody.deleteSection (section->id);
            updateSectionStrip();
            statusLabel.setText ("Deleted " + name + " on every track. Ctrl+Z brings it back.", juce::dontSendNotification);
        }
        return true;
    }
    if (key == juce::KeyPress::deleteKey
         || key == juce::KeyPress::backspaceKey)  { tracksBody.deleteSelectedRegion(); return true; }

    // Undo / redo.
    const auto ctrl = juce::ModifierKeys::ctrlModifier;
    const auto ctrlShift = juce::ModifierKeys::ctrlModifier | juce::ModifierKeys::shiftModifier;
    if (transport.layering && midiRecorder.isRecording())
    {
        // Still recording: take off (or put back) just the last layer.
        const bool redo = key == juce::KeyPress ('y', ctrl, 0) || key == juce::KeyPress ('z', ctrlShift, 0);
        if (redo || key == juce::KeyPress ('z', ctrl, 0)) { undoLayer (redo); return true; }
    }
    if (key == juce::KeyPress ('z', ctrl, 0))     { tracksBody.undo(); return true; }

    // Select everything (only where you can see it).
    if (key == juce::KeyPress ('a', ctrl, 0))
    {
        if (! showingMixer)
            tracksBody.selectAllRegions();
        return true;
    }

    // Copy / paste / duplicate the selected region.
    if (key == juce::KeyPress ('c', ctrl, 0))     { tracksBody.copySelectedRegion();      return true; }
    if (key == juce::KeyPress ('v', ctrl, 0))     { tracksBody.pasteAtPlayhead();         return true; }
    if (key == juce::KeyPress ('d', ctrl, 0))     { tracksBody.duplicateSelectedRegion(); return true; }

    // Songs.
    if (key == juce::KeyPress ('n', ctrl, 0))      { newSong();    return true; }
    if (key == juce::KeyPress ('o', ctrl, 0))      { openSong();   return true; }
    if (key == juce::KeyPress ('s', ctrl, 0))      { saveSong();   return true; }
    if (key == juce::KeyPress ('s', ctrlShift, 0)) { saveSongAs(); return true; }
    if (key == juce::KeyPress ('e', ctrl, 0))      { exportSong(); return true; }
    if (key == juce::KeyPress ('m', ctrl, 0))      { checkMyMix(); return true; }
    if (key == juce::KeyPress ('y', ctrl, 0)
         || key == juce::KeyPress ('z', ctrlShift, 0)) { tracksBody.redo(); return true; }

    return false;
}

bool MainComponent::keyStateChanged (bool)
{
    return keyboardShown && keyboardPanel.updateKeys();
}

void MainComponent::showKeyboard (bool shouldShow)
{
    if (shouldShow && tunerShown)
        showTuner (false); // (they share the bottom of the window)
    keyboardPanel.releaseAll();
    keyboardShown = shouldShow;
    updateKeyboardPanel();
    resized();
    grabKeyboardFocus();
}

void MainComponent::updateKeyboardPanel()
{
    if (! keyboardShown)
        return;
    if (! hasKeyboardFocus (true))
        keyboardPanel.releaseAll(); // (another window is in front: we won't hear you let go)
    keyboardPanel.setSongKey (transport.songKey.load());

    const int index = tracksBody.getLiveInstrumentIndex();
    if (index < 0 || index >= instrumentTracks.size())
        keyboardPanel.setTrack (KeyboardPanel::Sound::none, {});
    else
    {
        const auto& kit = instrumentTracks[index].instrumentChoice;
        const auto drums = kit == InstrumentTrack::builtInAcousticKit              ? KeyboardPanel::Sound::acousticKit
                         : kit.startsWith (InstrumentTrack::userDrumKitPrefix)     ? KeyboardPanel::Sound::otherKit
                                                                                   : KeyboardPanel::Sound::drums;
        keyboardPanel.setTrack (tracksBody.isDrumTrack (index) ? drums
                                : instrumentTracks[index].isBass() ? KeyboardPanel::Sound::bass
                                                                 : KeyboardPanel::Sound::keys,
                                instrumentTracks[index].name);
    }
}

//==============================================================================
// Timer: refresh the screen ~30 times a second

void MainComponent::timerCallback()
{
    // Did the computer sleep? This timer runs 30 times a second, so a gap of 20
    // seconds or more means it was asleep (lid closed). Waking up, Windows
    // reconnects the sound devices, which can leave the input and output out of
    // step: playback then stutters and the song sounds out of time.
    const auto now = juce::Time::currentTimeMillis();
    if (lastTimerTickMs != 0 && now - lastTimerTickMs > 20000)
    {
        restartAudioAfterSleep();
        if (! soundWatch.isLost())
            soundWatch.leaveAloneUntil (now + 15000); // (that takes a few seconds)
    }
    lastTimerTickMs = now;
    watchTheSound (now);

    tracksBody.updateInputButtons(); // (devices come and go; cheap when nothing changed)
    autosaveIfDue();

    // The audio thread finished a take? Put it on the timeline and save it.
    addFinishedTakeToTimeline();
    addFinishedMidiTakeToTimeline();
    updateLayers();
    updateKeyboardPanel();
    updateBeatPanel();
    for (auto& track : instrumentTracks.tracks)
        track.sfz.collectGarbage();
    tracksBody.updateInstrumentHeaders();
    tracksBody.updateHeaderStates();
    foldAllButton.setFolded (tracksBody.areAllTracksFolded());
    updateSectionStrip();
    liveInstrumentIndex = tracksBody.getLiveInstrumentIndex();

    // The meter and tuner listen to the record track's input.
    {
        const int armed = tracksBody.getRecordTrackIndex();
        if (! TrackLayout::isInstrumentTrack (armed) && armed >= 0 && armed < audioTracks.size())
            monitoredInputChannel = audioTracks[armed].inputChannel.load();
    }
    updateQuantizeControls();
    updateSmartControls();
    updatePitchCorrection();
    updateKeySuggestion();
    if (transport.isPlaying || transport.isRecording)
        clipPreview.stop(); // (you started the song: that wins)
    if (mixCheckPanel.isVisible() && ++mixCheckTicks % 6 == 0) // (5 times a second)
        mixCheckPanel.refresh (describeSongForMixCheck (nullptr), changedSinceMixCheck);
    drummerPanel.setFillsLoop (tracksBody.willFillLoop());
    if (pianoRoll.isVisible())
        pianoRoll.repaint(); // (the playhead, and any change to the notes)
    if (stepSequencer.isVisible())
    {
        for (int index = 0; index < instrumentTracks.size(); ++index)
            if (&instrumentTracks[index].midi == stepSequencer.getShownTrack())
                stepSequencer.setAcousticKit (instrumentTracks[index].instrumentChoice == InstrumentTrack::builtInAcousticKit);
        stepSequencer.repaint();
    }

    // Redraw the timeline (zoom, playhead, live waveform).
    updateZoom();
    ruler.repaint();
    tracksBody.repaint();

    updateTopBar();

    // Track meters: jump up instantly, fall back down smoothly. The record
    // track's meter also shows the mic, so you can check it before recording.
    const auto smooth = [] (float& shown, float latest) { shown = juce::jmax (latest, shown * 0.85f); };

    for (int index = 0; index < instrumentTracks.size(); ++index)
    {
        smooth (shownInstrumentLevels[(size_t) index], instrumentTracks[index].outputLevel.load());
        tracksBody.getInstrumentHeader (index).setMeterLevel (shownInstrumentLevels[(size_t) index]);
    }

    for (int track = 0; track < audioTracks.size(); ++track)
    {
        float level = audioTracks[track].outputLevel.load();
        if (track == tracksBody.getRecordTrackIndex())
            level = juce::jmax (level, micInputLevel.load());

        smooth (shownTrackLevels[(size_t) track], level);
        tracksBody.getAudioHeader (track).setMeterLevel (shownTrackLevels[(size_t) track]);
    }

    smooth (shownMasterLevel, masterLevel.load());
    if (showingMixer)
    {
        updateMixerStrips(); // (only rebuilds if tracks were added, removed or renamed)
        mixer.refresh();
        if (++songStripTicks % 6 == 0) // (5 times a second)
            updateSongStrip();
        songStrip.refresh();
    }

    // Last note played.
    const auto count = noteOnCount.load();
    if (count != lastShownNoteOnCount)
    {
        lastShownNoteOnCount = count;

        // Octave 3 for middle C, the same numbering GarageBand uses.
        const auto noteName = juce::MidiMessage::getMidiNoteName (lastNoteNumber.load(), true, true, 3);
        lastNoteText = noteName + " (velocity " + juce::String (lastVelocity.load()) + ")";
        updateStatusText();
    }
}

//==============================================================================
// Export: mix the whole song down to a stereo WAV file

namespace
{
    // Runs a job on a background thread with a progress bar and a Cancel button.
    class BackgroundJob : public juce::ThreadWithProgressWindow
    {
    public:
        BackgroundJob (const juce::String& title, std::function<void (BackgroundJob&)> workToDo,
                       std::function<void (bool cancelled)> whenDone)
            : ThreadWithProgressWindow (title, true, true), work (std::move (workToDo)), done (std::move (whenDone)) {}

        void run() override                       { work (*this); }
        void threadComplete (bool cancelled) override { done (cancelled); }

    private:
        std::function<void (BackgroundJob&)> work;
        std::function<void (bool)> done;
    };
}

void MainComponent::exportSong()
{
    if (transport.isRecording || backgroundJob != nullptr)
        return;
    if (transport.isPlaying)
        togglePlay(); // stop first

    // First, a small window: which kind of file, some silence first, and "Make it louder"?
    //   Format: [MP3: small, for sharing   v]
    //   Silence before the song: [None     v]
    //   [x] Make it louder
    const bool mp3Available = Mp3Writer::isAvailable();
    auto* window = new juce::AlertWindow ("Export Song", "Save the whole song as one audio file.", juce::MessageBoxIconType::NoIcon, this);
    window->addComboBox ("format", {}, "Format");
    auto* format = window->getComboBoxComponent ("format");
    format->addItem ("MP3: small, for sharing (about 2.4 MB a minute)", 1);
    format->addItem ("WAV: full quality, for other music apps (about 15 MB a minute)", 2);
    format->setItemEnabled (1, mp3Available);
    format->setSelectedId (mp3Available && appSettings->getBoolValue ("exportMp3", true) ? 1 : 2, juce::dontSendNotification);

    // For songs that start right away. Remembered per song, not for every song.
    window->addComboBox ("silence", {}, "Silence before the song");
    auto* silence = window->getComboBoxComponent ("silence");
    for (const int seconds : LeadIn::choices)
        silence->addItem (seconds == 0 ? juce::String ("None") : juce::String (seconds) + (seconds == 1 ? " second" : " seconds"), seconds + 1);
    silence->setSelectedId (exportSilenceBefore + 1, juce::dontSendNotification);

    auto louder = std::make_shared<juce::ToggleButton> ("Make it louder: as loud as songs on Spotify, without distortion");
    louder->setName ({}); // (or the window shows its text a second time, as a heading)
    louder->setSize (560, 30);
    louder->setToggleState (appSettings->getBoolValue ("exportLouder", true), juce::dontSendNotification);
    window->addCustomComponent (louder.get());
    if (! mp3Available)
        window->addTextBlock ("(MP3 isn't available: this copy of Windows doesn't include its MP3 encoder.)");
    window->addButton ("Export...", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    window->enterModalState (true, juce::ModalCallbackFunction::create ([this, window, louder] (int result)
    {
        if (result != 1)
            return;

        ExportOptions options;
        options.mp3 = window->getComboBoxComponent ("format")->getSelectedId() == 1;
        options.louder = louder->getToggleState();
        options.silenceBefore = juce::jmax (0, window->getComboBoxComponent ("silence")->getSelectedId() - 1);
        if (options.silenceBefore != exportSilenceBefore)
        {
            exportSilenceBefore = options.silenceBefore;
            const bool changedBefore = changedSinceMixCheck; // (the song itself sounds the same)
            markSongChanged();
            changedSinceMixCheck = changedBefore;
        }
        appSettings->setValue ("exportMp3", options.mp3);
        appSettings->setValue ("exportLouder", options.louder);
        appSettings->saveIfNeeded();

        // Then where to save it: suggest Documents\BandSketch\Exports\<song name>.mp3
        const juce::String extension = options.mp3 ? "mp3" : "wav";
        const auto exportsFolder = SongFile::getDefaultSongsFolder().getSiblingFile ("Exports");
        exportsFolder.createDirectory();
        const auto songName = currentSongFile.existsAsFile() ? currentSongFile.getFileNameWithoutExtension() : juce::String ("Untitled");

        fileChooser = std::make_unique<juce::FileChooser> ("Export the song as " + extension.toUpperCase(),
                                                           exportsFolder.getChildFile (songName + "." + extension), "*." + extension);
        fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                      | juce::FileBrowserComponent::warnAboutOverwriting,
                                  [this, options, extension] (const juce::FileChooser& chooser)
                                  {
                                      const auto file = chooser.getResult();
                                      if (file != juce::File())
                                          startExport (file.withFileExtension (extension), options);
                                  });
    }), true); // (true: the window deletes itself when it closes)
}

void MainComponent::exportSongAsMidi()
{
    std::vector<MidiExport::Part> parts;
    for (auto& part : tracksBody.getMidiParts())
        parts.push_back ({ part.name, std::move (part.regions), part.isDrums });

    if (parts.empty())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Nothing to export",
                                                "There are no instrument parts in this song yet. MIDI export saves the notes "
                                                "of your instrument tracks (audio recordings can't be turned into MIDI).");
        return;
    }

    const auto songName = currentSongFile.existsAsFile() ? currentSongFile.getFileNameWithoutExtension() : juce::String ("Untitled");
    chooseMidiFileAndWrite ("Export the song as a MIDI file", songName, std::move (parts), 0.0);
}

void MainComponent::checkMyMix()
{
    if (transport.isRecording || backgroundJob != nullptr)
        return;
    if (transport.isPlaying)
        togglePlay(); // stop first

    // What to look at, gathered here (on the UI thread). The recordings' audio is
    // kept alive by `clips` while the check runs on the background thread.
    struct Job
    {
        MixCheck::Song song;
        std::vector<std::shared_ptr<const AudioClip>> clips;
        juce::AudioBuffer<float> mix;
        ExportResult render;
        std::vector<MixCheck::Finding> findings;
    };
    auto job = std::make_shared<Job>();
    job->song = describeSongForMixCheck (&job->clips);

    juce::Component::SafePointer<MainComponent> safeThis (this);
    backgroundJob = std::make_unique<BackgroundJob> ("Checking your mix...",
        [this, job] (BackgroundJob& thread)
        {
            const bool anyParts = std::any_of (job->song.tracks.begin(), job->song.tracks.end(),
                                               [] (const MixCheck::Track& t) { return t.hasParts; });
            if (anyParts && renderSong (job->mix, job->render, thread, 0.8))
                job->song.mix = &job->mix;
            if (thread.threadShouldExit() || job->render.cancelled)
                return;
            thread.setStatusMessage ("Listening to your recordings...");
            job->findings = MixCheck::check (job->song);
            thread.setProgress (1.0);
        },
        [safeThis, job] (bool cancelled)
        {
            juce::MessageManager::callAsync ([safeThis, job, cancelled]
            {
                if (safeThis == nullptr)
                    return;
                safeThis->backgroundJob.reset();
                if (cancelled || job->render.cancelled)
                    return;
                safeThis->showMixCheckResults (job->findings);
            });
        });
    backgroundJob->launchThread();
}

// The song's tracks and settings, for MixCheck. With `clips` it includes the
// recordings (kept alive by `clips`); without, just the quick things.
MixCheck::Song MainComponent::describeSongForMixCheck (std::vector<std::shared_ptr<const AudioClip>>* clips)
{
    MixCheck::Song song;
    song.hasKey = SongKey::isSet (transport.songKey.load());
    song.sampleRate = currentSampleRate;
    const auto onPurpose = [this] (int id)
    {
        const auto found = mixCheckOnPurpose.find (id);
        return found != mixCheckOnPurpose.end() ? found->second : juce::StringArray();
    };
    song.onPurpose = onPurpose (-1);

    for (int index = 0; index < instrumentTracks.size(); ++index)
    {
        auto& track = instrumentTracks[index];
        MixCheck::Track info;
        info.id = track.id;
        info.onPurpose = onPurpose (track.id);
        info.name = track.name;
        info.hasParts = ! track.midi.getRegions().empty();
        info.volume = track.volume.load();
        info.hasVolumeAutomation = track.volumeAutomation.isActive();
        info.muted = track.midi.muted.load();
        info.soloed = track.midi.soloed.load();
        song.tracks.push_back (info);
    }
    for (int index = 0; index < audioTracks.size(); ++index)
    {
        auto& track = audioTracks[index];
        MixCheck::Track info;
        info.id = track.id;
        info.onPurpose = onPurpose (track.id);
        info.name = track.name;
        info.isRecorded = true;
        info.hasParts = track.hasRegions();
        info.volume = track.volume.load();
        info.hasVolumeAutomation = track.volumeAutomation.isActive();
        info.muted = track.muted.load();
        info.soloed = track.soloed.load();
        info.pitchCorrection = track.pitchCorrection.load();
        info.limitToKey = track.pitchLimitToKey.load();
        if (clips != nullptr)
        {
            auto regions = track.getRegions(); // in song order, so "Play 1 of 9" is the first one you'd hear
            std::sort (regions.begin(), regions.end(), [] (const AudioRegion& a, const AudioRegion& b) { return a.startBeat < b.startBeat; });
            for (const auto& region : regions)
            {
                if (region.clip == nullptr)
                    continue;
                clips->push_back (region.clip);
                info.recordings.push_back ({ region.name, &region.clip->audio, region.clipOffset, region.length, region.id });
            }
        }
        song.tracks.push_back (info);
    }
    return song;
}

void MainComponent::showMixCheckResults (std::vector<MixCheck::Finding> findings)
{
    changedSinceMixCheck = false;
    mixCheckPanel.setFindings (std::move (findings));
    mixCheckPanel.setVisible (true);
    resized(); // the tracks make room for it
}

void MainComponent::closeMixCheck()
{
    if (! mixCheckPanel.isVisible())
        return;
    mixCheckPanel.setVisible (false);
    clipPreview.stop();
    resized();
    grabKeyboardFocus();
}

std::optional<int> MainComponent::findTrackById (int id) const
{
    for (int index = 0; index < instrumentTracks.size(); ++index)
        if (instrumentTracks[index].id == id)
            return TrackLayout::instrumentTrack (index);
    for (int index = 0; index < audioTracks.size(); ++index)
        if (audioTracks[index].id == id)
            return index;
    return std::nullopt;
}

void MainComponent::scrollToTrack (int track)
{
    // Out of sight? Scroll to it, in the mixer...
    const auto order = tracksBody.getTrackOrder();
    mixer.showStrip ((int) std::distance (order.begin(), std::find (order.begin(), order.end(), track)));

    // ...and in the tracks.
    const auto row = tracksBody.getTrackRowBounds (track);
    const int top = tracksViewport.getViewPositionY(), height = tracksViewport.getViewHeight();
    if (row.getY() < top || row.getBottom() > top + height)
        tracksViewport.setViewPosition (tracksViewport.getViewPositionX(), juce::jmax (0, row.getY() - 12));
}

// A finding's button in the Check My Mix panel.
void MainComponent::followMixCheckFinding (const MixCheck::Finding& finding, MixCheckPanel::Action action, int moment)
{
    using Action = MixCheckPanel::Action;
    const auto track = findTrackById (finding.trackId); // (tracks may have come or gone since the check)
    const auto refreshPanel = [this] { mixCheckPanel.refresh (describeSongForMixCheck (nullptr), changedSinceMixCheck); };

    switch (action)
    {
        case Action::suggestKey:
            suggestSongKey();
            break;

        case Action::selectTrack:
            if (track.has_value())
            {
                tracksBody.setRecordTrack (*track);
                scrollToTrack (*track);
            }
            break;

        case Action::unmute:
            if (track.has_value())
            {
                if (TrackLayout::isInstrumentTrack (*track))
                    instrumentTracks[TrackLayout::instrumentIndex (*track)].midi.muted = false;
                else
                    audioTracks[*track].muted = false;
                tracksBody.refreshHeaderControls();
                markSongChanged();
            }
            break;

        case Action::soloOff:
            for (int index = 0; index < instrumentTracks.size(); ++index)
                instrumentTracks[index].midi.soloed = false;
            for (int index = 0; index < audioTracks.size(); ++index)
                audioTracks[index].soloed = false;
            tracksBody.refreshHeaderControls();
            markSongChanged();
            break;

        case Action::playMoment:
            if (track.has_value() && ! TrackLayout::isInstrumentTrack (*track) && moment < (int) finding.moments.size())
                playMixCheckMoment (*track, finding.moments[(size_t) moment]);
            break;

        case Action::onPurpose:
        case Action::notOnPurpose:
        {
            auto& topics = mixCheckOnPurpose[finding.trackId];
            const auto name = MixCheck::getTopicName (finding.topic);
            if (action == Action::onPurpose)
                topics.addIfNotAlreadyThere (name);
            else
                topics.removeString (name);

            // It's saved with the song, but the song sounds the same: no need to check again.
            const bool changedBefore = changedSinceMixCheck;
            markSongChanged();
            changedSinceMixCheck = changedBefore;
            break;
        }
    }
    refreshPanel();
}

// The slider in a "turned almost all the way down" finding.
void MainComponent::setMixCheckVolume (const MixCheck::Finding& finding, float volume)
{
    const auto track = findTrackById (finding.trackId);
    if (! track.has_value())
        return;
    if (TrackLayout::isInstrumentTrack (*track))
        instrumentTracks[TrackLayout::instrumentIndex (*track)].volume = volume;
    else
        audioTracks[*track].volume = volume;
    tracksBody.refreshHeaderControls();
    markSongChanged();
}

// "Play it": the recording by itself, from a second before the distorted moment to a
// second after, and the playhead moves there so you can see where it is.
void MainComponent::playMixCheckMoment (int track, const MixCheck::Moment& moment)
{
    if (transport.isRecording)
        return;
    if (transport.isPlaying)
        togglePlay();

    for (const auto& region : audioTracks[track].getRegions())
    {
        // (The region may have been moved or trimmed since the check.)
        if (region.id != moment.regionId || region.clip == nullptr
             || moment.sample < region.clipOffset || moment.sample >= region.clipOffset + region.length)
            continue;

        const double rate = region.clip->sampleRate;
        const auto from = juce::jmax (region.clipOffset, moment.sample - (juce::int64) rate);
        const auto to = juce::jmin (region.clipOffset + region.length, moment.sample + (juce::int64) rate);
        clipPreview.play (region.clip, from, to);

        const double beat = region.startBeat + (double) (from - region.clipOffset) / transport.getSamplesPerBeat (rate);
        transport.startPosition = juce::jmax (0.0, beat);
        transport.currentPosition = juce::jmax (0.0, beat);

        const double shownBeats = ruler.getWidth() / timelineView.pixelsPerBeat;
        if (beat < timelineView.scrollBeat || beat > timelineView.scrollBeat + shownBeats * 0.95)
            timelineView.scrollBeat = juce::jmax (0.0, beat - shownBeats * 0.1);
        updateZoom();
        scrollToTrack (track);
        return;
    }

    statusLabel.setText ("That part of the recording isn't in the song any more. Click Check again.", juce::dontSendNotification);
}

void MainComponent::chooseMidiFileAndWrite (const juce::String& title, const juce::String& suggestedName,
                                            std::vector<MidiExport::Part> parts, double startBeat)
{
    if (transport.isRecording)
        return;

    // Suggest Documents\BandSketch\Exports\<name>.mid
    const auto exportsFolder = SongFile::getDefaultSongsFolder().getSiblingFile ("Exports");
    exportsFolder.createDirectory();

    fileChooser = std::make_unique<juce::FileChooser> (title, exportsFolder.getChildFile (juce::File::createLegalFileName (suggestedName) + ".mid"), "*.mid");
    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, parts = std::move (parts), startBeat] (const juce::FileChooser& chooser)
                              {
                                  auto file = chooser.getResult();
                                  if (file == juce::File())
                                      return; // cancelled

                                  file = file.withFileExtension ("mid");
                                  const auto error = MidiExport::write (file, parts, transport.bpm.load(),
                                                                        transport.timeSigNumerator.load(), transport.timeSigDenominator.load(),
                                                                        startBeat);
                                  if (error.isNotEmpty())
                                      juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't export MIDI", error);
                                  else
                                  {
                                      // "Exported ..." in the status bar for a few seconds.
                                      statusLabel.setText ("Exported " + file.getFullPathName() + "  (" + juce::String ((int) parts.size())
                                                           + (parts.size() == 1 ? " part)" : " parts)"), juce::dontSendNotification);
                                      juce::Timer::callAfterDelay (5000, [safeThis = juce::Component::SafePointer<MainComponent> (this)]
                                      {
                                          if (safeThis != nullptr)
                                              safeThis->updateStatusText();
                                      });
                                  }
                              });
}

void MainComponent::startExport (const juce::File& wavFile, ExportOptions options)
{
    auto result = std::make_shared<ExportResult>();
    juce::Component::SafePointer<MainComponent> safeThis (this);

    backgroundJob = std::make_unique<BackgroundJob> ("Exporting \"" + wavFile.getFileName() + "\"...",
        [this, wavFile, options, result] (BackgroundJob& job) { *result = renderSongToFile (wavFile, options, job); },
        [safeThis, wavFile, options, result] (bool cancelled)
        {
            // We can't delete the job from inside its own callback, so do it a moment later.
            juce::MessageManager::callAsync ([safeThis, wavFile, options, result, cancelled]
            {
                if (safeThis == nullptr)
                    return;
                safeThis->backgroundJob.reset();

                if (cancelled || result->cancelled)
                {
                    wavFile.deleteFile(); // don't leave half a song behind
                    return;
                }

                if (! result->ok)
                {
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export failed", result->error);
                    return;
                }

                // Louder than full scale = the loudest moments were clipped (flattened) in the file.
                auto message = "Saved " + wavFile.getFileName();
                if (options.silenceBefore > 0)
                    message << ", with " << options.silenceBefore << (options.silenceBefore == 1 ? " second" : " seconds") << " of silence before the song";
                message << ".";
                if (result->madeLouder)
                {
                    if (result->gainDb > 0.05)
                        message << "\n\nMade it louder: " << juce::String (result->lufsBefore, 1) << " LUFS became "
                                << juce::String (result->lufsAfter, 1) << " LUFS (turned up " << juce::String (result->gainDb, 1) << " dB).";
                    else
                        message << "\n\nIt was already loud (" << juce::String (result->lufsAfter, 1) << " LUFS), so it was left as it is.";
                }
                else if (result->peak > 1.0f)
                    message << "\n\nHeads up: the mix got louder than the maximum ("
                            << juce::String (juce::Decibels::gainToDecibels (result->peak), 1)
                            << " dB over), so the loudest moments are clipped. Turning some track volumes down will fix it.";

                juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                                  .withIconType (juce::MessageBoxIconType::InfoIcon)
                                                  .withTitle ("Export finished")
                                                  .withMessage (message)
                                                  .withButton ("Show in Folder", 1)
                                                  .withButton ("OK", 0),
                                              [wavFile] (int button)
                                              {
                                                  if (button == 1)
                                                      wavFile.revealToUser();
                                              });
            });
        });

    backgroundJob->launchThread();
}

// The song, mixed down (into `song`) just as you'd hear it, as fast as the
// computer can go. Runs on a background thread (Export, Check my mix). While we
// hold the engine lock, the audio thread plays silence and leaves the
// instruments and effects to us. False = cancelled, or result.error says why.
bool MainComponent::renderSong (juce::AudioBuffer<float>& song, ExportResult& result, juce::ThreadWithProgressWindow& job, double progressShare)
{
    const juce::SpinLock::ScopedLockType engine (engineLock);

    const double sampleRate = currentSampleRate;
    const double samplesPerBeat = transport.getSamplesPerBeat (sampleRate);

    // Where does the song end? At the end of the last region.
    double endBeat = 0.0;
    for (int track = 0; track < audioTracks.size(); ++track)
        for (const auto& region : audioTracks[track].getRegions())
            endBeat = juce::jmax (endBeat, region.getEndBeat (transport.getSamplesPerBeat (region.clip->sampleRate)));
    for (int index = 0; index < instrumentTracks.size(); ++index)
        for (const auto& region : instrumentTracks[index].midi.getRegions())
            endBeat = juce::jmax (endBeat, region.getEndBeat());

    if (endBeat <= 0.0)
    {
        result.error = "The song is empty: record something first.";
        return false;
    }

    // Plus 3 seconds, so the last notes, echoes and reverb can ring out.
    const auto totalSamples = (juce::int64) (endBeat * samplesPerBeat + sampleRate * 3.0);

    // The whole song is made in memory first (so "Make it louder" can measure
    // all of it), then saved. (A 5-minute song takes about 110 MB while exporting.)
    try { song.setSize (2, (int) totalSamples); }
    catch (const std::bad_alloc&)
    {
        result.error = "The song is too long to export in one go (not enough memory).";
        return false;
    }

    // Start clean: no leftover notes, echoes or reverb from what you played live.
    const auto clearEverything = [this]
    {
        for (int index = 0; index < instrumentTracks.size(); ++index)
        {
            juce::MidiBuffer releaseKeys;
            instrumentTracks[index].midi.releaseAllNotes (releaseKeys);
            instrumentTracks[index].silenceBuiltIns();
            instrumentTracks[index].effects.reset();
        }
        for (int track = 0; track < audioTracks.size(); ++track)
            audioTracks[track].effects.reset();
    };
    clearEverything();

    // Pitch correction still being worked out (the knob was just turned)? Finish it
    // first, so the export has it.
    for (int track = 0; track < audioTracks.size(); ++track)
        audioTracks[track].correctEverythingNow();

    // Render the song block by block: the same mixing the audio thread does,
    // just as fast as the computer can go (no click, no microphone).
    constexpr int blockSize = 1024;
    juce::AudioBuffer<float> block (2, blockSize);
    const juce::MidiBuffer noLiveMidi; // (your keyboard isn't part of the export)
    previewMidiBlock.clear();          // (nor are Piano Roll previews; safe: we hold the engine lock)
    double songPosition = 0.0;

    for (juce::int64 done = 0; done < totalSamples; done += blockSize)
    {
        if (job.threadShouldExit())
        {
            result.cancelled = true;
            break;
        }

        const int numSamples = (int) juce::jmin ((juce::int64) blockSize, totalSamples - done);
        block.clear();
        mixTracks (block, 0, numSamples, noLiveMidi, -1, done == 0, songPosition, samplesPerBeat, true, noTrack, 0.0);

        result.peak = juce::jmax (result.peak, block.getMagnitude (0, numSamples));
        for (int ch = 0; ch < 2; ++ch)
            song.copyFrom (ch, (int) done, block, ch, 0, numSamples);

        songPosition += numSamples / samplesPerBeat;
        job.setProgress (progressShare * (double) done / (double) totalSamples);
    }

    clearEverything(); // so the export's last reverb tail doesn't play when live audio comes back
    return ! result.cancelled;
}

MainComponent::ExportResult MainComponent::renderSongToFile (const juce::File& wavFile, ExportOptions options, juce::ThreadWithProgressWindow& job)
{
    ExportResult result;
    juce::AudioBuffer<float> song;
    if (! renderSong (song, result, job, 0.7))
        return result;
    const double sampleRate = currentSampleRate;

    // "Make it louder"
    if (options.louder)
    {
        job.setStatusMessage ("Making it louder...");
        const auto loud = Loudness::makeLouder (song, sampleRate);
        result.madeLouder = true;
        result.lufsBefore = loud.lufsBefore;
        result.lufsAfter = loud.lufsAfter;
        result.gainDb = loud.gainDb;
    }

    // "Silence before the song"
    try { LeadIn::add (song, sampleRate, options.silenceBefore); }
    catch (const std::bad_alloc&)
    {
        result.error = "The song is too long to export in one go (not enough memory).";
        return result;
    }
    job.setProgress (0.8);

    // Save it.
    job.setStatusMessage ("Saving " + wavFile.getFileName() + "...");
    const auto saving = [&job] (double fraction) { job.setProgress (0.8 + 0.2 * fraction); return ! job.threadShouldExit(); };
    if (options.mp3)
    {
        const auto error = Mp3Writer::write (song, sampleRate, wavFile, saving);
        if (error == "cancelled") { result.cancelled = true; return result; }
        if (error.isNotEmpty())   { result.error = error; return result; }
    }
    else
    {
        // A stereo 24-bit WAV file.
        wavFile.deleteFile();
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (wavFile);
        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                       .withSampleRate (sampleRate)
                                                       .withNumChannels (2)
                                                       .withBitsPerSample (24));
        if (writer == nullptr)
        {
            result.error = "Couldn't write to " + wavFile.getFullPathName() + ". Is it open in another program?";
            return result;
        }
        constexpr int chunk = 65536;
        for (int start = 0; start < song.getNumSamples(); start += chunk)
        {
            if (! saving ((double) start / song.getNumSamples()))
            {
                result.cancelled = true;
                return result;
            }
            writer->writeFromAudioSampleBuffer (song, start, juce::jmin (chunk, song.getNumSamples() - start));
        }
    }

    result.ok = true;
    return result;
}

//==============================================================================
// Import: audio files dropped onto the tracks

void MainComponent::importFiles (juce::Array<juce::File> files, int trackIndex, double startBeat)
{
    if (backgroundJob != nullptr || transport.isRecording)
        return;

    // Decoding (especially MP3) can take a few seconds, so it runs in the background.
    using ImportedClips = std::vector<std::pair<juce::String, std::shared_ptr<const AudioClip>>>;
    auto clips = std::make_shared<ImportedClips>();
    auto errors = std::make_shared<juce::StringArray>();
    const double sampleRate = currentSampleRate;
    const auto saveFolder = getRecordingsFolder(); // the song's Audio folder, or Recordings if it's not saved yet
    juce::Component::SafePointer<MainComponent> safeThis (this);

    backgroundJob = std::make_unique<BackgroundJob> (files.size() == 1 ? "Importing \"" + files[0].getFileName() + "\"..."
                                                                       : "Importing " + juce::String (files.size()) + " files...",
        [files, sampleRate, saveFolder, clips, errors] (BackgroundJob& job)
        {
            for (int i = 0; i < files.size(); ++i)
            {
                // The progress bar covers all the files: each one gets its share.
                const auto progress = [&job, i, &files] (double fileProgress)
                {
                    job.setProgress ((i + fileProgress) / files.size());
                    return ! job.threadShouldExit();
                };

                auto result = AudioImport::importFile (files[i], sampleRate, saveFolder, progress);
                if (job.threadShouldExit())
                    return;

                if (result.clip != nullptr)
                    clips->push_back ({ files[i].getFileNameWithoutExtension(), result.clip });
                else
                    errors->add (result.error);
            }
        },
        [safeThis, clips, errors, trackIndex, startBeat] (bool cancelled)
        {
            juce::MessageManager::callAsync ([safeThis, clips, errors, trackIndex, startBeat, cancelled]
            {
                if (safeThis == nullptr)
                    return;
                safeThis->backgroundJob.reset();

                if (cancelled)
                {
                    // Any copies already made are unused, so the next save moves them to the Recycle Bin.
                    return;
                }

                safeThis->tracksBody.addImportedClips (*clips, trackIndex, startBeat);

                if (! errors->isEmpty())
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                            "Some files couldn't be imported",
                                                            errors->joinIntoString ("\n"));
            });
        });

    backgroundJob->launchThread();
}

//==============================================================================
// Import: MIDI files (from other music apps, websites, or AI tools that write songs)

void MainComponent::chooseMidiFileToImport()
{
    if (transport.isRecording || backgroundJob != nullptr)
        return;

    fileChooser = std::make_unique<juce::FileChooser> ("Import a MIDI file", juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                                                                                 .getChildFile ("Downloads"),
                                                       "*.mid;*.midi;*.smf;*.kar");
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectMultipleItems
                                  | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
                              {
                                  const auto results = chooser.getResults();
                                  if (results.isEmpty())
                                      return; // cancelled

                                  // At the playhead (on a bar line), on new tracks; an empty song starts at the beginning.
                                  const double beatsPerBar = transport.getQuarterNotesPerBar();
                                  const double beat = tracksBody.hasAnyRegions()
                                                          ? std::floor (transport.startPosition.load() / beatsPerBar + 1.0e-6) * beatsPerBar
                                                          : 0.0;
                                  importMidiFiles (juce::Array<juce::File> (results.getRawDataPointer(), results.size()), -1, beat);
                              });
}

void MainComponent::importMidiFiles (juce::Array<juce::File> files, int instrumentIndex, double startBeat)
{
    if (transport.isRecording || files.isEmpty())
        return;

    // MIDI files are small: reading them is instant, no progress bar needed.
    std::vector<MidiImport::Part> parts;
    juce::StringArray errors;
    double fileBpm = 0.0;
    int fileTop = 0, fileBottom = 0;
    for (const auto& file : files)
    {
        auto result = MidiImport::read (file);
        if (result.error.isNotEmpty())
            errors.add (result.error);
        if (fileBpm <= 0.0 && result.bpm > 0.0)
        {
            fileBpm = result.bpm;
            fileTop = result.timeSigNumerator;
            fileBottom = result.timeSigDenominator;
        }
        for (auto& part : result.parts)
            parts.push_back (std::move (part));
    }

    if (! parts.empty())
    {
        // An empty song takes the file's tempo (and time signature, if BandSketch has
        // it), so it plays as written. A song you've started keeps its own tempo:
        // the notes stay on their beats and just play at your speed.
        if (! tracksBody.hasAnyRegions() && fileBpm > 0.0)
        {
            transport.bpm = juce::jlimit (40.0, 240.0, (double) juce::roundToInt (fileBpm));
            const std::pair<int, int> supported[] = { { 2, 4 }, { 3, 4 }, { 4, 4 }, { 5, 4 }, { 6, 8 }, { 7, 8 } };
            for (auto [top, bottom] : supported)
                if (top == fileTop && bottom == fileBottom)
                {
                    transport.timeSigNumerator = top;
                    transport.timeSigDenominator = bottom;
                }
            positionDisplay.refresh();
            ruler.repaint();
        }

        const int notPlaced = tracksBody.addImportedMidiParts (parts, instrumentIndex, startBeat);
        if (notPlaced > 0)
            errors.add (juce::String (notPlaced) + (notPlaced == 1 ? " part didn't fit" : " parts didn't fit")
                        + ": BandSketch has room for 8 instrument tracks. Delete a track you don't need and import again.");
        markSongChanged();
        shownSmartControlsTrack = -2; // refresh the panel at the bottom (the Drummer, for a drum part)
        repaint();
    }

    if (! errors.isEmpty())
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                parts.empty() ? "Couldn't import that MIDI file" : "Some of it couldn't be imported",
                                                errors.joinIntoString ("\n"));
}

//==============================================================================
// Pitch correction

void MainComponent::updatePitchCorrection()
{
    // One recording at a time is corrected on a background thread (about a second
    // for 2 minutes of singing). Until it's ready, the track plays as it was.
    if (pitchJob != nullptr)
    {
        if (! pitchJob->done.load())
            return;
        pitchThread.join();
        for (int track = 0; track < audioTracks.size(); ++track)
            if (audioTracks[track].id == pitchJob->trackId)
                audioTracks[track].setCorrectedClip (pitchJob->clip, pitchJob->result, pitchJob->amount, pitchJob->key);
        pitchJob.reset();
    }

    // Which key each track corrects to: the song's, if it has one and the
    // track's "Limit to key" is on; otherwise any note. (Changing either
    // makes the recordings get corrected again, below.)
    const int songKey = transport.songKey.load();
    for (int track = 0; track < audioTracks.size(); ++track)
        audioTracks[track].pitchKey = SongKey::isSet (songKey) && audioTracks[track].pitchLimitToKey.load() ? songKey : SongKey::notSet;

    for (int track = 0; track < audioTracks.size(); ++track)
    {
        auto& audioTrack = audioTracks[track];
        audioTrack.forgetUnusedCorrections();
        if (auto clip = audioTrack.findClipNeedingCorrection())
        {
            pitchJob = std::make_unique<PitchJob>();
            pitchJob->trackId = audioTrack.id;
            pitchJob->amount = audioTrack.pitchCorrection.load();
            pitchJob->key = audioTrack.pitchKey.load();
            pitchJob->clip = std::move (clip);
            pitchThread = std::thread ([job = pitchJob.get()]
            {
                job->result = AudioTrack::makeCorrectedClip (*job->clip, job->amount, job->key);
                job->done = true;
            });
            return;
        }
    }
}

//==============================================================================
// Add Harmony: find the song's chords, then sing along with them

void MainComponent::addHarmony (const TracksComponent::HarmonyRequest& request)
{
    if (transport.isRecording || backgroundJob != nullptr)
        return;

    const auto say = [this] (const juce::String& message)
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::InfoIcon).withTitle ("Add Harmony")
                                          .withMessage (message).withButton ("OK", 0).withAssociatedComponent (this), nullptr);
    };

    const int key = transport.songKey.load();
    if (! SongKey::isSet (key))
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon).withTitle ("Add Harmony")
                                          .withMessage ("Harmonies need to know your song's key, so they pick notes that fit.\n\n"
                                                        "BandSketch can listen to your song and suggest one. Then choose Add Harmony again.")
                                          .withButton ("Suggest a Key", 1).withButton ("Cancel", 0).withAssociatedComponent (this),
                                      [safeThis = juce::Component::SafePointer<MainComponent> (this)] (int button)
                                      {
                                          if (safeThis != nullptr && button == 1)
                                              safeThis->suggestSongKey();
                                      });
        return;
    }
    if (! tracksBody.hasRoomForHarmony (request))
        return say ("There's no room for more tracks (the most is " + juce::String (AudioTrackList::maxTracks) + "). Delete one first.");
    if (transport.isPlaying)
        togglePlay(); // stop first

    // Everything the job needs, copied here on the UI thread. (Recordings are shared, not copied.)
    struct Job
    {
        std::vector<AudioRegion> voice, others;
        ChordFinder chordFinder { 0 };
        float pitchCorrection = 0.0f;
        int pitchKey = -1;
        std::vector<TracksComponent::HarmonyPart> parts;
        bool foundChords = false;
        juce::String voiceName; // the voice's track
    };
    auto job = std::make_shared<Job>();
    const double bpm = transport.bpm.load();
    const auto samplesPerBeat = [bpm] (const AudioRegion& r) { return r.clip->sampleRate * 60.0 / bpm; };

    job->chordFinder = ChordFinder ((int) std::ceil (tracksBody.getMusicEnd()) + 1);
    for (int track = 0; track < audioTracks.size(); ++track)
    {
        auto& audioTrack = audioTracks[track];
        if (audioTrack.id == request.trackId)
        {
            job->voiceName = audioTrack.name;
            job->pitchCorrection = audioTrack.pitchCorrection.load();
            job->pitchKey = audioTrack.pitchLimitToKey.load() ? key : SongKey::notSet;
            for (const auto& region : audioTrack.getRegions())
                if (region.startBeat < request.to && region.getEndBeat (samplesPerBeat (region)) > request.from)
                    job->voice.push_back (region);
        }
        else if (! audioTrack.muted.load())
            for (const auto& region : audioTrack.getRegions())
                job->others.push_back (region);
    }
    for (int index = 0; index < instrumentTracks.size(); ++index)
        if (! tracksBody.isDrumTrack (index) && ! instrumentTracks[index].midi.muted.load())
            for (const auto& region : instrumentTracks[index].midi.getRegions())
                if (region.notes != nullptr)
                    for (const auto& note : *region.notes)
                        if (! note.isPedal() && note.startBeat >= region.contentOffset && region.getNoteStart (note) < region.getEndBeat())
                            job->chordFinder.addNote (note.noteNumber, region.getNoteStart (note),
                                                      juce::jmin (note.lengthInBeats, region.getEndBeat() - region.getNoteStart (note)));

    std::vector<double> barStarts;
    for (const auto& section : tracksBody.getSections())
        barStarts.push_back (section.start);

    const int beatsPerBar = juce::jmax (1, juce::roundToInt (transport.getQuarterNotesPerBar()));
    const auto saveFolder = getRecordingsFolder();
    juce::Component::SafePointer<MainComponent> safeThis (this);

    backgroundJob = std::make_unique<BackgroundJob> ("Singing your harmony...",
        [job, request, key, samplesPerBeat, barStarts, beatsPerBar, saveFolder] (BackgroundJob& thread)
        {
            thread.setStatusMessage ("Listening to your song's chords...");
            for (size_t i = 0; i < job->others.size() && ! thread.threadShouldExit(); ++i)
            {
                const auto& r = job->others[i];
                const int from = (int) juce::jlimit ((juce::int64) 0, r.clip->getLength(), r.clipOffset);
                const int length = (int) juce::jmin (r.length, r.clip->getLength() - from);
                if (length > 0)
                    job->chordFinder.addAudio (r.clip->audio.getReadPointer (0, from), length, samplesPerBeat (r), r.clip->sampleRate, r.startBeat);
                thread.setProgress (0.3 * (double) (i + 1) / (double) job->others.size());
            }

            // One voice at a time only: chords (a guitar, a piano) would come out as a mess.
            for (const auto& r : job->voice)
            {
                const int from = (int) juce::jlimit ((juce::int64) 0, r.clip->getLength(), r.clipOffset);
                ChordFinder justThis ((int) std::ceil (r.getEndBeat (samplesPerBeat (r))) + 1);
                if (justThis.addAudio (r.clip->audio.getReadPointer (0, from), (int) juce::jmin (r.length, r.clip->getLength() - from),
                                       samplesPerBeat (r), r.clip->sampleRate, r.startBeat) > 0.5)
                    return; // (no parts: it says so when it's done)
            }

            Harmony::Settings settings;
            settings.key = key;
            settings.chords = job->chordFinder.find (key, beatsPerBar, barStarts);
            job->foundChords = ! settings.chords.empty();

            thread.setStatusMessage ("Singing...");
            int done = 0;
            for (const auto voice : request.voices)
            {
                TracksComponent::HarmonyPart part { voice, {} };
                for (const auto& r : job->voice)
                {
                    if (thread.threadShouldExit())
                        return;

                    // The part of the recording to sing with, and half a second more on either side
                    // (so you can drag the new region's edges out a little).
                    const double rate = r.clip->sampleRate, spb = samplesPerBeat (r);
                    const auto first = juce::jmax ((juce::int64) 0, (juce::int64) std::llround ((request.from - r.startBeat) * spb));
                    const auto last = request.to >= r.getEndBeat (spb) ? r.length : (juce::int64) std::llround ((request.to - r.startBeat) * spb);
                    const auto extra = (juce::int64) (rate / 2.0);
                    const auto clipFrom = juce::jmax ((juce::int64) 0, r.clipOffset + first - extra);
                    const auto clipTo = juce::jmin (r.clip->getLength(), r.clipOffset + last + extra);
                    const auto lead = r.clipOffset + first - clipFrom;
                    if (last <= first || clipTo - clipFrom <= lead)
                        continue;

                    const int channels = r.clip->audio.getNumChannels(), length = (int) (clipTo - clipFrom);
                    juce::AudioBuffer<float> audio (channels, length);
                    for (int c = 0; c < channels; ++c)
                        audio.copyFrom (c, 0, r.clip->audio, c, (int) clipFrom, length);
                    auto sung = std::make_shared<const AudioClip> (std::move (audio), rate);
                    if (job->pitchCorrection > 0.0f) // sing with what you hear: the corrected voice
                        sung = AudioTrack::makeCorrectedClip (*sung, job->pitchCorrection, job->pitchKey);

                    settings.samplesPerBeat = spb;
                    settings.startBeat = r.startBeat + (double) (clipFrom - r.clipOffset) / spb;
                    std::vector<Harmony::Note> notes;
                    auto voices = Harmony::sing (sung->audio.getArrayOfReadPointers(), channels, length, rate, settings, voice, &notes);
                    thread.setProgress (0.3 + 0.7 * ++done / (double) (job->voice.size() * request.voices.size()));
                    if (notes.empty())
                        continue; // nobody sings here

                    juce::AudioBuffer<float> result (channels, length);
                    for (int c = 0; c < channels; ++c)
                        result.copyFrom (c, 0, voices[(size_t) c].data(), length);
                    auto clip = std::make_shared<const AudioClip> (std::move (result), rate);
                    const auto name = TracksComponent::getHarmonyName (job->voiceName, voice);
                    clip->saveToWavFile (saveFolder, juce::File::createLegalFileName (name)); // (if that fails, saving the song tries again)

                    AudioRegion region;
                    region.name = name;
                    region.clip = clip;
                    region.startBeat = r.startBeat + (double) first / spb;
                    region.clipOffset = lead;
                    region.length = juce::jmin (last - first, (juce::int64) length - lead);
                    const auto tiny = (juce::int64) (0.005 * rate); // no clicks where it's cut
                    region.fadeIn = first == 0 ? juce::jmax (tiny, r.fadeIn) : tiny;
                    region.fadeOut = last == r.length ? juce::jmax (tiny, r.fadeOut) : tiny;
                    part.regions.push_back (std::move (region));
                }
                if (! part.regions.empty())
                    job->parts.push_back (std::move (part));
            }
        },
        [safeThis, job, request, say] (bool cancelled)
        {
            juce::MessageManager::callAsync ([safeThis, job, request, say, cancelled]
            {
                if (safeThis == nullptr)
                    return;
                safeThis->backgroundJob.reset();
                if (cancelled)
                    return; // (files already made are unused, so the next save moves them to the Recycle Bin)
                if (job->parts.empty())
                    return say ("BandSketch couldn't hear any clear singing there. Add Harmony works on one voice at a time, not on guitar chords.");

                safeThis->tracksBody.addHarmonyParts (request.trackId, job->parts);
                safeThis->showStatusMessage (juce::String (job->foundChords ? "Harmony added, following your song's chords."
                                                                            : "Harmony added. (No guitar or keys to follow, so it follows the key.)")
                                             + " Ctrl+Z takes it off.");
            });
        });
    backgroundJob->launchThread();
}

void MainComponent::suggestSongKey()
{
    if (keyJob != nullptr)
        return; // already listening

    auto job = std::make_unique<KeyJob>();

    // What every audio track plays (just the part each region plays)...
    for (int track = 0; track < audioTracks.size(); ++track)
        for (const auto& region : audioTracks[track].getRegions())
            job->recordings.push_back ({ region.clip, region.clipOffset, region.length });

    // ...and the notes of the instrument tracks (not drums: they have no key).
    const double secondsPerBeat = 60.0 / transport.bpm.load();
    for (int index = 0; index < instrumentTracks.size(); ++index)
    {
        if (tracksBody.isDrumTrack (index))
            continue;
        for (const auto& region : instrumentTracks[index].midi.getRegions())
            if (region.notes != nullptr)
                for (const auto& note : *region.notes)
                    if (! note.isPedal() && note.startBeat >= region.contentOffset && note.startBeat < region.contentOffset + region.length)
                        job->finder.addNote (note.noteNumber, note.lengthInBeats * secondsPerBeat);
    }

    if (job->recordings.empty() && job->finder.getTotalSeconds() < 2.0)
    {
        offerKey ({}); // nothing to listen to
        return;
    }

    showStatusMessage ("Listening to your song for its key...");
    keyJob = std::move (job);
    keyThread = std::thread ([job = keyJob.get()]
    {
        for (const auto& piece : job->recordings)
        {
            const auto& audio = piece.clip->audio;
            const auto start = juce::jlimit ((juce::int64) 0, (juce::int64) audio.getNumSamples(), piece.start);
            const auto length = juce::jlimit ((juce::int64) 0, (juce::int64) audio.getNumSamples() - start, piece.length);
            job->finder.addRecording (audio.getReadPointer (0, (int) start), (int) length, piece.clip->sampleRate);
        }
        job->result = job->finder.guess();
        job->done = true;
    });
}

void MainComponent::updateKeySuggestion()
{
    if (keyJob == nullptr || ! keyJob->done.load())
        return;
    keyThread.join();
    const auto guess = keyJob->result;
    keyJob.reset();
    offerKey (guess);
}

void MainComponent::offerKey (const KeyFinder::Guess& guess)
{
    if (! SongKey::isSet (guess.key))
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::InfoIcon)
                                          .withTitle ("Song key")
                                          .withMessage ("BandSketch couldn't hear a clear key yet. Record some singing or playing "
                                                        "first (drums on their own don't have a key).\n\n"
                                                        "If you know the key, pick it from KEY at the top.")
                                          .withButton ("OK", 0)
                                          .withAssociatedComponent (this),
                                      nullptr);
        return;
    }

    // Not sure (a weak match), or two keys fit about equally well? Then offer both.
    const bool unsure = guess.match < 0.45;
    const bool offerBoth = (unsure || guess.closeCall) && SongKey::isSet (guess.runnerUp);
    const auto best = SongKey::name (guess.key), next = SongKey::name (guess.runnerUp);

    juce::String message;
    if (unsure && offerBoth)
        message << "BandSketch isn't sure about this one. Its best guesses are " << best << " and " << next << ".\n\n"
                << "If you know the song's chords, picking the key yourself from the KEY menu is best.";
    else if (offerBoth)
        message << "Your song sounds like " << best << ", or possibly " << next << ".";
    else
        message << "Your song sounds like " << best << ".";
    message << "\n\nPitch Correction will keep sung notes in the key you choose.";

    enum { cancelButton = 0, bestButton = 1, nextButton = 2 };
    auto options = juce::MessageBoxOptions()
                       .withIconType (juce::MessageBoxIconType::QuestionIcon)
                       .withTitle ("Song key")
                       .withMessage (message)
                       .withButton ("Use " + best, bestButton);
    if (offerBoth)
        options = options.withButton ("Use " + next, nextButton);
    options = options.withButton ("Cancel", cancelButton).withAssociatedComponent (this);

    juce::AlertWindow::showAsync (options, [safeThis = juce::Component::SafePointer<MainComponent> (this), guess] (int result)
    {
        if (safeThis == nullptr)
            return;
        if (result == bestButton)
            safeThis->positionDisplay.setKey (guess.key);
        else if (result == nextButton)
            safeThis->positionDisplay.setKey (guess.runnerUp);
    });
}

//==============================================================================
// Smart Controls

void MainComponent::updateSmartControls()
{
    smartControls.setSongKey (transport.songKey.load()); // (cheap when it hasn't changed)

    // The panel follows the selected (record) track. A Drums track shows the
    // Drummer instead (unless you asked for its Sound).
    const int track = tracksBody.getRecordTrackIndex();
    const bool isDrums = getSelectedDrumTrack() >= 0;
    const bool wantDrummer = isDrums && ! drumsShowSound;
    smartControls.setPlayButton (! TrackLayout::isInstrumentTrack (track) ? "" : isDrums ? "Play drums" : "Play keys");
    if (track == shownSmartControlsTrack && wantDrummer == drummerShown)
        return;

    if (track != shownSmartControlsTrack && shownSmartControlsTrack != -2)
        drumsShowSound = false; // another track: Drums tracks start on the Drummer again

    shownSmartControlsTrack = track;
    drummerShown = isDrums && ! drumsShowSound;
    smartControls.setDrummerButtonVisible (isDrums);
    if (drummerShown)
        refreshDrummerPanel();
    resized();

    if (const int index = TrackLayout::instrumentIndex (track); TrackLayout::isInstrumentTrack (track) && index < instrumentTracks.size())
        smartControls.showTrack (instrumentTracks[index].name, instrumentTracks[index].colour, &instrumentTracks[index].effects);
    else if (track >= 0 && track < audioTracks.size())
        smartControls.showTrack (audioTracks[track].name, audioTracks[track].colour, &audioTracks[track].effects,
                                 &audioTracks[track].pitchCorrection, &audioTracks[track].pitchLimitToKey);
    else
        smartControls.showTrack ({}, Theme::textMuted, nullptr);
}

std::vector<SmartControlsPanel::TrackSound> MainComponent::getOtherTrackSounds() const
{
    // From top to bottom, like on the screen.
    std::vector<SmartControlsPanel::TrackSound> sounds;
    for (int row = 0; row < tracksBody.getNumRows(); ++row)
    {
        const int track = tracksBody.getTrackOnRow (row);
        if (track == tracksBody.getRecordTrackIndex())
            continue;
        if (TrackLayout::isInstrumentTrack (track))
        {
            const auto& t = instrumentTracks[TrackLayout::instrumentIndex (track)];
            sounds.push_back ({ t.name, t.colour, t.effects.getAllKnobs() });
        }
        else
        {
            const auto& t = audioTracks[track];
            sounds.push_back ({ t.name, t.colour, t.effects.getAllKnobs(), true, t.pitchCorrection.load(), t.pitchLimitToKey.load() });
        }
    }
    return sounds;
}

int MainComponent::getSelectedDrumTrack() const
{
    const int track = tracksBody.getRecordTrackIndex();
    const int index = TrackLayout::instrumentIndex (track);
    return TrackLayout::isInstrumentTrack (track) && index < instrumentTracks.size() && tracksBody.isDrumTrack (index) ? index : -1;
}

void MainComponent::refreshDrummerPanel()
{
    if (const int index = getSelectedDrumTrack(); index >= 0)
        drummerPanel.showTrack (instrumentTracks[index].name, instrumentTracks[index].colour,
                                tracksBody.getDrummerSettings (index), tracksBody.hasDrummerPart (index));
}

void MainComponent::closeEditorIfItsRegionIsGone()
{
    auto isGone = [] (MidiTrack* track, int regionId)
    {
        if (track == nullptr)
            return false;
        for (const auto& region : track->getRegions())
            if (region.id == regionId)
                return false;
        return true;
    };

    if ((pianoRoll.isVisible() && isGone (pianoRoll.getShownTrack(), pianoRoll.getShownRegionId()))
        || (stepSequencer.isVisible() && isGone (stepSequencer.getShownTrack(), stepSequencer.getShownRegionId())))
        closePianoRoll();
}

//==============================================================================
// Quantize

namespace
{
    // Menu item IDs <-> grid sizes in beats (see the menu set-up in the constructor).
    double gridForMenuId (int id)    { return id <= 1 ? 0.0 : (id == 333 ? 1.0 / 3.0 : id == 167 ? 1.0 / 6.0 : id / 1000.0); }
    int menuIdForGrid (double grid)  { return grid <= 0.0 ? 1 : juce::roundToInt (grid * 1000.0); }
}

void MainComponent::updateQuantizeControls()
{
    // Called 30 times a second: make the menus show the selected region's settings.
    const auto region = tracksBody.getSelectedMidiRegion();

    // Only shown while an instrument region is selected.
    const bool show = region.has_value() && ! showingMixer; // (nor in the mixer: there are no regions to see)
    regionLabel.setVisible (show);
    quantizeMenu.setVisible (show);
    strengthMenu.setVisible (show);
    strengthMenu.setEnabled (region.has_value() && region->quantizeGrid > 0.0);

    if (! region)
        return;

    regionLabel.setText ("Timing of \"" + region->name + "\"", juce::dontSendNotification);
    // dontSendNotification: we're SHOWING the setting, not changing it.
    quantizeMenu.setSelectedId (menuIdForGrid (region->quantizeGrid), juce::dontSendNotification);
    strengthMenu.setSelectedId (juce::roundToInt (region->quantizeStrength * 100.0f), juce::dontSendNotification);
}

void MainComponent::applyQuantizeFromControls()
{
    const double grid = gridForMenuId (quantizeMenu.getSelectedId());
    if (grid > 0.0)
        lastQuantizeGrid = grid;

    tracksBody.setSelectedRegionQuantize (grid, strengthMenu.getSelectedId() / 100.0f);
    updateQuantizeControls();
}

void MainComponent::toggleQuantize()
{
    // Q flips the selected region between your original timing and quantized,
    // so you can easily compare the two.
    const auto region = tracksBody.getSelectedMidiRegion();
    if (! region)
        return;

    tracksBody.setSelectedRegionQuantize (region->quantizeGrid > 0.0 ? 0.0 : lastQuantizeGrid,
                                          region->quantizeStrength);
    updateQuantizeControls();
}

void MainComponent::updateZoom()
{
    // Auto-zoom: show at least 8 bars, and zoom out as the song gets longer, so
    // everything always fits. (While you drag a region, the zoom holds still,
    // otherwise the timeline would shift under your mouse.)
    if (tracksBody.isDragging())
        return;

    const double samplesPerBeat = transport.getSamplesPerBeat (recorder.getSampleRate());
    double songEnd = juce::jmax (transport.currentPosition.load(), SongSections::getEnd (tracksBody.getSections()));

    for (int track = 0; track < audioTracks.size(); ++track)
        for (const auto& region : audioTracks[track].getRegions())
            songEnd = juce::jmax (songEnd, region.getEndBeat (transport.getSamplesPerBeat (region.clip->sampleRate)));

    for (int index = 0; index < instrumentTracks.size(); ++index)
        for (const auto& region : instrumentTracks[index].midi.getRegions())
            songEnd = juce::jmax (songEnd, region.getEndBeat());

    if (recorder.isRecording())
        songEnd = juce::jmax (songEnd, transport.recordStartPosition.load() + recorder.getLengthInSamples() / samplesPerBeat);

    const double beatsPerBar = transport.getQuarterNotesPerBar();
    const double visibleBars = juce::jmax (8.0, std::ceil (songEnd / beatsPerBar) + 2.0);
    const double width = juce::jmax (1, ruler.getWidth());

    fitPixelsPerBeat = width / (visibleBars * beatsPerBar);
    timelineLengthBeats = visibleBars * beatsPerBar;

    if (fitWholeSong)
    {
        timelineView.pixelsPerBeat = fitPixelsPerBeat;
        timelineView.scrollBeat = 0.0;
    }
    else
    {
        // While playing or recording, turn the page when the playhead reaches the right edge.
        const double shownBeats = width / timelineView.pixelsPerBeat;
        const double playhead = transport.currentPosition.load();
        if ((transport.isPlaying || transport.isRecording)
             && (playhead > timelineView.scrollBeat + shownBeats * 0.95 || playhead < timelineView.scrollBeat))
            timelineView.scrollBeat = playhead - shownBeats * 0.05;

        // Room to scroll a few bars past the end of the song.
        timelineLengthBeats = juce::jmax (timelineLengthBeats, timelineView.scrollBeat + shownBeats);
        timelineView.scrollBeat = juce::jlimit (0.0, juce::jmax (0.0, timelineLengthBeats - shownBeats), timelineView.scrollBeat);
    }

    // The scrollbar shows which part of the song you're looking at.
    timelineScrollBar.setRangeLimits (0.0, timelineLengthBeats, juce::dontSendNotification);
    timelineScrollBar.setCurrentRange (timelineView.scrollBeat, width / timelineView.pixelsPerBeat, juce::dontSendNotification);
    zoomFitButton.setEnabled (! fitWholeSong);
    timelineScrollBar.setVisible (! fitWholeSong); // nothing to scroll when the whole song fits
}

void MainComponent::zoomAround (float x, double factor)
{
    // Zoom in or out, keeping the beat under the mouse where it is.
    const double beatUnderMouse = timelineView.xToBeat (x);
    constexpr double maxPixelsPerBeat = 480.0; // (a 1/16 note is 120 pixels wide)
    const double newPixelsPerBeat = juce::jlimit (fitPixelsPerBeat, juce::jmax (fitPixelsPerBeat, maxPixelsPerBeat),
                                                  timelineView.pixelsPerBeat * factor);

    fitWholeSong = newPixelsPerBeat <= fitPixelsPerBeat * 1.001; // zoomed all the way out = back to "fit"
    timelineView.pixelsPerBeat = newPixelsPerBeat;
    timelineView.scrollBeat = beatUnderMouse - x / newPixelsPerBeat;

    updateZoom();
    ruler.repaint();
    tracksBody.repaint();
}

void MainComponent::scrollTimelineBy (float pixels)
{
    if (fitWholeSong)
        return; // the whole song is showing: nothing to scroll to

    timelineView.scrollBeat += pixels / timelineView.pixelsPerBeat;
    updateZoom();
    ruler.repaint();
    tracksBody.repaint();
}

void MainComponent::showMixer (bool shouldShow)
{
    showingMixer = shouldShow;
    mixerButton.setButtonText (showingMixer ? "Tracks" : "Mixer");

    if (showingMixer)
    {
        updateMixerStrips();
        mixer.refresh();
        tracksBody.clearGroup(); // (so Delete can't remove a whole selection you can't see)
    }

    mixer.setVisible (showingMixer);
    songStrip.setVisible (showingMixer);
    updateQuantizeControls(); // (they give up their row to the song strip in a small window)
    if (showingMixer)
        updateSongStrip();
    for (auto* timelinePart : std::initializer_list<juce::Component*> { &ruler, &foldAllButton, &tracksViewport, &timelineScrollBar, &zoomFitButton })
        timelinePart->setVisible (! showingMixer);
    updateSectionStrip();
}

void MainComponent::updateSectionStrip()
{
    const bool hasSections = ! tracksBody.getSections().empty();
    addSectionsButton.setVisible (! showingMixer && ! hasSections);
    if (const bool show = ! showingMixer && hasSections; show != sectionStrip.isVisible())
    {
        sectionStrip.setVisible (show);
        resized(); // (it needs a row of its own)
    }
    sectionStrip.refresh();
}

void MainComponent::updateSongStrip()
{
    std::vector<SongShape::Track> tracks;
    int selected = -1;
    juce::String name;
    juce::Colour colour;

    for (const int trackNumber : tracksBody.getTrackOrder())
    {
        const bool isSelected = trackNumber == tracksBody.getRecordTrackIndex();
        if (isSelected)
            selected = (int) tracks.size();

        SongShape::Track info;
        const auto describe = [&] (const auto& track)
        {
            info.automation = track.volumeAutomation.getPoints();
            info.volume = track.volume;
            if (isSelected)
            {
                name = track.name;
                colour = track.colour;
            }
        };
        if (TrackLayout::isInstrumentTrack (trackNumber))
        {
            const auto& track = instrumentTracks[TrackLayout::instrumentIndex (trackNumber)];
            describe (track);
            info.notes = track.midi.getRegions();
            info.muted = track.midi.muted;
        }
        else
        {
            const auto& track = audioTracks[trackNumber];
            describe (track);
            info.recordings = track.getRegions();
            info.muted = track.muted;
        }
        tracks.push_back (std::move (info));
    }
    songStrip.setSong (tracks, selected, name, colour);
}

void MainComponent::movePlayheadTo (double beat)
{
    transport.moveTo (beat);

    // Zoomed in, and it's out of sight? Bring the timeline along.
    const double shownBeats = ruler.getWidth() / timelineView.pixelsPerBeat;
    if (! fitWholeSong && (beat < timelineView.scrollBeat || beat > timelineView.scrollBeat + shownBeats * 0.95))
        timelineView.scrollBeat = juce::jmax (0.0, beat - shownBeats * 0.1);
    updateZoom();
    ruler.repaint();
    tracksBody.repaint();
}

void MainComponent::updateMixerStrips()
{
    // Left to right in the same order as the tracks on the timeline (top to bottom),
    // so moving a track there moves its strip here too.
    std::vector<MixerComponent::StripInfo> strips;

    for (const int trackNumber : tracksBody.getTrackOrder())
    {
        if (TrackLayout::isInstrumentTrack (trackNumber))
        {
            const int index = TrackLayout::instrumentIndex (trackNumber);
            auto& track = instrumentTracks[index];
            strips.push_back ({ track.name, track.colour, &track.volume, &track.pan, &track.midi.muted, &track.midi.soloed,
                                [this, index] { return shownInstrumentLevels[(size_t) index]; }, 1.0, 0.8 });
        }
        else
        {
            const int index = trackNumber;
            auto& track = audioTracks[index];
            strips.push_back ({ track.name, track.colour, &track.volume, &track.pan, &track.muted, &track.soloed,
                                [this, index] { return shownTrackLevels[(size_t) index]; }, 1.0, 1.0 });
        }
    }

    MixerComponent::StripInfo master { "Master", juce::Colours::white, &masterVolume, nullptr, nullptr, nullptr,
                                       [this] { return shownMasterLevel; }, 2.0, 1.0 };

    mixer.setStrips (std::move (strips), std::move (master));

    const auto order = tracksBody.getTrackOrder();
    const auto selected = std::find (order.begin(), order.end(), tracksBody.getRecordTrackIndex());
    mixer.setSelected (selected != order.end() ? (int) std::distance (order.begin(), selected) : -1);
}

void MainComponent::zoomToFit()
{
    fitWholeSong = true;
    updateZoom();
    ruler.repaint();
    tracksBody.repaint();
}

void MainComponent::scrollBarMoved (juce::ScrollBar*, double newRangeStart)
{
    if (fitWholeSong)
        return;

    timelineView.scrollBeat = newRangeStart;
    ruler.repaint();
    tracksBody.repaint();
}

//==============================================================================
// Devices

void MainComponent::changeListenerCallback (juce::ChangeBroadcaster*)
{
    // Something changed: a device was plugged in or unplugged, or settings were changed.
    if (audioSettingsOpen)
    {
        // You're picking devices in Audio Settings: that's your new choice. Save it straight
        // away (so reconnecting below never switches you back to your OLD choice).
        saveAudioSettings();
    }
    else
    {
        // A device came or went by itself. Something NEW plugged in? Use it, like GarageBand.
        // Otherwise we deliberately do NOT save here: if your USB mic is unplugged, Windows
        // falls back to the laptop's speakers and mic, and saving that would forget your
        // choice. Instead, go back to your device if it's here again.
        // (If the sound stopped, watchTheSound() is already on it, without rushing. Trying here
        // too would go round and round: every try brings us back here.)
        if (! switchToNewlyPluggedInDevice() && ! soundWatch.isLost())
            reconnectPreferredAudioDevice();
    }
    updateStatusText();
}

void MainComponent::saveAudioSettings()
{
    if (auto state = deviceManager.createStateXml())
    {
        appSettings->setValue ("audioDeviceState", state.get());
        appSettings->saveIfNeeded();
    }
}

void MainComponent::reconnectPreferredAudioDevice()
{
    // Which devices did you choose last time?
    const auto saved = appSettings->getXmlValue ("audioDeviceState");
    if (saved == nullptr)
        return;

    const auto wantedType   = saved->getStringAttribute ("deviceType");
    const auto wantedOutput = saved->getStringAttribute ("audioOutputDeviceName");
    const auto wantedInput  = saved->getStringAttribute ("audioInputDeviceName");

    auto setup = deviceManager.getAudioDeviceSetup();
    if (setup.outputDeviceName == wantedOutput && setup.inputDeviceName == wantedInput)
        return; // already using them

    auto* type = deviceManager.getCurrentDeviceTypeObject();
    if (type == nullptr)
        return;

    if (type->getTypeName() != wantedType)
    {
        // You chose another kind of driver (e.g. ASIO), but your interface wasn't
        // plugged in when BandSketch started. Is it back? Then switch to it.
        for (auto* other : deviceManager.getAvailableDeviceTypes())
        {
            if (other->getTypeName() != wantedType)
                continue;
            other->scanForDevices();
            if (wantedOutput.isNotEmpty() && other->getDeviceNames (false).contains (wantedOutput))
            {
                deviceManager.setCurrentAudioDeviceType (wantedType, true);
                auto wanted = deviceManager.getAudioDeviceSetup();
                wanted.outputDeviceName = wantedOutput;
                wanted.inputDeviceName = wantedInput;
                wanted.useDefaultInputChannels = wanted.useDefaultOutputChannels = true;
                deviceManager.setAudioDeviceSetup (wanted, true);
            }
        }
        return;
    }

    // Are they plugged in right now?
    const bool outputAvailable = wantedOutput.isEmpty() || type->getDeviceNames (false).contains (wantedOutput);
    const bool inputAvailable  = wantedInput.isEmpty()  || type->getDeviceNames (true).contains (wantedInput);

    if (outputAvailable && inputAvailable)
    {
        setup.outputDeviceName = wantedOutput;
        setup.inputDeviceName = wantedInput;
        deviceManager.setAudioDeviceSetup (setup, true);
    }
}

void MainComponent::updateStatusText()
{
    // Two dots: the audio device and the MIDI keyboard. The details go in the tooltip.
    juce::String details;

    if (soundWatch.isLost())
    {
        deviceStatus.setAudio (false, "Sound stopped - reconnecting...");
        details << "Lost the connection to " << (lostSetup.outputDeviceName.isNotEmpty() ? lostSetup.outputDeviceName : lostSetup.inputDeviceName)
                << ".\nAnother program may be using it. BandSketch keeps trying to get it back.";
    }
    else if (auto* device = deviceManager.getCurrentAudioDevice())
    {
        const auto setup = deviceManager.getAudioDeviceSetup();
        const auto sampleRate = device->getCurrentSampleRate();
        const auto bufferSize = device->getCurrentBufferSizeSamples();

        deviceStatus.setAudio (true, "Audio ready");
        details << "Input: " << setup.inputDeviceName << "\nOutput: " << setup.outputDeviceName
                << "\n" << device->getTypeName() << ", " << juce::String (juce::roundToInt (sampleRate)) << " Hz, "
                << juce::String (1000.0 * bufferSize / sampleRate, 1) << " ms buffer";
    }
    else
    {
        deviceStatus.setAudio (false, "No audio device - click to choose one");
        details << "No audio device is open.";
    }

    juce::StringArray listening;
    for (const auto& device : juce::MidiInput::getAvailableDevices())
        if (deviceManager.isMidiInputDeviceEnabled (device.identifier))
            listening.add (device.name);

    if (listening.isEmpty())
        deviceStatus.setMidi (false, "No MIDI keyboard  -  press K to use your computer's keys");
    else
        deviceStatus.setMidi (true, listening[0] + (lastNoteText.isNotEmpty() ? "  -  " + lastNoteText : juce::String()));

    details << "\n\nMIDI: " << (listening.isEmpty() ? juce::String ("no keyboard found - plug one in")
                                                    : "listening to " + listening.joinIntoString (", "))
            << "\n\nClick to open the audio settings.";
    deviceStatus.setTooltip (details);

    statusLabel.setText ({}, juce::dontSendNotification); // (clears any "Saved ..." message)
}

void MainComponent::showAudioSettings()
{
    if (audioSettingsOpen)
        return; // (it's already open)

    // JUCE's ready-made device picker (the same panel you saw in AudioPluginHost),
    // with one addition: when the dialog closes, it saves your choice.
    struct SettingsPanel : public juce::AudioDeviceSelectorComponent
    {
        using AudioDeviceSelectorComponent::AudioDeviceSelectorComponent; // reuse its constructor
        ~SettingsPanel() override { if (onClose) onClose(); }
        std::function<void()> onClose;
    };

    auto* selector = new SettingsPanel (deviceManager,
                                        0, 2,   // min/max input channels
                                        0, 2,   // min/max output channels
                                        true,   // show MIDI inputs
                                        false,  // no MIDI output picker
                                        true,   // show channels as stereo pairs
                                        false);
    selector->setSize (520, 480);

    RecordingDelayPanel::Hooks hooks;
    hooks.deviceDescription = [this]
    {
        if (deviceManager.getCurrentAudioDevice() == nullptr)
            return juce::String();
        const auto setup = deviceManager.getAudioDeviceSetup();
        return (setup.inputDeviceName.isEmpty() ? juce::String ("(no input)") : setup.inputDeviceName)
               + juce::String (" -> ") + setup.outputDeviceName;
    };
    hooks.reportedMs = [this] { return getReportedDelayMs(); };
    hooks.deviceDetails = [this]
    {
        auto* device = deviceManager.getCurrentAudioDevice();
        if (device == nullptr)
            return juce::String();
        return "Driver type: " + device->getTypeName()
             + "\nSample rate: " + juce::String (juce::roundToInt (device->getCurrentSampleRate())) + " Hz"
             + "\nBuffer: " + juce::String (device->getCurrentBufferSizeSamples()) + " samples"
             + "\nBandSketch " + juce::String (JUCE_APPLICATION_VERSION_STRING);
    };
    hooks.getFixMs = [this] { return getRecordingDelayFixMs(); };
    hooks.setFixMs = [this] (double ms) { setRecordingDelayFixMs (ms); };
    hooks.startMeasuring = [this] { return startMeasuringDelay(); };
    hooks.isMeasuring = [this] { return latencyMeasurer.isActive(); };
    hooks.finishMeasuring = [this] { return latencyMeasurer.analyse(); };
    hooks.cancelMeasuring = [this] { latencyMeasurer.cancel(); };

    // The device picker on top, recording timing underneath.
    struct SettingsContent : public juce::Component
    {
        SettingsContent (juce::Component* top, RecordingDelayPanel::Hooks h) : picker (top), timing (std::move (h))
        {
            addAndMakeVisible (*picker);
            addAndMakeVisible (timing);
            setSize (picker->getWidth(), picker->getHeight() + RecordingDelayPanel::preferredHeight);
        }
        void resized() override
        {
            auto area = getLocalBounds();
            timing.setBounds (area.removeFromBottom (RecordingDelayPanel::preferredHeight));
            picker->setBounds (area);
        }
        std::unique_ptr<juce::Component> picker;
        RecordingDelayPanel timing;
    };

    // SafePointer becomes null if MainComponent is gone (e.g. the app is quitting).
    audioSettingsOpen = true;
    selector->onClose = [safeThis = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safeThis != nullptr)
        {
            safeThis->audioSettingsOpen = false;
            safeThis->saveAudioSettings();
        }
    };

    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned (new SettingsContent (selector, std::move (hooks)));
    options.dialogTitle = "Audio Settings";
    options.dialogBackgroundColour = getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId);
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = false;
    options.launchAsync();
}

//==============================================================================
// Drawing

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (Theme::background);
}

//==============================================================================
// The top bar

void MainComponent::updateTopBar()
{
    // Record throbs during the count-in.
    const bool countingIn = transport.isPlaying && transport.isRecording
                            && transport.currentPosition.load() < transport.recordStartPosition.load();
    if (countingIn)
    {
        const double phase = transport.currentPosition.load() / transport.getQuarterNotesPerClick();
        recordButton.setPulse ((float) (1.0 - (phase - std::floor (phase))));
    }
    else
    {
        recordButton.setPulse (-1.0f);
    }

    // The cycle can also be switched by the ruler or the C key.
    const bool cycleOn = transport.cycleEnabled && transport.cycleEnd > transport.cycleStart;
    if (cycleButton.getToggleState() != cycleOn)
        cycleButton.setToggleState (cycleOn, juce::dontSendNotification);

    positionDisplay.refresh();
}

void MainComponent::toggleCycle()
{
    // No cycle set yet? Make one: 4 bars from the bar the playhead is in.
    if (transport.cycleEnd <= transport.cycleStart)
    {
        const double barLength = transport.getQuarterNotesPerBar();
        const double start = std::floor (transport.startPosition.load() / barLength) * barLength;
        transport.cycleStart = start;
        transport.cycleEnd = start + 4.0 * barLength;
        transport.cycleEnabled = true;
    }
    else
    {
        transport.cycleEnabled = ! transport.cycleEnabled;
    }

    ruler.repaint();
    markSongChanged();
    updateTopBar();
}

void MainComponent::showSmartControlsPanel (bool shouldShow)
{
    smartControlsShown = shouldShow;
    smartControlsButton.setToggleState (shouldShow, juce::dontSendNotification);
    if (appSettings != nullptr)
        appSettings->setValue ("showSmartControls", shouldShow);
    resized();
}

void MainComponent::showTuner (bool shouldShow)
{
    if (shouldShow && keyboardShown)
        showKeyboard (false);

    // The tuner takes the bottom of the window, so an open editor closes.
    if (shouldShow && (pianoRoll.isVisible() || stepSequencer.isVisible()))
        closePianoRoll();

    tunerShown = shouldShow;
    tunerListening = shouldShow;
    tunerButton.setToggleState (shouldShow, juce::dontSendNotification);
    resized();
}

void MainComponent::setInterfaceSize (float scale)
{
    scale = juce::jlimit (interfaceSizes[0], interfaceSizes[std::size (interfaceSizes) - 1], scale);
    if (std::abs (scale - juce::Desktop::getInstance().getGlobalScaleFactor()) < 0.001f)
        return;

    juce::Desktop::getInstance().setGlobalScaleFactor (scale);
    if (appSettings != nullptr)
        appSettings->setValue ("interfaceSize", (double) scale);
    if (onInterfaceSizeChanged)
        onInterfaceSizeChanged();

    // Say what happened for a couple of seconds (in the status bar).
    statusLabel.setText ("Interface size " + juce::String (juce::roundToInt (scale * 100.0f)) + "%", juce::dontSendNotification);
    juce::Timer::callAfterDelay (2500, [safeThis = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safeThis != nullptr)
            safeThis->updateStatusText();
    });
}

juce::String MainComponent::getSavedWindowState() const
{
    return appSettings != nullptr ? appSettings->getValue ("windowState") : juce::String();
}

void MainComponent::saveWindowState (const juce::String& state)
{
    if (appSettings != nullptr)
    {
        appSettings->setValue ("windowState", state);
        appSettings->saveIfNeeded();
    }
}

void MainComponent::showShortcuts (bool shouldShow)
{
    shortcutOverlay.setBounds (getLocalBounds());
    shortcutOverlay.setVisible (shouldShow);
    if (shouldShow)
        shortcutOverlay.toFront (false);
}

void MainComponent::showFileMenu()
{
    juce::PopupMenu menu;
    const auto add = [&menu] (const juce::String& text, const juce::String& keys, std::function<void()> action)
    {
        juce::PopupMenu::Item item (text);
        item.shortcutKeyDescription = keys; // shown on the right
        item.action = std::move (action);
        menu.addItem (std::move (item));
    };

    add ("New Song", "Ctrl+N", [this] { newSong(); });
    add ("Open...", "Ctrl+O", [this] { openSong(); });
    menu.addSeparator();
    add ("Save", "Ctrl+S", [this] { saveSong(); });
    add ("Save As...", "Ctrl+Shift+S", [this] { saveSongAs(); });
    menu.addSeparator();
    add ("Check My Mix...", "Ctrl+M", [this] { checkMyMix(); });
    add ("Export Song (MP3 or WAV)...", "Ctrl+E", [this] { exportSong(); });
    add ("Export Song as MIDI...", {}, [this] { exportSongAsMidi(); });
    add ("Import MIDI File...", {}, [this] { chooseMidiFileToImport(); });
    menu.addSeparator();

    // Interface size: a submenu with the sizes, the current one ticked.
    juce::PopupMenu sizes;
    const float current = juce::Desktop::getInstance().getGlobalScaleFactor();
    for (auto size : interfaceSizes)
        sizes.addItem (juce::String (juce::roundToInt (size * 100.0f)) + "%" + (size == 1.0f ? "  (normal)" : ""),
                       true, std::abs (size - current) < 0.01f, [this, size] { setInterfaceSize (size); });
    sizes.addSeparator();
    sizes.addItem ("Bigger:  Ctrl +   Smaller:  Ctrl -   Normal:  Ctrl 0", false, false, nullptr);
    menu.addSubMenu ("Interface Size (" + juce::String (juce::roundToInt (current * 100.0f)) + "%)", sizes);
    add ("Keyboard Shortcuts", "?", [this] { showShortcuts (true); });

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (fileButton).withMinimumWidth (280));
}

void MainComponent::previewNoteOn (MidiTrack* track, int noteNumber, int velocity)
{
    // Play it on the track being edited (whichever track is selected).
    // The MIDI channel tells the audio thread which track that is.
    for (int index = 0; index < instrumentTracks.size(); ++index)
        if (&instrumentTracks[index].midi == track)
        {
            const int channel = index + 1;
            auto message = velocity > 0 ? juce::MidiMessage::noteOn (channel, noteNumber, (juce::uint8) velocity)
                                        : juce::MidiMessage::noteOff (channel, noteNumber);
            message.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001);
            previewCollector.addMessageToQueue (message);
        }
}

void MainComponent::openStepSequencer (MidiTrack& track, int regionId, const juce::String& trackName)
{
    if (tunerShown)
        showTuner (false); // (the editor takes the bottom of the window)
    pianoRoll.close();
    pianoRoll.setVisible (false);
    smartControls.setVisible (false);
    stepSequencer.setVisible (true);
    resized();
    stepSequencer.showRegion (track, regionId, trackName);
}

void MainComponent::openPianoRoll (MidiTrack& track, int regionId, const juce::String& trackName)
{
    if (tunerShown)
        showTuner (false); // (the editor takes the bottom of the window)
    stepSequencer.close();
    stepSequencer.setVisible (false);
    smartControls.setVisible (false);
    pianoRoll.setVisible (true);
    resized();                                 // make room for it (sets its size)...
    pianoRoll.showRegion (track, regionId, trackName); // ...so it can zoom to fit
}

void MainComponent::closePianoRoll()
{
    pianoRoll.close();
    pianoRoll.setVisible (false);
    stepSequencer.close();
    stepSequencer.setVisible (false);
    smartControls.setVisible (true);
    resized();
    grabKeyboardFocus();
}

void MainComponent::resized()
{
    auto area = getLocalBounds().reduced (20);

    // The top bar:
    // [File]      [|<] [>] [o] [cycle]  [ 5.2 | 150 | 4/4 | click ]  [Count-in]      [gear]
    auto topBar = area.removeFromTop (48);
    fileButton.setBounds (topBar.removeFromLeft (92).reduced (0, 5));
    settingsButton.setBounds (topBar.removeFromRight (44).reduced (0, 5));

    constexpr int margin = 8; // at least this much space next to File and the gear
    const auto layout = TopBarLayout::forWidth (topBar.getWidth() - 2 * margin);
    auto group = topBar.withSizeKeepingCentre (layout.total(), topBar.getHeight());
    group.setX (juce::jlimit (topBar.getX() + margin, juce::jmax (topBar.getX() + margin, topBar.getRight() - margin - layout.total()), group.getX()));
    for (auto* b : { (juce::Component*) &toStartButton, (juce::Component*) &playButton,
                     (juce::Component*) &recordButton, (juce::Component*) &cycleButton })
    {
        b->setBounds (group.removeFromLeft (layout.button).reduced (0, 4));
        group.removeFromLeft (layout.gap);
    }
    group.removeFromLeft (layout.beforeDisplay - layout.gap);
    positionDisplay.setBounds (group.removeFromLeft (layout.display));
    group.removeFromLeft (layout.afterDisplay);
    countInToggle.setBounds (group.removeFromLeft (layout.countIn).reduced (0, 8));
    group.removeFromLeft (layout.beforeTuner);
    tunerButton.setVisible (layout.showTuner);
    tunerButton.setBounds (group.removeFromLeft (layout.tuner).reduced (0, 8));

    // Status bar along the bottom: device info on the left, last note on the right.
    auto statusRow = area.removeFromBottom (24);
    deviceStatus.setBounds (statusRow.removeFromLeft (juce::jmin (620, statusRow.getWidth() / 2)));
    statusLabel.setBounds (statusRow);
    area.removeFromBottom (10);
    shortcutOverlay.setBounds (getLocalBounds());

    // Smart Controls along the bottom, above the status bar
    // (or the Piano Roll in their place, taller, while it's open).
    // (Smart Controls can be tucked away with B; an open editor always shows.)
    // (The tuner, while it's showing, takes their place.)
    // (So does the computer keyboard, but an open editor stays, just above it.)
    const bool editorOpen = pianoRoll.isVisible() || stepSequencer.isVisible();
    // (And so do the big beat numbers, which go under an open editor or the keyboard too.)
    const bool tunerVisible = tunerShown && ! beatPanelShown;
    const bool controlsShown = smartControlsShown && ! editorOpen && ! tunerShown && ! keyboardShown && ! beatPanelShown;
    smartControls.setVisible (controlsShown && ! drummerShown);
    drummerPanel.setVisible (controlsShown && drummerShown);
    keyboardPanel.setVisible (keyboardShown);
    if (keyboardShown)
    {
        keyboardPanel.setBounds (area.removeFromBottom (KeyboardPanel::preferredHeight));
        area.removeFromBottom (12);
    }
    beatPanel.setVisible (beatPanelShown);
    if (beatPanelShown)
    {
        const bool inPlaceOfDrummer = drummerShown && smartControlsShown && ! editorOpen && ! keyboardShown; // (then as tall, so the tracks stay put)
        beatPanel.setBounds (area.removeFromBottom (inPlaceOfDrummer ? DrummerPanel::preferredHeight : BeatPanel::preferredHeight));
        area.removeFromBottom (12);
    }
    tunerPanel.setVisible (tunerVisible);
    tunerPanel.setBounds (area.withTop (area.getBottom() - TunerPanel::preferredHeight));
    pianoRoll.setBounds (area.withTop (area.getBottom() - juce::jmin (320, area.getHeight() / 2)));
    stepSequencer.setBounds (pianoRoll.getBounds());
    smartControls.setBounds (area.withTop (area.getBottom() - 130));
    drummerPanel.setBounds (area.withTop (area.getBottom() - DrummerPanel::preferredHeight));
    if (tunerVisible)
        area.removeFromBottom (tunerPanel.getHeight() + 12);
    else if (editorOpen)
        area.removeFromBottom (pianoRoll.getHeight() + 12);
    else if (controlsShown)
        area.removeFromBottom ((drummerShown ? drummerPanel.getHeight() : smartControls.getHeight()) + 12);

    // Timeline: the ruler on top (lined up with the lanes), the scrolling tracks below.
    // Region row: "Take 3:  [Quantize: 1/16 v]  [Strength: 100% v]"
    area.removeFromTop (12);
    auto regionRow = area.removeFromTop (28);

    // The view buttons on the right come first, so they always fit...
    regionRow.removeFromRight (tracksViewport.getScrollBarThickness());
    zoomFitButton.setBounds (regionRow.removeFromRight (110));
    regionRow.removeFromRight (8);
    mixerButton.setBounds (regionRow.removeFromRight (90));
    regionRow.removeFromRight (8);
    smartControlsButton.setBounds (regionRow.removeFromRight (130));
    regionRow.removeFromRight (16);

    // ...and the quantize controls (shown while a region is selected) get what's left.
    const auto spareRow = regionRow; // (free while the mixer is showing)
    const int menusWidth = 190 + 8 + 150;
    regionLabel.setBounds (regionRow.removeFromLeft (juce::jlimit (0, TrackLayout::laneLeft, regionRow.getWidth() - menusWidth)));
    quantizeMenu.setBounds (regionRow.removeFromLeft (190));
    regionRow.removeFromLeft (8);
    strengthMenu.setBounds (regionRow.removeFromLeft (150));
    area.removeFromTop (8);
    if (mixCheckPanel.isVisible()) // Check My Mix: down the right side
    {
        const int panelWidth = juce::jlimit (MixCheckPanel::minimumWidth, MixCheckPanel::preferredWidth, area.getWidth() / 3);
        mixCheckPanel.setBounds (area.removeFromRight (panelWidth));
        area.removeFromRight (12);
    }
    // The mixer takes the whole timeline area when it's showing, with the song strip above
    // it. In a small window the faders need the room, so the strip moves up a row.
    if (area.getHeight() >= 370)
    {
        songStrip.setBounds (area.withHeight (SongStrip::preferredHeight));
        mixer.setBounds (area.withTrimmedTop (SongStrip::preferredHeight + 8));
    }
    else
    {
        songStrip.setBounds (spareRow.withSizeKeepingCentre (spareRow.getWidth(), SongStrip::compactHeight));
        mixer.setBounds (area);
    }
    const int tracksWidth = area.getWidth() - tracksViewport.getScrollBarThickness(); // leave room for the scrollbar
    if (sectionStrip.isVisible())
    {
        sectionStrip.setBounds (area.removeFromTop (SectionStrip::preferredHeight).withWidth (tracksWidth));
        area.removeFromTop (6);
    }
    addSectionsButton.setBounds (area.getX() + TrackLayout::headerWidth - 92, area.getY() + 2, 92, TrackLayout::rulerHeight - 4);
    foldAllButton.setBounds (area.getX() + FoldAllButton::left, area.getY(), FoldAllButton::width, TrackLayout::rulerHeight);
    ruler.setBounds (area.removeFromTop (TrackLayout::rulerHeight)
                         .withTrimmedLeft (TrackLayout::laneLeft)
                         .withWidth (tracksWidth - TrackLayout::laneLeft));
    area.removeFromTop (8);
    timelineScrollBar.setBounds (area.removeFromBottom (14).withTrimmedLeft (TrackLayout::laneLeft)
                                                           .withWidth (ruler.getWidth()));
    area.removeFromBottom (4);
    tracksViewport.setBounds (area);
    // At least as tall as the space for it: a drag from the empty part under the tracks selects too.
    tracksBody.setSize (tracksWidth, juce::jmax (area.getHeight(), tracksBody.getRequiredHeight()));

    updateZoom();
}

juce::String MainComponent::getDefaultPianoInstrument() const
{
    // (Older versions could save a drum kit here: a new song's Piano never starts as drums.)
    const auto choice = appSettings->getValue ("defaultPianoInstrument");
    // (Nor with a sampler: those belong to one song. "Samples/..." = made by an older version.)
    if (InstrumentTrack::isDrumKit (choice) || choice.startsWith (InstrumentTrack::songSamplerPrefix) || choice.startsWith ("Samples/"))
        return {};
    return choice;
}

juce::File MainComponent::getSamplersFolder() const
{
    // A song's samplers live next to its Audio folder; before it's saved, in Recordings.
    return currentSongFile.existsAsFile() ? currentSongFile.getParentDirectory().getChildFile ("Samplers")
                                          : SongFile::getRecordingsFolder().getChildFile ("Samplers");
}


//==============================================================================
// Autosave and crash recovery

juce::File MainComponent::getRecoveryFile() const
{
    return appSettings->getFile().getParentDirectory().getChildFile ("Recovery").getChildFile ("Recovery.bandsketch");
}

void MainComponent::autosaveIfDue()
{
    if (! songChangedSinceAutosave || ! hasUnsavedChanges || transport.isRecording || loadingSong
        || juce::Time::getMillisecondCounter() - lastAutosaveTime < autosaveEvery)
        return;

    lastAutosaveTime = juce::Time::getMillisecondCounter();
    songChangedSinceAutosave = false;

    const auto recovery = getRecoveryFile();
    if (SongFile::saveRecoveryCopy (makeSongState(), recovery).wasOk())
    {
        // Which song it belongs to (empty = a song you haven't saved yet).
        appSettings->setValue ("recoverySongFile", currentSongFile.getFullPathName());
        appSettings->saveIfNeeded();
    }
}

void MainComponent::removeRecoveryCopy (bool toRecycleBin)
{
    const auto folder = getRecoveryFile().getParentDirectory();
    if (folder.isDirectory())
    {
        // It's only ever a spare copy, so normally it's simply removed. (If you
        // chose "Don't recover", it goes to the Recycle Bin instead, just in case.)
        if (toRecycleBin)
            folder.moveToTrash();
        else
            folder.deleteRecursively();
    }
    songChangedSinceAutosave = false;
}

void MainComponent::offerToRecover()
{
    const auto recovery = getRecoveryFile();
    if (! recovery.existsAsFile())
        return;

    const juce::File original (appSettings->getValue ("recoverySongFile"));
    const auto songName = original.existsAsFile() ? "\"" + original.getFileNameWithoutExtension() + "\""
                                                  : juce::String ("your unsaved song");
    const auto when = recovery.getLastModificationTime().toString (false, true, false); // e.g. "9:41pm"

    enum { discardButton = 0, recoverButton = 1 };
    const auto options = juce::MessageBoxOptions()
                             .withIconType (juce::MessageBoxIconType::QuestionIcon)
                             .withTitle ("Recover your work?")
                             .withMessage ("BandSketch didn't close properly last time.\n\n"
                                           "Do you want to bring back " + songName + " as it was at " + when + "?\n"
                                           "(Your recordings are safe either way: they're saved as you record.)")
                             .withButton ("Recover", recoverButton)
                             .withButton ("Don't Recover", discardButton)
                             .withAssociatedComponent (this);

    juce::AlertWindow::showAsync (options, [this, recovery, original] (int result)
    {
        if (result != recoverButton)
        {
            removeRecoveryCopy (true);
            return;
        }

        if (transport.isPlaying)
            togglePlay();

        SongState song;
        juce::StringArray missingFiles;
        if (const auto loaded = SongFile::load (recovery, song, missingFiles); loaded.failed())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't recover the song",
                                                    loaded.getErrorMessage());
            return;
        }

        // It's that song again, with changes you haven't saved yet (save to keep them).
        currentSongFile = original.existsAsFile() ? original : juce::File();
        applySong (song);
        rememberLastSong();
        hasUnsavedChanges = true;
        songChangedSinceAutosave = true;
        updateWindowTitle();

        if (! missingFiles.isEmpty())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Some audio is missing",
                                                    "These files couldn't be found, so their regions were left out:\n\n"
                                                        + missingFiles.joinIntoString ("\n"));
    });
}

//==============================================================================
// Recording timing

juce::String MainComponent::getRecordingDelayKey() const
{
    if (deviceManager.getCurrentAudioDevice() == nullptr)
        return {};
    const auto setup = deviceManager.getAudioDeviceSetup();
    return "recordingDelayFix:" + deviceManager.getCurrentAudioDeviceType() + "|" + setup.inputDeviceName + "|" + setup.outputDeviceName;
}

double MainComponent::getRecordingDelayFixMs() const
{
    const auto key = getRecordingDelayKey();
    if (key.isEmpty() || appSettings == nullptr)
        return 0.0;
    if (appSettings->containsKey (key))
        return appSettings->getDoubleValue (key, 0.0); // measured, or set by hand

    // Not measured: do we know this interface? (KnownInterfaces.h)
    const auto setup = deviceManager.getAudioDeviceSetup();
    double known = 0.0;
    if (KnownInterfaces::findExtraDelay (deviceManager.getCurrentAudioDeviceType(), setup.inputDeviceName, setup.outputDeviceName, known))
        return known;
    return 0.0;
}

void MainComponent::setRecordingDelayFixMs (double ms)
{
    const auto key = getRecordingDelayKey();
    if (key.isEmpty() || appSettings == nullptr)
        return;
    appSettings->setValue (key, ms);
    appSettings->saveIfNeeded();
}

double MainComponent::getReportedDelayMs() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
        return 1000.0 * (device->getInputLatencyInSamples() + device->getOutputLatencyInSamples()) / device->getCurrentSampleRate();
    return 0.0;
}

bool MainComponent::startMeasuringDelay()
{
    auto* device = deviceManager.getCurrentAudioDevice();
    if (device == nullptr)
        return false;

    // Stop the song first: while measuring, only the clicks play.
    if (transport.isPlaying)
        togglePlay();

    latencyMeasurer.start (device->getCurrentSampleRate(), monitoredInputChannel.load()); // the record track's input
    return true;
}

//==============================================================================
// ASIO

juce::String MainComponent::findAsioDriver (juce::AudioDeviceManager& manager, const juce::String& likeDevice)
{
    for (auto* type : manager.getAvailableDeviceTypes())
    {
        if (type->getTypeName() != "ASIO")
            continue;

        type->scanForDevices();
        const auto drivers = type->getDeviceNames();

        // Not the "works with anything" drivers: they don't know the real delay either.
        juce::StringArray real;
        for (const auto& driver : drivers)
            if (! driver.containsIgnoreCase ("ASIO4ALL") && ! driver.containsIgnoreCase ("FlexASIO")
                 && ! driver.containsIgnoreCase ("Generic") && ! driver.containsIgnoreCase ("Realtek"))
                real.add (driver);
        if (real.isEmpty())
            return {};

        // The one that sounds like the device you're using ("Studio 24" -> "PreSonus Studio USB ASIO Driver").
        juce::StringArray words;
        words.addTokens (likeDevice.removeCharacters ("()"), " ", {});
        for (const auto& driver : real)
            for (const auto& word : words)
                if (word.length() >= 4 && ! word.equalsIgnoreCase ("Speakers") && ! word.equalsIgnoreCase ("Line")
                     && ! word.equalsIgnoreCase ("Microphone") && driver.containsIgnoreCase (word))
                    return driver;

        return {}; // none of them is for this device
    }
    return {};
}

void MainComponent::useAsioDriverIfAvailable()
{
    if (auto* type = deviceManager.getCurrentDeviceTypeObject(); type != nullptr && type->getTypeName() == "ASIO")
        return; // already using one

    // Only the driver for the interface you're actually using.
    const auto setup = deviceManager.getAudioDeviceSetup();
    auto driver = findAsioDriver (deviceManager, setup.outputDeviceName);
    if (driver.isEmpty())
        driver = findAsioDriver (deviceManager, setup.inputDeviceName);
    if (driver.isEmpty())
        return;

    // Once per driver: if you switch back to Windows Audio, that's your choice.
    const auto usedKey = "asioUsed:" + driver;
    if (appSettings->getBoolValue (usedKey, false))
        return;
    appSettings->setValue (usedKey, true);
    appSettings->saveIfNeeded();

    if (switchToAsio (driver, true))
        showStatusMessage ("Using your interface's own driver: " + driver + " (ASIO)");
}

bool MainComponent::switchToAsio (const juce::String& driver, bool quietly)
{
    const auto before = deviceManager.createStateXml(); // to go back if it doesn't work

    deviceManager.setCurrentAudioDeviceType ("ASIO", true);
    auto setup = deviceManager.getAudioDeviceSetup();
    setup.outputDeviceName = driver;
    setup.inputDeviceName = driver;
    setup.useDefaultInputChannels = setup.useDefaultOutputChannels = true;
    const auto error = deviceManager.setAudioDeviceSetup (setup, true);

    if (error.isNotEmpty() || deviceManager.getCurrentAudioDevice() == nullptr)
    {
        deviceManager.initialise (2, 2, before.get(), true); // back to what worked
        updateStatusText();
        if (quietly)
            return false;
        juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOk (
            juce::MessageBoxIconType::WarningIcon, "Couldn't use that driver",
            "\"" + driver + "\" didn't start" + (error.isNotEmpty() ? " (" + error + ")" : juce::String()) + ".\n\n"
            "BandSketch is back on the devices you had before. Is the interface plugged in, "
            "and is another music app using it?", "OK", this), nullptr);
        updateStatusText();
        return false;
    }

    saveAudioSettings(); // your new choice
    updateStatusText();
    return true;
}

bool MainComponent::offerToMeasureBeforeRecording()
{
    auto* device = deviceManager.getCurrentAudioDevice();
    if (device == nullptr || device->getTypeName() == "ASIO")
        return false; // ASIO drivers report the delay themselves
    if (TrackLayout::isInstrumentTrack (tracksBody.getRecordTrackIndex()))
        return false; // MIDI recording: no microphone involved

    const auto key = getRecordingDelayKey();
    if (key.isEmpty() || appSettings->containsKey (key) || appSettings->getBoolValue ("asked:" + key, false))
        return false; // measured (or set by hand), or you said "Just Record" before

    const auto devices = deviceManager.getAudioDeviceSetup();
    double known = 0.0;
    if (KnownInterfaces::findExtraDelay (device->getTypeName(), devices.inputDeviceName, devices.outputDeviceName, known))
        return false; // an interface we know: no need to measure
    appSettings->setValue ("asked:" + key, true);
    appSettings->saveIfNeeded();

    const auto setup = deviceManager.getAudioDeviceSetup();
    auto options = juce::MessageBoxOptions()
        .withIconType (juce::MessageBoxIconType::QuestionIcon)
        .withTitle ("First recording with these devices")
        .withMessage (setup.inputDeviceName + " -> " + setup.outputDeviceName + "\n\n"
                      "Some audio devices add more delay than Windows reports, so recordings land a little "
                      "late against the beat. BandSketch can measure it in about 6 seconds (it plays 8 clicks "
                      "and listens for them), and remember it for these devices.")
        .withButton ("Measure First", 1)
        .withButton ("Just Record", 0)
        .withAssociatedComponent (this);

    juce::AlertWindow::showAsync (options, [safeThis = juce::Component::SafePointer<MainComponent> (this)] (int button)
    {
        if (safeThis == nullptr)
            return;
        if (button == 1)
            safeThis->showAudioSettings(); // the Recording timing section is at the bottom
        else
            safeThis->toggleRecord();      // (we won't ask again for these devices)
    });
    return true;
}

//==============================================================================
// Plug and play

void MainComponent::showStatusMessage (const juce::String& message)
{
    statusLabel.setText (message, juce::dontSendNotification);
    juce::Timer::callAfterDelay (5000, [safeThis = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safeThis != nullptr)
            safeThis->updateStatusText();
    });
}

void MainComponent::watchTheSound (juce::int64 now)
{
    // You're picking devices, or measuring the delay? Then leave them alone.
    const bool deviceOpen = deviceManager.getCurrentAudioDevice() != nullptr;
    if (audioSettingsOpen || latencyMeasurer.isActive())
    {
        if (deviceOpen || ! soundWatch.isLost()) // (still lost when you close the settings? Then we go on trying)
            soundWatch.leaveAloneUntil (now);
        return;
    }

    if (soundWatch.isLost() && lostDeviceAnswer != nullptr && *lostDeviceAnswer == DeviceAnswer::free)
        reopenLostDevice();

    switch (soundWatch.update (now, audioBlocks, deviceOpen))
    {
        case SoundWatch::Action::nothing:
            break;

        case SoundWatch::Action::stopped:
        {
            lostSetup = deviceManager.getAudioDeviceSetup();
            const bool wasRecording = transport.isRecording;
            if (transport.isPlaying)
                togglePlay();

            // Close it, so the audio thread is really finished. Then keep what was recorded:
            // normally the audio thread rounds off a take, but it isn't there to do it.
            deviceManager.closeAudioDevice();
            recorder.finishRecording();
            midiRecorder.finishRecording();
            addFinishedTakeToTimeline();
            addFinishedMidiTakeToTimeline();

            updateStatusText();
            askIfLostDeviceIsFree();

            if (wasRecording)
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Recording stopped",
                    "The sound device stopped working, so BandSketch stopped recording. Another program may have taken it over.\n\n"
                    "Anything recorded before that is on your track.");
            break;
        }

        case SoundWatch::Action::tryAgain:
            askIfLostDeviceIsFree();
            break;

        case SoundWatch::Action::back:
            updateStatusText();
            showStatusMessage ("Sound reconnected");
            break;
    }
}

void MainComponent::askIfLostDeviceIsFree()
{
    if (lostDeviceAnswer != nullptr && *lostDeviceAnswer == DeviceAnswer::waiting)
        return;

    lostDeviceAnswer = std::make_shared<std::atomic<DeviceAnswer>> (DeviceAnswer::waiting);
    juce::Thread::launch ([answer = lostDeviceAnswer, input = lostSetup.inputDeviceName, output = lostSetup.outputDeviceName]
    {
        *answer = SpeakerCheck::areFree (input, output) ? DeviceAnswer::free : DeviceAnswer::busy;
    });
}

void MainComponent::reopenLostDevice()
{
    // Exporting? It's using the instruments, and opening a device sets them up again. Next time, then.
    {
        const juce::SpinLock::ScopedTryLockType engine (engineLock);
        if (! engine.isLocked())
            return;
    }

    *lostDeviceAnswer = DeviceAnswer::none; // (used up)
    deviceManager.closeAudioDevice();
    if (deviceManager.setAudioDeviceSetup (lostSetup, true).isEmpty())
        return; // (it's open. SoundWatch checks that it really works.)

    // Unplugged in the meantime? Use the computer's own, like when you unplug it normally.
    if (auto* type = deviceManager.getCurrentDeviceTypeObject())
        if ((lostSetup.outputDeviceName.isNotEmpty() && ! type->getDeviceNames (false).contains (lostSetup.outputDeviceName))
             || (lostSetup.inputDeviceName.isNotEmpty() && ! type->getDeviceNames (true).contains (lostSetup.inputDeviceName)))
            deviceManager.initialise (2, 2, nullptr, true);
}

void MainComponent::restartAudioAfterSleep()
{
    // Stop first (a take in progress is kept, as if you'd pressed Stop).
    if (transport.isPlaying)
        togglePlay();

    // Give Windows a moment to finish reconnecting its devices (a Bluetooth or
    // HDMI speaker can take a few seconds), then close the sound and open it
    // again with the same devices: just like closing and reopening BandSketch.
    juce::Timer::callAfterDelay (3000, [safeThis = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safeThis == nullptr || safeThis->audioSettingsOpen || safeThis->latencyMeasurer.isActive()
             || safeThis->soundWatch.isLost()) // (watchTheSound() is on it)
            return;

        auto& manager = safeThis->deviceManager;
        const auto setup = manager.getAudioDeviceSetup();
        manager.closeAudioDevice();
        manager.setAudioDeviceSetup (setup, true);

        if (manager.getCurrentAudioDevice() == nullptr)
        {
            // Not back yet? Try once more a bit later.
            juce::Timer::callAfterDelay (5000, [safeThis, setup]
            {
                if (safeThis != nullptr && safeThis->deviceManager.getCurrentAudioDevice() == nullptr)
                    safeThis->deviceManager.setAudioDeviceSetup (setup, true);
            });
        }

        // (A moment later: reopening the device refreshes the status bar first.)
        juce::Timer::callAfterDelay (500, [safeThis]
        {
            if (safeThis != nullptr)
                safeThis->showStatusMessage ("Welcome back: sound reconnected after sleep");
        });
    });
}

namespace
{
    juce::AudioIODeviceType* findDeviceType (juce::AudioDeviceManager& manager, const juce::String& name)
    {
        for (auto* type : manager.getAvailableDeviceTypes())
            if (type->getTypeName() == name)
                return type;
        return nullptr;
    }

    // "Speakers (Studio 24)" -> "Studio 24": the device's own name, which its
    // input and output share.
    juce::String deviceNameOf (const juce::String& endpoint)
    {
        const auto inside = endpoint.fromFirstOccurrenceOf ("(", false, false).upToLastOccurrenceOf (")", false, false);
        return inside.isNotEmpty() ? inside : endpoint;
    }
}

void MainComponent::rememberAudioDeviceLists()
{
    if (auto* windowsAudio = findDeviceType (deviceManager, "Windows Audio"))
    {
        windowsAudio->scanForDevices();
        knownAudioInputs = windowsAudio->getDeviceNames (true);
        knownAudioOutputs = windowsAudio->getDeviceNames (false);
    }
}

bool MainComponent::switchToNewlyPluggedInDevice()
{
    auto* windowsAudio = findDeviceType (deviceManager, "Windows Audio");
    if (windowsAudio == nullptr)
        return false;

    // What's new since last time?
    const auto oldInputs = knownAudioInputs, oldOutputs = knownAudioOutputs;
    rememberAudioDeviceLists();

    juce::StringArray newInputs, newOutputs;
    for (const auto& name : knownAudioInputs)
        if (! oldInputs.contains (name)
             && ! name.containsIgnoreCase ("Headset") && ! name.containsIgnoreCase ("Hands-Free")) // (a Bluetooth headset's phone mic: not for music)
            newInputs.add (name);
    for (const auto& name : knownAudioOutputs)
        if (! oldOutputs.contains (name))
            newOutputs.add (name);

    if ((newInputs.isEmpty() && newOutputs.isEmpty()) || transport.isRecording)
        return false;

    // 1. Has it got its own (ASIO) driver? Use that, unless you switched away from it before.
    const auto saved = appSettings->getXmlValue ("audioDeviceState");
    const bool youChoseAsio = saved != nullptr && saved->getStringAttribute ("deviceType") == "ASIO";
    for (const auto& name : juce::StringArray { newOutputs.isEmpty() ? juce::String() : newOutputs[0],
                                                newInputs.isEmpty() ? juce::String() : newInputs[0] })
    {
        if (name.isEmpty())
            continue;
        const auto driver = findAsioDriver (deviceManager, deviceNameOf (name));
        if (driver.isEmpty())
            continue;
        const auto usedKey = "asioUsed:" + driver;
        if (! youChoseAsio && appSettings->getBoolValue (usedKey, false))
            break; // you went back to Windows Audio for it: respect that
        appSettings->setValue (usedKey, true);
        if (switchToAsio (driver, true))
        {
            showStatusMessage ("Plugged in: using " + driver + " (ASIO)");
            return true;
        }
        break;
    }

    // 2. Otherwise the normal Windows driver: the new output and/or input, keeping
    //    the other one if only one side is new (e.g. a USB mic with no headphone jack).
    //    An interface's input and output go together ("Line (Studio 24)" + "Speakers (Studio 24)").
    juce::String output = newOutputs.isEmpty() ? juce::String() : newOutputs[0];
    juce::String input = newInputs.isEmpty() ? juce::String() : newInputs[0];
    for (const auto& out : newOutputs)
        for (const auto& in : newInputs)
            if (deviceNameOf (out) == deviceNameOf (in))
            {
                output = out;
                input = in;
            }

    if (auto* type = deviceManager.getCurrentDeviceTypeObject(); type == nullptr || type->getTypeName() != "Windows Audio")
        deviceManager.setCurrentAudioDeviceType ("Windows Audio", true);

    auto setup = deviceManager.getAudioDeviceSetup();
    if (output.isNotEmpty()) setup.outputDeviceName = output;
    if (input.isNotEmpty())  setup.inputDeviceName = input;
    setup.useDefaultInputChannels = setup.useDefaultOutputChannels = true;
    const auto error = deviceManager.setAudioDeviceSetup (setup, true);
    if (error.isNotEmpty() || deviceManager.getCurrentAudioDevice() == nullptr)
        return false;

    saveAudioSettings(); // you plugged it in: that's your choice now
    showStatusMessage ("Plugged in: now using " + deviceNameOf (output.isNotEmpty() ? output : input));
    return true;
}
