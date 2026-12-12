#pragma once
// MainComponent.h - the contents of the main window.
//
// It owns the audio device, the instruments and tracks, and the transport
// controls. The timeline is drawn by two children:
//   RulerComponent  - the bar ruler (click to move the playhead)
//   TracksComponent - the track rows (headers + lanes), inside a scrolling Viewport

#include <juce_audio_utils/juce_audio_utils.h>
#include "Transport.h"
#include "Metronome.h"
#include "SimpleKeysSynth.h"
#include "AudioTrack.h"
#include "AudioRecorder.h"
#include "MidiTrack.h"
#include "SfzInstrument.h"
#include "TrackEffects.h"
#include "SmartControlsPanel.h"
#include "TimelineView.h"
#include "RulerComponent.h"
#include "TracksComponent.h"
#include "SongFile.h"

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
    void processBlock (const juce::AudioSourceChannelInfo& bufferToFill); // one stretch of audio (see Cycle)
    void releaseResources() override;

    // --- Drawing, layout and keys ---
    void paint (juce::Graphics& g) override;
    void resized() override;
    void parentHierarchyChanged() override;

    // Space = play/stop, R = record, Enter = go to start,
    // Ctrl+T or S = split at playhead, Delete = delete selected region,
    // Ctrl+Z = undo, Ctrl+Y or Ctrl+Shift+Z = redo,
    // Ctrl+N = new, Ctrl+O = open, Ctrl+S = save, Ctrl+Shift+S = save as
    bool keyPressed (const juce::KeyPress& key) override;

    // If the song has unsaved changes, asks "Save changes?" first. Then runs
    // `continueWith`, unless you pressed Cancel. (Used by New, Open and quitting.)
    void askToSaveChanges (std::function<void()> continueWith);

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
    void addFinishedMidiTakeToTimeline();

    // Piano instrument
    void refreshInstrumentMenu();
    void choosePianoInstrument (const juce::File& sfzFile, bool chosenByYou); // empty file = Simple Keys
    void updatePianoHeader();
    juce::Array<juce::File> instrumentFiles;  // the .sfz files listed in the menu
    SfzInstrument::State shownInstrumentState = SfzInstrument::State::none;

    // Songs
    void newSong();
    void openSong();
    // Save: to the current file, or asks for a name the first time. Save As: always asks.
    // `afterSaving` runs only if the save really happened (not if you cancel).
    void saveSong (std::function<void()> afterSaving = {});
    void saveSongAs (std::function<void()> afterSaving = {});
    bool writeSongTo (const juce::File& songFile); // true if it worked
    void loadSongFrom (const juce::File& songFile);
    void applySong (const SongState& song);
    void markSongChanged();
    void rememberLastSong();
    void updateWindowTitle();
    juce::File getRecordingsFolder() const; // where new takes are written

    // Timeline
    void updateZoom();

    // Quantize controls (they follow the selected Piano region)
    void updateQuantizeControls();
    void applyQuantizeFromControls();
    void toggleQuantize(); // the Q key
    void drawBeatIndicator (juce::Graphics& g);

    //==============================================================================
    Transport transport; // play/record/tempo/position, shared with the timeline and the audio thread

    // Only the audio thread touches these.
    double currentSampleRate = 48000.0;
    double songPositionInBeats = 0.0;
    bool wasPlaying = false;
    bool wasUsingSfz = false;

    Metronome metronome;

    // --- The Piano (MIDI) track ---
    // The collector is a safe "mailbox" between threads: the MIDI thread drops
    // messages in, and the audio thread picks them up once per block, each one
    // stamped with the exact sample where it should sound.
    juce::MidiMessageCollector midiCollector;
    juce::MidiBuffer liveMidiBlock; // reused every block (no memory allocation on the audio thread)
    SimpleKeysSynth pianoSynth;
    MidiTrack pianoTrack;       // the Piano track's recorded regions
    MidiRecorder midiRecorder;  // catches your keys while recording on the Piano track
    SfzInstrument sfzPiano;     // a sampled instrument (when one is chosen; otherwise Simple Keys plays)

    // --- Effects (the Smart Controls), one set per track ---
    TrackEffects pianoEffects;
    juce::AudioBuffer<float> trackBuffer; // scratch space each track is made in (audio thread)
    SmartControlsPanel smartControls;     // the knobs for the selected track
    int shownSmartControlsTrack = -2;     // which track the panel shows (-2 = needs refreshing)
    void updateSmartControls();

    // --- Mixing and export ---
    static constexpr int noTrack = -100;
    void exportSong(); // Ctrl+E
    void importFiles (juce::Array<juce::File> files, int trackIndex, double startBeat);
    void startExport (const juce::File& wavFile);
    struct ExportResult { bool ok = false; bool cancelled = false; float peak = 0.0f; juce::String error; };
    ExportResult renderSongToFile (const juce::File& wavFile, juce::ThreadWithProgressWindow& job);
    juce::SpinLock engineLock; // Export holds it; the audio thread plays silence meanwhile
    void mixTracks (juce::AudioBuffer<float>& buffer, int startSample, int numSamples,
                    juce::MidiBuffer& pianoMidi, double songPosition, double samplesPerBeat,
                    bool playing, int silentFromTrack, double silentFromBeat);
    std::atomic<int> midiRecordLatencySamples { 0 };

    // --- Audio tracks and recording ---
    AudioTrackList audioTracks;
    AudioRecorder recorder;
    std::atomic<int> recordingTrackIndex { 0 }; // which track the current take goes on (TrackLayout::pianoTrack = Piano)
    std::atomic<int> recordLatencySamples { 0 };
    std::atomic<float> micInputLevel { 0.0f };  // loudest sample in the latest block (for the meter)
    std::atomic<float> pianoOutputLevel { 0.0f }; // what the Piano track is playing (for its meter)
    float shownPianoLevel = 0.0f;
    std::array<float, AudioTrackList::maxTracks> shownTrackLevels {};
    int takeNumber = 0;                          // "Take 1", "Take 2"...

    // --- UI ---
    TimelineView timelineView; // the zoom level, shared by the ruler and the tracks
    RulerComponent ruler { transport, timelineView };
    TracksComponent tracksBody { transport, timelineView, audioTracks, recorder, pianoTrack, midiRecorder };
    juce::Viewport tracksViewport; // scrolls tracksBody up and down

    juce::TextButton playButton { "Play" };
    juce::TextButton recordButton { "Record" };
    juce::Slider bpmSlider;
    juce::ComboBox timeSigMenu;
    juce::ToggleButton clickToggle { "Click" };

    juce::Label regionLabel;
    juce::ComboBox quantizeMenu, strengthMenu;
    double lastQuantizeGrid = 0.25; // what Q turns on (1/16 until you pick something else)
    juce::Rectangle<int> beatIndicatorArea;
    int lastShownClick = 0;

    juce::TextButton settingsButton { "Audio Settings..." };

    // --- Songs ---
    juce::TextButton newButton { "New" };
    juce::TextButton openButton { "Open..." };
    juce::TextButton saveButton { "Save" };
    juce::TextButton saveAsButton { "Save As..." };
    juce::TextButton exportButton { "Export..." };
    juce::File currentSongFile;                    // empty until the song is saved or opened
    bool hasUnsavedChanges = false;                // shows the dot in the title bar
    bool loadingSong = false;                      // true while applySong() sets the controls
    std::unique_ptr<juce::FileChooser> fileChooser; // the Open/Save window (kept alive while it's open)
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

    // The export or import running in the background (if any). Declared LAST so it's
    // destroyed FIRST, while everything it uses still exists.
    std::unique_ptr<juce::ThreadWithProgressWindow> backgroundJob;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
