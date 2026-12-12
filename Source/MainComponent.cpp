#include "MainComponent.h"

namespace
{
    const juce::Colour backgroundColour { 0xff1e1f22 };
    const juce::Colour panelColour      { 0xff2b2d33 };
    const juce::Colour laneColour       { 0xff17181b };
    const juce::Colour midiTrackColour  { 0xff5c9ded }; // blue = MIDI track
    const juce::Colour audioTrackColour { 0xffe0a030 }; // amber = audio track

    void setUpVolumeSlider (juce::Slider& slider, double defaultValue)
    {
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        slider.setRange (0.0, 1.0);
        slider.setValue (defaultValue, juce::dontSendNotification);
        slider.setDoubleClickReturnValue (true, defaultValue); // double-click resets it
        slider.setWantsKeyboardFocus (false);
    }

    juce::Rectangle<int> getVolumeSliderBounds (juce::Rectangle<int> header)
    {
        return header.reduced (20, 8).removeFromBottom (26).withTrimmedLeft (40);
    }

    // Draws a track header: colour stripe, name, description, "Vol" label.
    void drawTrackHeader (juce::Graphics& g, juce::Rectangle<int> header, juce::Colour stripeColour,
                          const juce::String& name, const juce::String& description)
    {
        g.setColour (panelColour);
        g.fillRoundedRectangle (header.toFloat(), 8.0f);
        g.setColour (stripeColour);
        g.fillRoundedRectangle (header.withWidth (8).toFloat(), 4.0f);

        auto text = header.reduced (20, 8);
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        g.drawText (name, text.removeFromTop (22), juce::Justification::centredLeft);
        g.setColour (juce::Colours::grey);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (description, text.removeFromTop (18), juce::Justification::centredLeft);

        const auto volumeBounds = getVolumeSliderBounds (header);
        g.drawText ("Vol", volumeBounds.withX (volumeBounds.getX() - 40).withWidth (34),
                    juce::Justification::centredRight);
    }
}

MainComponent::MainComponent()
{
    addAndMakeVisible (settingsButton);
    settingsButton.onClick = [this] { showAudioSettings(); };
    settingsButton.setWantsKeyboardFocus (false); // keep the spacebar for play/stop

    // --- Transport controls ---
    addAndMakeVisible (playButton);
    playButton.onClick = [this] { togglePlay(); };
    playButton.setWantsKeyboardFocus (false);

    addAndMakeVisible (recordButton);
    recordButton.onClick = [this] { toggleRecord(); };
    recordButton.setWantsKeyboardFocus (false);
    updateTransportButtons();

    addAndMakeVisible (bpmSlider);
    bpmSlider.setSliderStyle (juce::Slider::IncDecButtons); // a number with - and + buttons
    bpmSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 90, 36);
    bpmSlider.setRange (40.0, 240.0, 1.0);
    bpmSlider.setValue (transport.bpm.load(), juce::dontSendNotification);
    bpmSlider.setTextValueSuffix (" BPM");
    bpmSlider.setIncDecButtonsMode (juce::Slider::incDecButtonsDraggable_Vertical); // drag the buttons up/down too
    bpmSlider.setWantsKeyboardFocus (false);
    bpmSlider.onValueChange = [this] { transport.bpm = bpmSlider.getValue(); };

    // Time signature menu. Each item's ID is the numerator * 100 + denominator,
    // so ID 304 means 3/4 and ID 608 means 6/8 (a simple way to pack two numbers into one).
    addAndMakeVisible (timeSigMenu);
    const std::pair<int, int> timeSignatures[] = { { 2, 4 }, { 3, 4 }, { 4, 4 }, { 5, 4 }, { 6, 8 }, { 7, 8 } };
    for (auto [top, bottom] : timeSignatures)
        timeSigMenu.addItem (juce::String (top) + "/" + juce::String (bottom), top * 100 + bottom);
    timeSigMenu.setSelectedId (404, juce::dontSendNotification);
    timeSigMenu.setWantsKeyboardFocus (false);
    timeSigMenu.onChange = [this]
    {
        const int id = timeSigMenu.getSelectedId();
        transport.timeSigNumerator = id / 100;
        transport.timeSigDenominator = id % 100;
        repaint();
    };

    addAndMakeVisible (clickToggle);
    clickToggle.setToggleState (true, juce::dontSendNotification);
    clickToggle.setWantsKeyboardFocus (false);
    clickToggle.onClick = [this] { transport.clickEnabled = clickToggle.getToggleState(); };

    // --- Tracks ---
    addAndMakeVisible (timeline);

    addAndMakeVisible (pianoVolumeSlider);
    setUpVolumeSlider (pianoVolumeSlider, 0.8);
    pianoVolumeSlider.onValueChange = [this] { pianoSynth.setVolume ((float) pianoVolumeSlider.getValue()); };

    addAndMakeVisible (micVolumeSlider);
    setUpVolumeSlider (micVolumeSlider, 1.0);
    micVolumeSlider.onValueChange = [this] { micTrack.volume = (float) micVolumeSlider.getValue(); };

    // --- Status ---
    statusLabel.setFont (juce::FontOptions (14.0f));
    statusLabel.setJustificationType (juce::Justification::topLeft);
    statusLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    addAndMakeVisible (statusLabel);

    midiLabel.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    midiLabel.setJustificationType (juce::Justification::centred);
    midiLabel.setText ("Play a key on your MIDI keyboard...", juce::dontSendNotification);
    addAndMakeVisible (midiLabel);

    midiCollector.reset (48000.0); // a safe default; updated with the real rate in prepareToPlay()

    setWantsKeyboardFocus (true);
    setSize (1100, 720);

    // Load our settings file (it's created automatically the first time).
    juce::PropertiesFile::Options options;
    options.applicationName = "BandSketch";
    options.folderName = "BandSketch";
    options.filenameSuffix = ".settings";
    appSettings = std::make_unique<juce::PropertiesFile> (options);

    // Open the audio device: 2 input channels (mic), 2 output channels.
    // If you picked a device last time, reuse it. Otherwise use the Windows default.
    const auto savedAudioState = appSettings->getXmlValue ("audioDeviceState");
    setAudioChannels (2, 2, savedAudioState.get());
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
    startTimerHz (30);
}

MainComponent::~MainComponent()
{
    stopTimer();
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
    pianoSynth.setCurrentPlaybackSampleRate (sampleRate);
    liveMidiBlock.ensureSize (2048); // reserve space up front
    juce::ignoreUnused (samplesPerBlockExpected);

    recorder.prepare (sampleRate); // reserves memory for up to 5 minutes of recording
}

void MainComponent::getNextAudioBlock (const juce::AudioSourceChannelInfo& bufferToFill)
{
    auto& buffer = *bufferToFill.buffer;
    const int startSample = bufferToFill.startSample;
    const int numSamples = bufferToFill.numSamples;

    const bool playing = transport.isPlaying;
    const bool recording = transport.isRecording;

    // How many samples make one beat, e.g. 120 BPM at 48000 Hz = 24000 samples per beat.
    const double samplesPerBeat = transport.getSamplesPerBeat (currentSampleRate);
    const double beatsPerSample = 1.0 / samplesPerBeat;

    // --- Start, or jump ---
    if (playing && ! wasPlaying)
    {
        metronome.reset();
        transport.jumpRequest = -1.0;
        songPositionInBeats = transport.startPosition;

        if (recording)
        {
            // Start one bar early, so you get a bar of clicks before recording begins.
            songPositionInBeats -= transport.getQuarterNotesPerBar();
            recorder.startRecording (recordLatencySamples);
        }
    }
    else if (playing)
    {
        // Did you click the ruler while playing?
        const double jump = transport.jumpRequest.exchange (-1.0);
        if (jump >= 0.0 && ! recording)
        {
            songPositionInBeats = jump;
            metronome.reset();
        }
    }
    wasPlaying = playing;

    if (! (playing && recording))
        recorder.finishRecording(); // does nothing unless a recording was in progress

    // --- Mic level for the meter (always, so you can check your mic before recording) ---
    if (buffer.getNumChannels() > 0)
        micInputLevel = buffer.getMagnitude (0, startSample, numSamples);

    // --- 1. RECORD ---
    // Right now the buffer holds the microphone's sound (channel 0), so grab it
    // before we clear the buffer. Skip any part of the block that's still count-in.
    if (playing && recording && buffer.getNumChannels() > 0)
    {
        const double beatsUntilRecordStart = transport.recordStartPosition - songPositionInBeats;
        const int countInSamples = juce::jlimit (0, numSamples, (int) std::ceil (beatsUntilRecordStart * samplesPerBeat - 1.0e-6));

        if (countInSamples < numSamples)
            recorder.recordSamples (buffer.getReadPointer (0, startSample + countInSamples), numSamples - countInSamples);
    }

    // If we left the mic sound in the buffer you'd hear yourself late in the headphones
    // (and maybe feedback). So we start from silence and ADD the sounds we want.
    bufferToFill.clearActiveBufferRegion();

    // --- 2. The piano. It always listens to your keyboard, playing or not. ---
    liveMidiBlock.clear();
    midiCollector.removeNextBlockOfMessages (liveMidiBlock, numSamples);
    pianoSynth.renderNextBlock (buffer, liveMidiBlock, startSample, numSamples);

    if (! playing)
    {
        // Stopped: the playhead waits where you last started (or clicked).
        songPositionInBeats = transport.startPosition;
        transport.currentPosition = songPositionInBeats;
        metronome.reset();
        return;
    }

    // --- 3. The metronome ---
    if (transport.clickEnabled)
        metronome.render (buffer, startSample, numSamples, songPositionInBeats, beatsPerSample,
                          transport.timeSigNumerator.load(), transport.timeSigDenominator.load());

    // --- 4. The microphone track's regions ---
    // While recording, you hear earlier takes up to where the new take starts
    // (handy during the count-in), then they go quiet so you're not recording over a duplicate.
    micTrack.addPlayback (buffer, startSample, numSamples, songPositionInBeats, samplesPerBeat,
                          recording ? transport.recordStartPosition.load() : std::numeric_limits<double>::max());

    // Move the song forward by the length of this block.
    songPositionInBeats += beatsPerSample * numSamples;
    transport.currentPosition = songPositionInBeats;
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
    if (transport.isPlaying)
    {
        transport.isRecording = false;
        transport.isPlaying = false;
    }
    else
    {
        transport.isRecording = false;
        transport.isPlaying = true;
    }

    updateTransportButtons();
}

void MainComponent::toggleRecord()
{
    if (transport.isPlaying)
    {
        togglePlay(); // pressing Record while playing/recording stops everything
        return;
    }

    // Measure how late the recording will be (see AudioRecorder.h), so it lines up with the click.
    if (auto* device = deviceManager.getCurrentAudioDevice())
        recordLatencySamples = device->getInputLatencyInSamples() + device->getOutputLatencyInSamples();

    // The take starts where the playhead is.
    transport.recordStartPosition = transport.startPosition.load();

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

    playButton.setButtonText (playing ? "Stop" : "Play");
    playButton.setColour (juce::TextButton::buttonColourId,
                          playing ? juce::Colour (0xff555a63) : juce::Colour (0xff2e7d32)); // grey / green

    recordButton.setButtonText (recording ? "Recording" : "Record");
    recordButton.setColour (juce::TextButton::buttonColourId,
                            recording ? juce::Colour (0xffe53935) : juce::Colour (0xff7a2a2a)); // bright / dark red
}

void MainComponent::addFinishedTakeToTimeline()
{
    if (! recorder.takeNeedsSaving())
        return;

    const auto clip = recorder.createClip();
    if (clip == nullptr)
        return;

    // Put the new take on the timeline as a region, where the recording started.
    // Older takes underneath it get trimmed or split around it.
    AudioRegion region;
    region.name = "Take " + juce::String (++takeNumber);
    region.clip = clip;
    region.startBeat = transport.recordStartPosition;
    region.length = clip->getLength();
    micTrack.addRegionOnTop (region, transport.bpm);

    // Also save it to a WAV file, so it's never lost.
    const auto folder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                            .getChildFile ("BandSketch")
                            .getChildFile ("Recordings");
    const auto file = clip->saveToWavFile (folder);

    lastSavedTakeName = file.existsAsFile() ? "Saved " + file.getFileName() : "Couldn't save the WAV file";
    repaint (micHeaderArea);
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey)          { togglePlay();   return true; } // true = "we handled this key"
    if (key == juce::KeyPress ('r'))              { toggleRecord(); return true; }
    if (key == juce::KeyPress::returnKey
         || key == juce::KeyPress::homeKey)       { goToStart();    return true; }

    // Editing the timeline.
    if (key == juce::KeyPress ('t', juce::ModifierKeys::ctrlModifier, 0)
         || key == juce::KeyPress ('s'))          { timeline.splitAtPlayhead();      return true; }
    if (key == juce::KeyPress::deleteKey
         || key == juce::KeyPress::backspaceKey)  { timeline.deleteSelectedRegion(); return true; }

    return false;
}

//==============================================================================
// Timer: refresh the screen ~30 times a second

void MainComponent::timerCallback()
{
    // The audio thread finished a take? Put it on the timeline and save it.
    addFinishedTakeToTimeline();

    // Redraw the timeline (playhead, live waveform).
    timeline.repaint();

    // Redraw the beat lights only when the click actually changes.
    const int currentClick = (int) std::floor (transport.currentPosition.load() / transport.getQuarterNotesPerClick());
    if (currentClick != lastShownClick)
    {
        lastShownClick = currentClick;
        repaint (beatIndicatorArea);
    }

    // Mic meter: jump up instantly, fall back down smoothly (like a real meter).
    shownMicLevel = juce::jmax (micInputLevel.load(), shownMicLevel * 0.85f);
    repaint (micMeterArea);

    // Last note played.
    const auto count = noteOnCount.load();
    if (count != lastShownNoteOnCount)
    {
        lastShownNoteOnCount = count;

        // Octave 3 for middle C, the same numbering GarageBand uses.
        const auto noteName = juce::MidiMessage::getMidiNoteName (lastNoteNumber.load(), true, true, 3);
        midiLabel.setText ("Note: " + noteName + "     velocity " + juce::String (lastVelocity.load()),
                           juce::dontSendNotification);
    }
}

//==============================================================================
// Devices

void MainComponent::changeListenerCallback (juce::ChangeBroadcaster*)
{
    // Something changed: a device was plugged in or unplugged, or settings were changed.
    // NOTE: we deliberately do NOT save here. If your USB mic is unplugged, Windows falls
    // back to the laptop's speakers and mic, and saving that would forget your choice.
    reconnectPreferredAudioDevice();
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
    if (type == nullptr || type->getTypeName() != wantedType)
        return;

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
    juce::String text;

    if (auto* device = deviceManager.getCurrentAudioDevice())
    {
        const auto setup = deviceManager.getAudioDeviceSetup();
        const auto sampleRate = device->getCurrentSampleRate();
        const auto bufferSize = device->getCurrentBufferSizeSamples();

        text << "AUDIO  (" << device->getTypeName() << ")\n"
             << "    Output:  " << setup.outputDeviceName << "\n"
             << "    Input:     " << setup.inputDeviceName << "\n"
             << "    " << juce::String (juce::roundToInt (sampleRate)) << " Hz,  buffer "
             << bufferSize << " samples  (" << juce::String (1000.0 * bufferSize / sampleRate, 1) << " ms)\n";
    }
    else
    {
        text << "AUDIO:  no device open! Click Audio Settings.\n";
    }

    text << "\nMIDI INPUTS\n";
    const auto midiDevices = juce::MidiInput::getAvailableDevices();

    if (midiDevices.isEmpty())
        text << "    (none found - plug in a keyboard)\n";

    for (const auto& device : midiDevices)
        text << "    " << device.name
             << (deviceManager.isMidiInputDeviceEnabled (device.identifier) ? "    [listening]" : "    [off]")
             << "\n";

    statusLabel.setText (text, juce::dontSendNotification);
}

void MainComponent::showAudioSettings()
{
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

    // SafePointer becomes null if MainComponent is gone (e.g. the app is quitting).
    selector->onClose = [safeThis = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safeThis != nullptr)
            safeThis->saveAudioSettings();
    };

    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned (selector);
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
    g.fillAll (backgroundColour);

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    g.drawText ("BandSketch", getLocalBounds().reduced (20).removeFromTop (40),
                juce::Justification::centredLeft);

    drawBeatIndicator (g);

    drawTrackHeader (g, pianoHeaderArea, midiTrackColour, "Piano", "Simple Keys  -  MIDI track");
    drawTrackHeader (g, micHeaderArea, audioTrackColour, "Microphone",
                     lastSavedTakeName.isNotEmpty() ? lastSavedTakeName : "Audio track  -  press R to record");
    drawMicMeter (g);
}

void MainComponent::drawBeatIndicator (juce::Graphics& g)
{
    // One light per click in the bar. The first one glows orange, the others green.
    const bool playing = transport.isPlaying;
    const double position = transport.currentPosition.load();
    const int clicksPerBar = transport.timeSigNumerator;

    const int click = (int) std::floor (position / transport.getQuarterNotesPerClick());
    const int clickInBar = ((click % clicksPerBar) + clicksPerBar) % clicksPerBar; // works for negatives too
    const bool countingIn = playing && transport.isRecording && position < transport.recordStartPosition;
    const int barNumber = (int) std::floor (position / transport.getQuarterNotesPerBar()) + 1;

    auto area = beatIndicatorArea;

    for (int i = 0; i < clicksPerBar; ++i)
    {
        auto light = area.removeFromLeft (36).withSizeKeepingCentre (22, 22).toFloat();
        const bool lit = playing && i == clickInBar;

        g.setColour (lit ? (i == 0 ? juce::Colours::orange : juce::Colours::limegreen)
                         : juce::Colour (0xff3a3c42));
        g.fillEllipse (light);
    }

    area.removeFromLeft (12);
    g.setColour (countingIn ? juce::Colours::orange : juce::Colours::white);
    g.setFont (juce::FontOptions (20.0f));
    g.drawText (countingIn ? juce::String ("Count-in") : "Bar " + juce::String (juce::jmax (1, barNumber)),
                area, juce::Justification::centredLeft);
}

void MainComponent::drawMicMeter (juce::Graphics& g)
{
    // A vertical bar. Green normally, red when it's close to clipping.
    g.setColour (laneColour);
    g.fillRoundedRectangle (micMeterArea.toFloat(), 3.0f);

    const float level = juce::jlimit (0.0f, 1.0f, shownMicLevel);
    if (level > 0.001f)
    {
        // Show it in decibels (-60 dB to 0 dB), which matches how loud things feel.
        const float proportion = juce::jlimit (0.0f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (level) / 60.0f);
        g.setColour (level > 0.9f ? juce::Colours::red : juce::Colours::limegreen);
        g.fillRoundedRectangle (micMeterArea.toFloat().withTrimmedTop (micMeterArea.getHeight() * (1.0f - proportion)), 3.0f);
    }
}

void MainComponent::resized()
{
    auto area = getLocalBounds().reduced (20);

    auto topRow = area.removeFromTop (40);
    settingsButton.setBounds (topRow.removeFromRight (160));

    // Transport row: [Play] [Record] [120 BPM -+] [4/4 v] [x Click]  o o o o  Bar 1
    area.removeFromTop (16);
    auto transportRow = area.removeFromTop (44);
    playButton.setBounds (transportRow.removeFromLeft (100));
    transportRow.removeFromLeft (8);
    recordButton.setBounds (transportRow.removeFromLeft (100));
    transportRow.removeFromLeft (16);
    bpmSlider.setBounds (transportRow.removeFromLeft (190));
    transportRow.removeFromLeft (16);
    timeSigMenu.setBounds (transportRow.removeFromLeft (80).reduced (0, 4));
    transportRow.removeFromLeft (16);
    clickToggle.setBounds (transportRow.removeFromLeft (90));
    transportRow.removeFromLeft (16);
    beatIndicatorArea = transportRow.removeFromLeft (360); // room for up to 7 lights + "Bar N"

    // Tracks: headers on the left, the timeline (ruler + lanes) on the right.
    area.removeFromTop (20);
    auto tracksArea = area.removeFromTop (TrackLayout::totalHeight);
    timeline.setBounds (tracksArea.withTrimmedLeft (TrackLayout::headerWidth + 8));

    const auto headerFor = [&] (int trackIndex)
    {
        return juce::Rectangle<int> (tracksArea.getX(), tracksArea.getY() + TrackLayout::getTrackTop (trackIndex),
                                     TrackLayout::headerWidth, TrackLayout::trackHeight);
    };
    pianoHeaderArea = headerFor (0);
    micHeaderArea = headerFor (1);
    pianoVolumeSlider.setBounds (getVolumeSliderBounds (pianoHeaderArea));
    micVolumeSlider.setBounds (getVolumeSliderBounds (micHeaderArea));
    micMeterArea = micHeaderArea.withX (micHeaderArea.getX() + 284).withWidth (8).reduced (0, 10);

    area.removeFromTop (20);
    statusLabel.setBounds (area.removeFromTop (130));
    midiLabel.setBounds (area);
}
