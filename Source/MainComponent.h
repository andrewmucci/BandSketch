#pragma once
// MainComponent.h - the contents of the main window.
//
// v0.1: a transport (play/record, tempo, time signature, metronome), a MIDI
// piano track and an audio track that records from your microphone.

#include <juce_audio_utils/juce_audio_utils.h>
#include "Metronome.h"
#include "SimpleKeysSynth.h"
#include "AudioTake.h"

class MainComponent : public juce::AudioAppComponent,   // a Component that also owns an audio device
                      private juce::MidiInputCallback,  // lets us receive MIDI messages
                      private juce::ChangeListener,     // tells us when audio settings change
                      private juce::Timer               // calls us ~30 times a second to refresh the UI
{
public:
    MainComponent();
    ~MainComponent() override;

    // --- Audio (these run on the real-time audio thread) ---
    void prepareToPlay (int samplesPerBlockExpected, double sampleRate) override;
    void getNextAudioBlock (const juce::AudioSourceChannelInfo& bufferToFill) override;
    void releaseResources() override;

    // --- Drawing and layout ---
    void paint (juce::Graphics& g) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress& key) override; // Space = play/stop, R = record

private:
    // Called on a background MIDI thread whenever a key/knob/pad sends something.
    void handleIncomingMidiMessage (juce::MidiInput* source, const juce::MidiMessage& message) override;
    void changeListenerCallback (juce::ChangeBroadcaster* source) override;
    void timerCallback() override;

    void enableAllMidiInputs();
    void updateStatusText();
    void showAudioSettings();
    void saveAudioSettings();                 // only called when YOU close the settings dialog
    void reconnectPreferredAudioDevice();     // switch back to your device when it's plugged in again
    void togglePlay();
    void toggleRecord();
    void stopTransport();
    void updateTransportButtons();
    void saveFinishedTake();
    void drawAudioTrackLane (juce::Graphics& g);
    void drawBeatIndicator (juce::Graphics& g);
    int getCurrentClickIndex() const; // which click we're on: 0, 1, 2... (UI thread)

    // --- Transport (play/stop + tempo) ---
    // The UI thread writes these and the audio thread reads them, so they're atomic.
    std::atomic<bool> isPlaying { false };
    std::atomic<bool> isRecording { false };   // set together with isPlaying when you press Record
    std::atomic<int> recordLatencySamples { 0 };
    std::atomic<double> bpm { 120.0 };
    std::atomic<bool> clickEnabled { true };
    std::atomic<int> timeSigNumerator { 4 };   // the top number: clicks per bar
    std::atomic<int> timeSigDenominator { 4 }; // the bottom number: 4 = quarter notes, 8 = eighth notes

    // Only the audio thread touches these.
    double currentSampleRate = 48000.0;
    double songPositionInBeats = 0.0;      // 0.0 = start of bar 1. Negative during the count-in.
    juce::int64 songPositionInSamples = 0; // samples since bar 1 started (drives audio recording/playback)
    bool wasPlaying = false;

    // Copies of the song position for the UI to read safely.
    std::atomic<double> uiPositionInBeats { 0.0 };
    std::atomic<juce::int64> uiPositionInSamples { 0 };
    int lastShownBeat = -1;

    Metronome metronome;

    // --- Track 1: Piano (MIDI) ---
    // The collector is a safe "mailbox" between threads: the MIDI thread drops
    // messages in, and the audio thread picks them up once per block, each one
    // stamped with the exact sample where it should sound.
    juce::MidiMessageCollector midiCollector;
    juce::MidiBuffer liveMidiBlock; // reused every block (no memory allocation on the audio thread)
    SimpleKeysSynth pianoSynth;

    juce::Slider pianoVolumeSlider;
    juce::Rectangle<int> pianoTrackArea;

    // --- Track 2: Microphone (audio) ---
    AudioTake micTake;
    std::atomic<float> micTrackVolume { 1.0f };
    std::atomic<float> micInputLevel { 0.0f }; // loudest sample in the latest block (for the meter)
    float shownMicLevel = 0.0f;                 // the meter's displayed level (falls smoothly)
    juce::Rectangle<int> micMeterArea;
    juce::Slider micVolumeSlider;
    juce::Rectangle<int> micTrackArea, micLaneArea;
    juce::String lastSavedTakeName;

    juce::TextButton playButton { "Play" };
    juce::TextButton recordButton { "Record" };
    juce::Slider bpmSlider;
    juce::ToggleButton clickToggle { "Click" };
    juce::ComboBox timeSigMenu;
    juce::Rectangle<int> beatIndicatorArea;

    // A small settings file in %APPDATA%\BandSketch that remembers your audio device.
    std::unique_ptr<juce::PropertiesFile> appSettings;

    juce::TextButton settingsButton { "Audio Settings..." };
    juce::Label statusLabel;
    juce::Label midiLabel;

    // Notifies us when a MIDI device is plugged in or unplugged.
    juce::MidiDeviceListConnection midiDeviceListConnection;

    // The MIDI thread writes these and the UI timer reads them. std::atomic
    // makes it safe for two threads to share a simple number.
    std::atomic<int> lastNoteNumber { -1 };
    std::atomic<int> lastVelocity { 0 };
    std::atomic<int> noteOnCount { 0 };
    int lastShownNoteOnCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
