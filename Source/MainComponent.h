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
#include "DrummerPanel.h"
#include "TunerPanel.h"
#include "BeatNumbers.h"
#include "BeatPanel.h"
#include "SoundWatch.h"
#include "KeyboardPanel.h"
#include "LayerRecording.h"
#include "LatencyMeasurer.h"
#include "RecordingDelayPanel.h"
#include "KnownInterfaces.h"
#include "TimelineView.h"
#include "MidiExport.h"
#include "MixerComponent.h"
#include "SongStrip.h"
#include "FoldAllButton.h"
#include "RulerComponent.h"
#include "SectionStrip.h"
#include "TracksComponent.h"
#include "TransportControls.h"
#include "PianoRollComponent.h"
#include "StepSequencerComponent.h"
#include "SongFile.h"
#include "KeyFinder.h"
#include "MixCheck.h"
#include "MixCheckPanel.h"
#include "ClipPreview.h"
#include <map>
#include <optional>
#include <thread>

class MainComponent : public juce::AudioAppComponent,   // a Component that also owns an audio device
                      private juce::MidiInputCallback,  // lets us receive MIDI messages
                      private juce::ChangeListener,     // tells us when audio devices change
                      private juce::Timer,              // calls us ~30 times a second to refresh the UI
                      private juce::ScrollBar::Listener // the timeline's left/right scrollbar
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
    bool keyStateChanged (bool isKeyDown) override; // (for playing notes with the computer keyboard)

    // If the song has unsaved changes, asks "Save changes?" first. Then runs
    // `continueWith`, unless you pressed Cancel. (Used by New, Open and quitting.)
    void askToSaveChanges (std::function<void()> continueWith);

    // Interface size (Ctrl + / Ctrl - / Ctrl 0, or File > Interface Size): makes
    // everything bigger or smaller, like zoom in a web browser. Remembered.
    void setInterfaceSize (float scale);
    std::function<void()> onInterfaceSizeChanged; // (the window fits itself on the screen again)

    // Where the window was (size, position, maximised), remembered between sessions.
    juce::String getSavedWindowState() const;
    void saveWindowState (const juce::String& state);
    static constexpr float interfaceSizes[] = { 0.9f, 1.0f, 1.1f, 1.25f, 1.5f };

private:
    // Called on a background MIDI thread whenever a key/knob/pad sends something.
    void handleIncomingMidiMessage (juce::MidiInput* source, const juce::MidiMessage& message) override;
    void changeListenerCallback (juce::ChangeBroadcaster* source) override;
    void timerCallback() override;

    // Devices
    void enableAllMidiInputs();
    void updateStatusText();
    void showAudioSettings();
    void saveAudioSettings();             // only called for YOUR choices (in the settings dialog)
    void reconnectPreferredAudioDevice(); // switch back to your device when it's plugged in again
    bool audioSettingsOpen = false;       // while the dialog is open, device changes are your choice

    // Recording timing: an extra delay fix for each pair of devices (many USB
    // interfaces add more delay than Windows reports). See RecordingDelayPanel.h.
    juce::String getRecordingDelayKey() const;  // empty if no device is open
    double getRecordingDelayFixMs() const;
    void setRecordingDelayFixMs (double ms);
    double getReportedDelayMs() const;
    bool startMeasuringDelay();

    // ASIO: an interface maker's own driver reports the delay exactly, so recordings
    // line up with no measuring. Used automatically when found (see useAsioDriverIfAvailable).
    static juce::String findAsioDriver (juce::AudioDeviceManager&, const juce::String& likeDevice);
    void useAsioDriverIfAvailable();                      // at startup: quietly, once per driver
    bool switchToAsio (const juce::String& driver, bool quietly);

    // Plug-and-play: when an audio interface or USB mic is plugged in, use it
    // (its ASIO driver if it has one). See switchToNewlyPluggedInDevice.
    juce::StringArray knownAudioInputs, knownAudioOutputs; // the "Windows Audio" devices we've seen
    void rememberAudioDeviceLists();
    bool switchToNewlyPluggedInDevice();                   // true: switched
    void showStatusMessage (const juce::String& message);  // in the status bar for a few seconds
    void restartAudioAfterSleep();  // the computer woke up: reconnect the sound, like reopening the app
    juce::int64 lastTimerTickMs = 0; // (to notice that the computer slept)

    // The device stopped working, though it still looks open? Open it again (see SoundWatch.h).
    void watchTheSound (juce::int64 now);
    void askIfLostDeviceIsFree();  // (on a background thread: Windows can take seconds to answer)
    void reopenLostDevice();
    enum class DeviceAnswer { none, waiting, free, busy };
    std::shared_ptr<std::atomic<DeviceAnswer>> lostDeviceAnswer; // (shared with that thread)
    SoundWatch soundWatch;
    std::atomic<juce::uint32> audioBlocks { 0 };             // counts up while the device is working
    juce::AudioDeviceManager::AudioDeviceSetup lostSetup;    // the devices to go back to

    // The first recording with devices we know nothing about: offer to measure first.
    bool offerToMeasureBeforeRecording(); // true: we asked (don't record yet)
    LatencyMeasurer latencyMeasurer;          // while it's measuring, it plays instead of the song

    // Transport
    void togglePlay();
    void toggleRecord();
    void goToStart();
    void updateTransportButtons();
    void addFinishedTakeToTimeline();
    void addFinishedMidiTakeToTimeline();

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
    void exportSongAsMidi();
    void chooseMidiFileAndWrite (const juce::String& title, const juce::String& suggestedName,
                                 std::vector<MidiExport::Part> parts, double startBeat);
    juce::File getRecordingsFolder() const; // where new takes are written

    // Timeline zoom and scrolling
    void updateZoom();                                 // ~30 times a second, and when resized
    void zoomAround (float x, double factor);          // keeps the beat under x (lane pixels) still
    void scrollTimelineBy (float pixels);
    void zoomToFit();
    void scrollBarMoved (juce::ScrollBar*, double newRangeStart) override;
    bool fitWholeSong = true;     // the automatic "whole song fits" zoom (until you zoom yourself)
    double fitPixelsPerBeat = 20.0;
    double timelineLengthBeats = 32.0; // how far you can scroll

    // Quantize controls (they follow the selected Piano region)
    void updateQuantizeControls();
    void applyQuantizeFromControls();
    void toggleQuantize(); // the Q key
    void toggleCycle();    // the C key and the cycle button (sets up 4 bars if there's no cycle yet)
    void showFileMenu();
    void showSmartControlsPanel (bool shouldShow); // the B key and the Smart Controls button
    bool smartControlsShown = true;
    void showShortcuts (bool shouldShow);          // the ? key
    void updateTopBar();   // ~30 times a second: the transport buttons and the position display

    //==============================================================================
    Transport transport; // play/record/tempo/position, shared with the timeline and the audio thread

    // Only the audio thread touches these.
    double currentSampleRate = 48000.0;
    double songPositionInBeats = 0.0;
    bool wasPlaying = false;

    Metronome metronome;

    // --- Instrument (MIDI) tracks ---
    // The collector is a safe "mailbox" between threads: the MIDI thread drops
    // messages in, and the audio thread picks them up once per block, each one
    // stamped with the exact sample where it should sound.
    juce::MidiMessageCollector midiCollector;
    juce::MidiBuffer liveMidiBlock; // your keyboard, this block (reused: no memory allocation on the audio thread)

    // Notes the Piano Roll plays so you can hear what you're editing. They go
    // straight to the track being edited: the MIDI channel says which one
    // (channel 1 = instrument track 1, ...). Never recorded.
    juce::MidiMessageCollector previewCollector;
    juce::MidiBuffer previewMidiBlock;

    bool dontRememberSongs = false; // (--dont-remember on the command line)
    double loopRecordLength = 0.0; // loop recording: one pass, in beats (set before recording starts)
    juce::MidiBuffer trackMidi;     // one instrument track's notes, this block (reused the same way)
    InstrumentTrackList instrumentTracks;
    MidiRecorder midiRecorder;      // catches your keys while recording on an instrument track
    std::atomic<int> liveInstrumentIndex { 0 }; // the track your keyboard plays (set by the UI)

    // The keys you're holding down on the live track (audio thread only). If you
    // switch tracks while holding a key, the old track gets a "key up" for it.
    int lastLiveInstrument = -1;
    std::array<bool, 128> liveKeysDown {};
    bool livePedalDown = false;

    // --- Effects (the Smart Controls) ---
    juce::AudioBuffer<float> trackBuffer; // scratch space each track is made in (audio thread)
    SmartControlsPanel smartControls;     // the knobs for the selected track
    // The editors: they take Smart Controls' place while one is open.
    PianoRollComponent pianoRoll { transport };
    StepSequencerComponent stepSequencer { transport };
    void openPianoRoll (MidiTrack& track, int regionId, const juce::String& trackName);
    void openStepSequencer (MidiTrack& track, int regionId, const juce::String& trackName);
    void closePianoRoll(); // (closes whichever editor is open)
    void previewNoteOn (MidiTrack* track, int noteNumber, int velocity);
    int shownSmartControlsTrack = -2;     // which track the panel shows (-2 = needs refreshing)
    void updateSmartControls();
    std::vector<SmartControlsPanel::TrackSound> getOtherTrackSounds() const; // for "Copy from another track"

    // Pitch correction: recordings are corrected one at a time on this thread
    // (see updatePitchCorrection), never on the audio thread.
    struct PitchJob
    {
        int trackId = 0;
        float amount = 0.0f;
        int key = -1;
        std::shared_ptr<const AudioClip> clip, result;
        std::atomic<bool> done { false };
    };
    std::unique_ptr<PitchJob> pitchJob;
    std::thread pitchThread;
    void updatePitchCorrection();

    // "Suggest a key from my song": listens to the recordings (and the notes of
    // instrument tracks) on a background thread, then offers what it found.
    struct KeyJob
    {
        struct Piece { std::shared_ptr<const AudioClip> clip; juce::int64 start = 0, length = 0; };
        std::vector<Piece> recordings;
        KeyFinder finder; // (the instrument tracks' notes are added before the thread starts)
        KeyFinder::Guess result;
        std::atomic<bool> done { false };
    };
    std::unique_ptr<KeyJob> keyJob;
    std::thread keyThread;
    void suggestSongKey();
    void addHarmony (const TracksComponent::HarmonyRequest& request); // sings it in the background (see Harmony.h)
    void updateKeySuggestion();
    void offerKey (const KeyFinder::Guess& guess);

    // The Drummer: takes Smart Controls' place when a Drums track is selected
    // (its "Sound" button shows the Smart Controls instead).
    DrummerPanel drummerPanel;
    bool drummerShown = false;     // is the Drummer panel the one at the bottom?
    bool drumsShowSound = false;   // you pressed "Sound" (until you press "Drummer")
    int getSelectedDrumTrack() const; // the selected track, if it's a Drums track (else -1)
    void refreshDrummerPanel();
    juce::String getDefaultPianoInstrument() const; // the instrument a new song's Piano starts with
    juce::File getSamplersFolder() const;           // where this song's samplers live

    // Autosave: every couple of minutes, if the song changed, a RECOVERY copy is
    // written (never your song file itself). It's removed when you save, open
    // another song, or close BandSketch normally, so if it's still there at
    // startup, BandSketch didn't close properly, and offers to bring it back.
    SongState makeSongState() const;      // the whole song as it is right now
    juce::File getRecoveryFile() const;   // %APPDATA%\BandSketch\Recovery\Recovery.bandsketch
    void autosaveIfDue();                 // (called by the timer)
    void removeRecoveryCopy (bool toRecycleBin);
    void offerToRecover();
    bool songChangedSinceAutosave = false;
    juce::uint32 lastAutosaveTime = 0;   // (milliseconds, juce::Time::getMillisecondCounter)
    juce::uint32 autosaveEvery = 2 * 60 * 1000; // two minutes (--autosave-every=<seconds> for testing)
    void closeEditorIfItsRegionIsGone(); // (the Drummer rewrote the region being edited)

    // --- Mixing and export ---
    static constexpr int noTrack = -100;
    void exportSong(); // Ctrl+E
    void importFiles (juce::Array<juce::File> files, int trackIndex, double startBeat);
    // MIDI files (dropped on the tracks, or File > Import MIDI File): each part on an
    // instrument track. instrumentIndex: the track they were dropped on (-1 = new tracks).
    void importMidiFiles (juce::Array<juce::File> files, int instrumentIndex, double startBeat);
    void chooseMidiFileToImport();
    // Export: as MP3 (small, for sharing) or WAV (full quality), and optionally
    // "Make it louder" (up to -14 LUFS, like released songs; see Loudness.h).
    struct ExportOptions { bool mp3 = true; bool louder = true; int silenceBefore = 0; };
    int exportSilenceBefore = 0; // seconds, saved with the song (see LeadIn.h)
    void startExport (const juce::File& file, ExportOptions options);
    struct ExportResult
    {
        bool ok = false; bool cancelled = false; float peak = 0.0f; juce::String error;
        bool madeLouder = false; double lufsBefore = 0.0, lufsAfter = 0.0, gainDb = 0.0;
    };
    ExportResult renderSongToFile (const juce::File& file, ExportOptions options, juce::ThreadWithProgressWindow& job);
    bool renderSong (juce::AudioBuffer<float>& song, ExportResult& result, juce::ThreadWithProgressWindow& job, double progressShare);
    // "Check my mix" (Ctrl+M): renders the song like an export (nothing is saved),
    // looks for clipped recordings, quiet tracks, a missing key and an unbalanced
    // mix (see MixCheck.h), and lists what to fix in a panel beside the tracks. The
    // panel stays open while you work, and ticks things off as you fix them.
    void checkMyMix();
    MixCheck::Song describeSongForMixCheck (std::vector<std::shared_ptr<const AudioClip>>* clips);
    void followMixCheckFinding (const MixCheck::Finding& finding, MixCheckPanel::Action action, int moment);
    void playMixCheckMoment (int track, const MixCheck::Moment& moment);
    void setMixCheckVolume (const MixCheck::Finding& finding, float volume);
    std::optional<int> findTrackById (int id) const; // where that track is now
    void scrollToTrack (int track);
    std::map<int, juce::StringArray> mixCheckOnPurpose; // track ID -> findings you said are fine (-1 = the whole song)
    ClipPreview clipPreview; // "Play it"
    void closeMixCheck();
    MixCheckPanel mixCheckPanel;
    bool changedSinceMixCheck = false; // the song was edited since the last check
    int mixCheckTicks = 0;
    void showMixCheckResults (std::vector<MixCheck::Finding> findings);
    juce::SpinLock engineLock; // Export holds it; the audio thread plays silence meanwhile
    void mixTracks (juce::AudioBuffer<float>& buffer, int startSample, int numSamples,
                    const juce::MidiBuffer& liveMidi, int liveInstrument, bool releaseNotes,
                    double songPosition, double samplesPerBeat,
                    bool playing, int silentFromTrack, double silentFromBeat);
    std::atomic<int> midiRecordLatencySamples { 0 };

    // --- Audio tracks and recording ---
    AudioTrackList audioTracks;
    AudioRecorder recorder;
    std::atomic<int> recordingTrackIndex { 0 }; // which track the current take goes on (see TrackLayout)
    std::atomic<int> recordLatencySamples { 0 };
    std::atomic<int> recordInputChannel { 0 };    // the input the current take comes from (0 = Input 1)
    std::atomic<int> monitoredInputChannel { 0 }; // the input the meter and tuner listen to: the record track's
    std::atomic<float> masterVolume { 1.0f };  // the mixer's Master fader
    std::atomic<float> masterLevel { 0.0f };   // loudest sample of the latest mix (for the Master meter)
    std::atomic<float> micInputLevel { 0.0f };  // loudest sample in the latest block (for the meter)

    // --- The tuner (Tuner button, or T): listens to the mic while it's showing ---
    PitchDetector pitchDetector;
    TunerPanel tunerPanel { pitchDetector };
    juce::TextButton tunerButton { "Tuner" };
    bool tunerShown = false;

    // The big beat numbers, for recording without headphones (see BeatNumbers.h).
    BeatPanel beatPanel { transport };
    BeatNumbers::Mode beatNumbersMode = BeatNumbers::Mode::automatic;
    bool beatPanelShown = false;
    bool noHeadphones = false;              // found out each time recording starts
    std::atomic<bool> quietClick { false }; // no click after the count-in: the mic would hear it
    void updateBeatPanel();
    std::atomic<bool> tunerListening { false }; // (read by the audio thread)
    void showTuner (bool shouldShow);

    // --- Playing with the computer keyboard (K) ---
    KeyboardPanel keyboardPanel;
    bool keyboardShown = false;
    void showKeyboard (bool shouldShow);
    void updateKeyboardPanel(); // follows the track you're playing (called by the timer)

    // --- Building a beat in layers (recording drums or keys with the cycle on) ---
    LayerRecording layers;
    int layersShown = -1;           // how many recorded notes are on the track already (-1 = refresh it)
    void updateLayers();            // puts what you just played on the track, so you hear it next time round
    void finishLayers();            // recording stopped: each layer becomes an undo step
    void undoLayer (bool redo);     // Ctrl+Z / Ctrl+Y while still recording
    double getLayersNow() const { return midiRecorder.getEndBeat() - midiRecorder.getStartBeat(); }
    std::array<float, InstrumentTrackList::maxTracks> shownInstrumentLevels {};
    std::array<float, AudioTrackList::maxTracks> shownTrackLevels {};
    int takeNumber = 0;                          // "Take 1", "Take 2"...

    // --- UI ---
    TimelineView timelineView; // the zoom level, shared by the ruler and the tracks
    RulerComponent ruler { transport, timelineView };
    FoldAllButton foldAllButton; // the "All tracks" triangle, left of the ruler
    TracksComponent tracksBody { transport, timelineView, audioTracks, recorder, instrumentTracks, midiRecorder };
    SectionStrip sectionStrip { transport, timelineView, tracksBody };  // Intro, Verse, Chorus... (once there are any)
    juce::TextButton addSectionsButton { "+ Sections" };                // ...until then: left of the ruler
    void updateSectionStrip(); // shows one or the other
    juce::Viewport tracksViewport; // scrolls tracksBody up and down
    juce::TooltipWindow tooltipWindow { this, 500 }; // shows the tooltips (after half a second's hover)
    juce::ScrollBar timelineScrollBar { false }; // scrolls the timeline left and right (when zoomed in)
    juce::TextButton zoomFitButton { "Zoom to Fit" };

    // The mixer (X): shown in place of the timeline.
    MixerComponent mixer;
    SongStrip songStrip { transport }; // the whole song, to drag through (the mixer covers the ruler)
    int songStripTicks = 0;
    void updateSongStrip();
    void movePlayheadTo (double beat); // ...and scrolls the timeline there
    juce::TextButton mixerButton { "Mixer" };
    bool showingMixer = false;
    float shownMasterLevel = 0.0f;
    void showMixer (bool shouldShow);
    void updateMixerStrips();

    // --- The top bar ---
    // [File]      [|<] [>] [o] [cycle]  [ 5.2 | 150 | 4/4 | click ]  [Count-in]      [gear]
    IconButton fileButton { "File", IconButton::Icon::menu, "File" };
    IconButton toStartButton { "Go to Start", IconButton::Icon::toStart };
    IconButton playButton { "Play", IconButton::Icon::play };
    IconButton recordButton { "Record", IconButton::Icon::record };
    IconButton cycleButton { "Cycle", IconButton::Icon::cycle };
    PositionDisplay positionDisplay { transport };
    juce::TextButton countInToggle { "Count-in" };
    IconButton settingsButton { "Audio Settings", IconButton::Icon::gear };

    juce::Label regionLabel;
    juce::ComboBox quantizeMenu, strengthMenu;
    double lastQuantizeGrid = 0.25; // what Q turns on (1/16 until you pick something else)

    // --- Songs ---
    juce::File currentSongFile;                    // empty until the song is saved or opened
    bool hasUnsavedChanges = false;                // shows the dot in the title bar
    bool loadingSong = false;                      // true while applySong() sets the controls
    std::unique_ptr<juce::FileChooser> fileChooser; // the Open/Save window (kept alive while it's open)
    DeviceStatus deviceStatus;  // the status bar's dots: audio device, MIDI keyboard
    juce::Label statusLabel;    // brief messages ("Saved ...") next to them
    juce::String lastNoteText;  // the last key you played (shown with the keyboard dot)
    juce::TextButton smartControlsButton { "Smart Controls" };
    ShortcutOverlay shortcutOverlay;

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
