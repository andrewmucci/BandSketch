#pragma once
// MainComponent.h - the contents of the main window.
//
// It owns the audio device, the instruments and tracks, the transport controls
// and the track headers. The timeline (ruler, lanes, regions, playhead) is
// drawn by its child, TimelineComponent.

#include <juce_audio_utils/juce_audio_utils.h>
#include "Transport.h"
#include "Metronome.h"
#include "SimpleKeysSynth.h"
#include "AudioTrack.h"
#include "AudioRecorder.h"
#include "TimelineComponent.h"

class MainComponent : public juce::AudioAppComponent,   // a Component that also owns an audio device
                      private juce::MidiInputCallback,  // lets us receive MIDI messages
                      private juce::ChangeListener,     // tells us when audio devices change
                      private juce::Timer               // calls us ~30 times a second to refresh the UI
{
public:
    MainComponent();
    ~MainComponent() override;

    // --- Audio (these run on the real-time audio thread) ---
    void prepareToPlay (int samplesPerBlockExpected, double sampleRate) override;
    void getNextAudioBlock (const juce::AudioSourceChannelInfo& bufferToFill) override;
    void releaseResources() override;

    // --- Drawing, layout and keys ---
    void paint (juce::Graphics& g) override;
    void resized() override;
    // Space = play/stop, R = record, Enter = go to start,
    // Ctrl+T or S = split at playhead, Delete = delete selected region
    bool keyPressed (const juce::KeyPress& key) override;

private:
    // Called on a background MIDI thread whenever a key/knob/pad sends something.
    void handleIncomingMidiMessage (juce::MidiInput* source, const juce::MidiMessage& message) override;
    void changeListenerCallback (juce::ChangeBroadcaster* source) override;
    void timerCallback() override;

    // Devices
    void enableAllMidiInputs();
    void updateStatusText();
    void showAudioSettings();
    void saveAudioSettings();             // only called when YOU close the settings dialog
    void reconnectPreferredAudioDevice(); // switch back to your device when it's plugged in again

    // Transport
    void togglePlay();
    void toggleRecord();
    void goToStart();
    void updateTransportButtons();
    void addFinishedTakeToTimeline();

    // Drawing
    void drawBeatIndicator (juce::Graphics& g);
    void drawMicMeter (juce::Graphics& g);

    //==============================================================================
    Transport transport; // play/record/tempo/position, shared with the timeline and the audio thread

    // Only the audio thread touches these.
    double currentSampleRate = 48000.0;
    double songPositionInBeats = 0.0;
    bool wasPlaying = false;

    Metronome metronome;

    // --- Track 1: Piano (MIDI) ---
    // The collector is a safe "mailbox" between threads: the MIDI thread drops
    // messages in, and the audio thread picks them up once per block, each one
    // stamped with the exact sample where it should sound.
    juce::MidiMessageCollector midiCollector;
    juce::MidiBuffer liveMidiBlock; // reused every block (no memory allocation on the audio thread)
    SimpleKeysSynth pianoSynth;

    // --- Track 2: Microphone (audio) ---
    AudioRecorder recorder;
    AudioTrack micTrack;
    std::atomic<int> recordLatencySamples { 0 };
    std::atomic<float> micInputLevel { 0.0f }; // loudest sample in the latest block (for the meter)
    float shownMicLevel = 0.0f;                 // the meter's displayed level (falls smoothly)
    juce::String lastSavedTakeName;
    int takeNumber = 0; // counts takes this session: "Take 1", "Take 2"...

    // --- UI ---
    TimelineComponent timeline { transport, micTrack, recorder };

    juce::TextButton playButton { "Play" };
    juce::TextButton recordButton { "Record" };
    juce::Slider bpmSlider;
    juce::ComboBox timeSigMenu;
    juce::ToggleButton clickToggle { "Click" };
    juce::Rectangle<int> beatIndicatorArea;
    int lastShownClick = 0;

    juce::Slider pianoVolumeSlider, micVolumeSlider;
    juce::Rectangle<int> pianoHeaderArea, micHeaderArea, micMeterArea;

    juce::TextButton settingsButton { "Audio Settings..." };
    juce::Label statusLabel;
    juce::Label midiLabel;

    // A small settings file in %APPDATA%\BandSketch that remembers your audio device.
    std::unique_ptr<juce::PropertiesFile> appSettings;

    // Notifies us when a MIDI device is plugged in or unplugged.
    juce::MidiDeviceListConnection midiDeviceListConnection;

    // The MIDI thread writes these and the UI timer reads them.
    std::atomic<int> lastNoteNumber { -1 };
    std::atomic<int> lastVelocity { 0 };
    std::atomic<int> noteOnCount { 0 };
    int lastShownNoteOnCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
