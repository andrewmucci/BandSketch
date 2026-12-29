#pragma once
// TracksComponent.h - all the track rows: a header on the left of each row and
// a lane with regions on the right, plus the "+ Audio Track" button.
// It sits inside a Viewport (in MainComponent), so it scrolls up and down when
// there are more tracks than fit in the window.
//
// The instrument (MIDI) tracks come first, then the audio tracks.
// (See TrackLayout in TimelineView.h for how tracks are numbered.)

#include "NewTrackChooser.h"
#include <optional>
#include <juce_gui_basics/juce_gui_basics.h>
#include "Transport.h"
#include "TimelineView.h"
#include "AudioTrack.h"
#include "AudioRecorder.h"
#include "MidiTrack.h"
#include "TrackHeaderComponent.h"
#include "SongFile.h"
#include "AudioImport.h"
#include "MidiImport.h"
#include "InstrumentTrack.h"
#include "RegionGroup.h"
#include "SongSections.h"
#include "Harmony.h"

class TracksComponent : public juce::Component,
                        public juce::FileDragAndDropTarget // audio files can be dropped onto the tracks
{
public:
    TracksComponent (Transport& transportToUse, const TimelineView& viewToUse,
                     AudioTrackList& audioTracksToUse, AudioRecorder& recorderToUse,
                     InstrumentTrackList& instrumentTracksToUse, MidiRecorder& midiRecorderToUse);

    void paint (juce::Graphics& g) override;
    void paintOverChildren (juce::Graphics& g) override; // the line showing where a moved track will go
    void resized() override;
    void mouseDown (const juce::MouseEvent& event) override;
    void mouseDrag (const juce::MouseEvent& event) override;
    void mouseUp (const juce::MouseEvent& event) override;
    void mouseMove (const juce::MouseEvent& event) override;
    void mouseExit (const juce::MouseEvent& event) override;

    // Volume automation (the A button on each header). Track numbers as in TrackLayout.
    void toggleAutomation (int track);
    void mouseDoubleClick (const juce::MouseEvent& event) override;

    // Dropping audio files (and MIDI files) from File Explorer.
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray& files, int x, int y) override { fileDragMove (files, x, y); }
    void fileDragMove (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    // Called with the dropped files, the track they go on (== number of tracks
    // means "a new track") and the beat they start at.
    std::function<void (juce::Array<juce::File> files, int trackIndex, double startBeat)> onFilesDropped;

    // Called with dropped MIDI files: the instrument track they go on (-1 = new
    // tracks) and the beat they start at.
    std::function<void (juce::Array<juce::File> files, int instrumentIndex, double startBeat)> onMidiFilesDropped;

    // Puts imported clips on the timeline as ONE undo step: the first on
    // `trackIndex`, the next on the track below, and so on (new tracks are added as needed).
    void addImportedClips (const std::vector<std::pair<juce::String, std::shared_ptr<const AudioClip>>>& clips,
                           int trackIndex, double startBeat);

    // Puts the parts of imported MIDI files on the timeline as ONE undo step. The
    // first part of the same kind (drums or keyboard) goes on `instrumentIndex`
    // (-1 = none), every other part on a new track: drums on a drum kit, the rest on
    // your usual keyboard instrument. Returns how many parts didn't fit (8 tracks at most).
    int addImportedMidiParts (const std::vector<MidiImport::Part>& parts, int instrumentIndex, double startBeat);
    bool hasAnyRegions() const; // false = an empty song
    juce::Rectangle<int> getTrackRowBounds (int track) const; // where a track's row is (to scroll it into view)

    // Tracks
    void addAudioTrack();
    void deleteAudioTrack (int trackIndex); // undoable (right-click a track header)
    void addInstrumentTrack();
    void deleteInstrumentTrack (int index); // undoable (right-click a track header)
    int getLiveInstrumentIndex() const { return liveInstrumentIndex; } // the track your keyboard plays
    int getRecordTrackIndex() const { return recordTrackIndex; }
    void setRecordTrack (int trackIndex); // an audio track, or TrackLayout::pianoTrack
    int getRequiredHeight() const;
    TrackHeaderComponent& getInstrumentHeader (int index)  { return instrumentHeaders[(size_t) index]; }
    TrackHeaderComponent& getAudioHeader (int trackIndex)  { return audioHeaders[(size_t) trackIndex]; }

    // Editing (called by MainComponent's keyboard shortcuts)
    void splitAtPlayhead();      // Ctrl+T / S
    void deleteSelectedRegion(); // Delete / Backspace (all of them, if several are selected)
    void selectAllRegions();     // Ctrl+A
    void clearGroup();           // Esc: when several regions are selected, select none
    bool hasGroup() const { return ! selectedGroup.empty(); }

    // The "All tracks" triangle: is every track compact, and make them all compact (or open).
    bool areAllTracksFolded() const;
    void setAllTracksFolded (bool shouldBeFolded);
    void copySelectedRegion();      // Ctrl+C
    void pasteAtPlayhead();         // Ctrl+V: onto the selected track (Piano regions: onto the Piano)
    void duplicateSelectedRegion(); // Ctrl+D: a copy straight after the original

    // Add Harmony (right-click a recording; see Harmony.h). MainComponent does the singing in
    // the background, then hands the recordings back, and they go on tracks under the voice's.
    struct HarmonyRequest
    {
        int trackId = 0;                                   // the voice's track
        double from = 0.0, to = std::numeric_limits<double>::max(); // which part of the song (beats)
        std::vector<Harmony::Voice> voices;
    };
    std::function<void (const HarmonyRequest& request)> onAddHarmony;
    struct HarmonyPart { Harmony::Voice voice; std::vector<AudioRegion> regions; };
    bool hasRoomForHarmony (const HarmonyRequest& request) const; // (the song can only have so many tracks)
    void addHarmonyParts (int trackId, const std::vector<HarmonyPart>& parts); // one undo step
    // "Lead Vocal Harmony High": whose harmony it is comes first, so several singers don't get mixed up.
    static juce::String getHarmonyName (const juce::String& voiceName, Harmony::Voice voice)
    {
        return (voiceName.trim() + (voice == Harmony::Voice::high ? " Harmony High" : " Harmony Low")).trim();
    }

    // Song sections (Intro, Verse 1, Chorus...; see SongSections.h). Each edit is one undo step.
    const SongSections::List& getSections() const { return sections; }
    void addSection (const juce::String& name, double start, double length);
    void renameSection (int id, const juce::String& name);
    void removeSectionLabel (int id);       // (the music stays)
    void deleteSection (int id);            // ...and its music, on every track; what comes after moves up
    void moveSection (int id, double target); // see SongSections::getDropTarget
    void copySection (int id, bool toEndOfSong); // or right after itself
    void setSections (SongSections::List newSections, bool saveUndo); // while dragging an edge
    void selectSection (int id);            // lights up the whole part, on every track (0 = none)
    int getSelectedSection() const { return selectedSectionId; }
    double getMusicEnd() const { return getSongEndBeat (-1); } // where the last region ends
    void setSectionDrag (bool isDraggingNow, std::optional<double> dropTarget = {}); // (shows where it would go)

    bool isDragging() const { return isDraggingRegion || isDraggingSection; } // the zoom holds still while you drag

    // Quantize (for the selected Piano region, if there is one)
    std::optional<MidiRegion> getSelectedMidiRegion() const;
    void setSelectedRegionQuantize (double grid, float strength); // undoable

    // Songs: read out every track, or replace them all (after New or Open).
    // (Also the Piano's regions, mute and solo.)
    std::vector<SongState::Track> getSongTracks() const;
    std::vector<SongState::InstrumentTrack> getSongInstrumentTracks() const;
    std::vector<int> getTrackOrder() const; // top to bottom (audio track i = i, instrument track k = -(k + 1))
    void setSongTracks (const SongState& song);

    // Instruments: each instrument track's header has a menu of the instruments that
    // suit it. Drums tracks: the drum kits (built in, and Documents\BandSketch\Drum Kits).
    // Other tracks: Simple Keys, 808 Bass, Documents\BandSketch\Instruments, and this song's samplers.
    void refreshInstrumentMenus();
    void reloadSongSamplers(); // after a save moved the song: load its samplers from their new place
    std::function<juce::File()> getSongSamplersFolder; // where this song's samplers live
    void chooseInstrument (int index, const juce::String& choice, bool chosenByYou); // see InstrumentTrack::instrumentChoice
    void updateInstrumentHeaders(); // shows "(loading...)" while samples load: call it regularly
    void updateHeaderStates();      // arm pulse, dimming, hints: call it regularly too
    std::function<void (const juce::String& choice)> onInstrumentChosen; // you picked one from a menu
    std::function<juce::String()> getDefaultKeyboardInstrument;           // for new Keyboard tracks
    std::function<void()> onDrumsTrackAdded;                              // (opens the Drummer)

    // Called whenever the song changes (an edit, a recording, undo, a volume...),
    // so MainComponent can show the "unsaved changes" dot.
    std::function<void()> onSongChanged;

    // Called when tracks are added, deleted or moved (so the Smart Controls can follow).
    std::function<void()> onTracksRearranged;

    // How many inputs the audio device has right now (set by the owner), for the
    // In 1 / In 2 menu on audio tracks.
    std::function<int()> getNumInputChannels;
    // Shows the In 1 / In 2 button only when there's a choice: your device has 2+ inputs
    // (or a track is set to an input your device doesn't have, so you can fix it).
    void updateInputButtons();
    void showInputMenu (int track);

    // Right-click an instrument region > Export Region as MIDI (MainComponent asks where to save it).
    std::function<void (int instrumentIndex, const MidiRegion& region)> onExportMidiRegion;

    // For exporting the whole song as MIDI: each instrument track's name, parts and whether it's the drum machine.
    struct MidiPart { juce::String name; std::vector<MidiRegion> regions; bool isDrums; };
    std::vector<MidiPart> getMidiParts() const;
    juce::String getInstrumentTrackName (int index) const { return instrumentTracks[index].name; }
    bool isDrumTrack (int index) const;

    // The mixer changed a volume or mute/solo: show it on the track headers too.
    void refreshHeaderControls();
    int getNumInstrumentTracks() const { return instrumentTracks.size(); }

    // The Drummer (see DrumGroove.h). It only ever rewrites the regions it made
    // itself (MidiRegion::byDrummer), never ones you recorded or edited.
    DrumGrooveSettings getDrummerSettings (int index) const { return instrumentTracks[index].drummer; }
    bool hasDrummerPart (int index) const;
    void setDrummerSettings (int index, DrumGrooveSettings settings); // rewrites its part (undoable)
    void fillWithDrummer (int index); // the loop (if it's on), else the whole song (undoable)
    void addDrummerBars (int index, int bars); // a 4- or 8-bar block at the playhead (undoable)
    bool willFillLoop() const;        // (what "Fill" will do, for the button's text)

    // Zooming and scrolling (MainComponent does the work). x is in lane pixels (0 = the lanes' left edge).
    std::function<void (float x, float wheelAmount)> onZoom;
    std::function<void (float x, float scaleFactor)> onZoomBy;
    std::function<void (float wheelAmount)> onScroll;
    void mouseWheelMove (const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;
    void mouseMagnify (const juce::MouseEvent& event, float scaleFactor) override;

    // You double-clicked a MIDI region (to open it in the Piano Roll).
    std::function<void (MidiTrack& track, int regionId, const juce::String& trackName)> onMidiRegionDoubleClicked;

    // You made a new (empty) step pattern: open it in the Step Sequencer.
    std::function<void (MidiTrack& track, int regionId, const juce::String& trackName)> onStepPatternCreated;

    // Undo / redo
    void saveUndoState(); // call this just BEFORE making a change
    void undo();          // Ctrl+Z
    void redo();          // Ctrl+Y

    // The tracks from top to bottom, as they are on the screen.
    int getNumRows() const { return instrumentTracks.size() + audioTracks.size(); }
    int getTrackOnRow (int row) const;

private:
    // A snapshot of every track: everything undo needs to put things back.
    // It's cheap: regions only point at clips (shared_ptr), so no audio is copied.
    struct TrackState
    {
        int id = 0;
        juce::String name;
        float volume = 1.0f;
        bool muted = false, soloed = false;
        TrackEffects::KnobValues knobs = TrackEffects::getDefaults();
        std::vector<AudioRegion> regions;
        juce::Colour colour { 0xffe0a030 };
        float pan = 0.0f;
        AutomationPoints volumeAutomation;
        bool showAutomation = false;
        int inputChannel = 0; // 0 = Input 1, 1 = Input 2
        bool folded = false;
        float pitchCorrection = 0.0f; // the Pitch Correction knob (0 = off)
        bool pitchLimitToKey = true;  // ...and its "Limit to key" switch
    };

    struct InstrumentState
    {
        int id = 0;
        juce::String name;
        float volume = 0.8f;
        bool muted = false, soloed = false;
        TrackEffects::KnobValues knobs = TrackEffects::getDefaults();
        juce::String instrument; // see InstrumentTrack::instrumentChoice
        std::vector<MidiRegion> regions;
        juce::Colour colour { 0xff5c9ded };
        float pan = 0.0f;
        AutomationPoints volumeAutomation;
        bool showAutomation = false;
        DrumGrooveSettings drummer;
        bool folded = false;
    };

    struct Snapshot
    {
        std::vector<TrackState> tracks;
        std::vector<InstrumentState> instruments;
        std::vector<int> rowOrder; // which track is on which row (see rowOrder below)
        SongSections::List sections;
    };

    InstrumentState getInstrumentState (int index) const;
    void setInstrumentState (int index, const InstrumentState& state); // also updates the header
    void setAllInstrumentTracks (const std::vector<InstrumentState>& tracks);
    juce::String makeNewInstrumentName() const;
    MidiTrack& midiOf (int index) { return instrumentTracks[index].midi; }

    TrackState getTrackState (int trackIndex) const;
    void setTrackState (int trackIndex, const TrackState& state); // also updates the header
    void setAllTracks (const std::vector<TrackState>& tracks);
    juce::String makeNewTrackName() const; // "Audio 3", or whichever number is free

    Snapshot takeSnapshot() const;
    void restoreSnapshot (const Snapshot& snapshot);
    void pushUndoSnapshot (Snapshot snapshot);
    void notifySongChanged() { if (onSongChanged) onSongChanged(); }

    // Regions with takes: the name plus which take, e.g. "Take 4  (take 2 of 3)".
    static int numTakesOf (const AudioRegion& region) { return region.getNumTakes(); }
    static int numTakesOf (const MidiRegion& region)  { return region.numTakes; }
    template <typename Region>
    static juce::String takeLabel (const Region& region)
    {
        return numTakesOf (region) > 1 ? region.name + "  (take " + juce::String (region.currentTake + 1) + " of "
                                             + juce::String (numTakesOf (region)) + ")"
                                       : region.name;
    }
    void showTakeMenu (int numTakes, int currentTake, std::function<void (int take)> choose);
    void addTakeItems (juce::PopupMenu& menu, int numTakes, int currentTake, std::function<void (int take)> choose);

    // The Sampler: turn an audio region into an instrument you can play on your
    // keyboard (on a new instrument track). See TracksComponent.cpp.
    void makeInstrumentFromRegion (const AudioRegion& region);

    void addHarmonyItem (juce::PopupMenu& menu, int track, const AudioRegion& region, double beat);
    int findHarmonyTrack (int trackId, Harmony::Voice voice) const; // the one already under that track, or -1

    // Track colours (see TrackColours.h).
    juce::Colour pickNewTrackColour() const;
    void redrawInstrumentHeader (int index); // shows its name and colour as they are now
    void addColourMenu (juce::PopupMenu& menu, juce::Colour current, std::function<void (juce::Colour)> choose);
    void refreshTrackHeaders(); // show/hide headers to match the number of tracks
    double getSongEndBeat (int ignoringDrummerOfTrack) const;
    void writeDrummerPart (int index, double extraStart, double extraEnd);

    std::vector<Snapshot> undoStack, redoStack;
    static constexpr size_t maxUndoSteps = 200;

    // What a mouse drag on a region is doing.
    enum class DragMode { none, move, trimStart, trimEnd, loop, // loop = the top-right corner: repeat the region
                          fadeIn, fadeOut };                     // the round handles along an audio region's top edge

    // Audio regions' fade handles: where they are, and whether the mouse is on one.
    juce::Point<float> getFadeHandle (int track, const AudioRegion& region, bool fadeIn) const;
    std::optional<DragMode> getFadeHandleAt (int track, const AudioRegion& region, juce::Point<int> position) const;
    int hoveredAudioRegionId = 0; // (its fade handles are shown)

    // "The region under the mouse, and which track it's on."
    struct RegionHit
    {
        int track;
        AudioRegion region;
    };

    juce::Rectangle<int> getLaneArea (int row) const;
    int getRowOf (int track) const; // which row a track is on (see rowOrder)
    int getRowTop (int row) const;    // rows can be different heights (folded tracks are half height)
    int getRowHeight (int row) const;
    bool isFolded (int track) const;
    void setFolded (int track, bool shouldBeFolded);
    bool isSilenced (int track) const; // muted, or another track is soloed
    int getInstrumentTrackAt (int y) const; // its index, or -1 if not over an instrument lane
    float beatToX (double beat) const { return (float) TrackLayout::laneLeft + view.beatToX (beat); }
    int getAudioTrackAt (int y) const; // -1 if not over an audio lane

    juce::Rectangle<float> getRegionBounds (int track, const AudioRegion& region) const;
    struct MidiRegionHit
    {
        int index; // which instrument track
        MidiRegion region;
    };

    juce::Rectangle<float> getMidiRegionBounds (int index, const MidiRegion& region) const;
    std::optional<RegionHit> findRegionAt (juce::Point<int> position) const;
    std::optional<MidiRegionHit> findMidiRegionAt (juce::Point<int> position) const;
    std::optional<MidiRegionHit> findSelectedMidiRegion() const;
    DragMode getDragModeAt (juce::Rectangle<float> regionBox, juce::Point<int> position) const;

    void dragAudioRegion (const juce::MouseEvent& event);
    void dragMidiRegion (const juce::MouseEvent& event);
    bool splitMidiRegionAtPlayhead (double playhead);

    void drawAudioRegion (juce::Graphics& g, int track, const AudioRegion& region);
    void drawRecordingRegion (juce::Graphics& g);
    void drawMidiRegion (juce::Graphics& g, int index, const MidiRegion& region);
    void drawMidiRecording (juce::Graphics& g);
    void drawNotes (juce::Graphics& g, juce::Rectangle<float> box, const MidiRegion& region, juce::Colour colour);
    void updateLayout();

    Transport& transport;
    const TimelineView& view;
    AudioTrackList& audioTracks;
    AudioRecorder& recorder;
    InstrumentTrackList& instrumentTracks;
    MidiRecorder& midiRecorder;

    std::array<TrackHeaderComponent, InstrumentTrackList::maxTracks> instrumentHeaders;
    std::array<TrackHeaderComponent, AudioTrackList::maxTracks> audioHeaders;
    // "+ New Track": asks what you want to record (see NewTrackChooser).
    juce::TextButton newTrackButton { "+   New Track" };
    void showNewTrackChooser();
    void addTrackOfKind (NewTrackChooser::Kind kind);
    juce::String makeUniqueInstrumentName (const juce::String& base) const; // "Drums", "Drums 2"...
    int liveInstrumentIndex = 0; // the instrument track your keyboard plays (the last one you selected)

    std::array<juce::StringArray, InstrumentTrackList::maxTracks> menuChoices; // each menu's items (item ID - 1)
    juce::File getInstrumentFile (const juce::String& choice) const;          // the .sfz file for a choice (if any)
    std::array<SfzInstrument::State, InstrumentTrackList::maxTracks> shownInstrumentStates {};
    int recordTrackIndex = 0;
    int nextTrackId = 1;

    // The track order, top to bottom: each track's id (ids never change, even when
    // other tracks are added or deleted). Drag a track's header to move it.
    std::vector<int> rowOrder;
    int getIdOf (int track) const;
    int getTrackWithId (int id) const; // noTrack if there isn't one
    void syncRowOrder();               // drop deleted tracks, add new ones at the bottom
    std::optional<int> movingTrack;    // the track being dragged up or down (if any)
    int moveToGap = -1;                // where it would go: 0 = the top, getNumRows() = the bottom
    void dragTrackHeader (int track, const juce::MouseEvent& event);
    void endTrackHeaderDrag (const juce::MouseEvent& event);

    // The copied region (only one kind at a time). Copies share the audio/notes, so copying is instant.
    std::optional<AudioRegion> copiedAudioRegion;
    std::optional<MidiRegion> copiedMidiRegion;
    void placeCopy (int track, double startBeat); // puts the copied region down (one undo step)

    // Where a file being dragged over would land (shown as a highlight).
    struct DropTarget { int track = -1; double beat = 0.0; };
    std::optional<DropTarget> getDropTarget (int x, int y) const;
    // For MIDI files: an instrument lane (TrackLayout::instrumentTrack), or anywhere else = new tracks (audioTracks.size()).
    std::optional<DropTarget> getMidiDropTarget (int x, int y) const;
    static bool hasMidiFiles (const juce::StringArray& paths);
    std::optional<DropTarget> dropHighlight;

    // Song sections
    SongSections::List sections;
    int selectedSectionId = 0;
    bool isDraggingSection = false;
    std::optional<double> sectionDropTarget;
    void rearrangeSong (const SongSections::Pieces& wanted); // on every track, as one undo step

    // Selecting and dragging regions
    int selectedRegionId = 0;            // 0 = none (change it with selectOnly or selectGroup)
    RegionGroup::Ids selectedGroup;              // several selected regions (Ctrl+A, Shift+click): 2 or more, or empty
    void selectOnly (int regionId);
    void selectGroup (RegionGroup::Ids ids);
    bool isInGroup (int regionId) const  { return selectedGroup.count (regionId) > 0; }
    bool isSelected (int regionId) const { return regionId == selectedRegionId || isInGroup (regionId); }
    int getRegionIdAt (juce::Point<int> position) const;      // 0 = no region there
    bool groupMouseDown (const juce::MouseEvent& event);      // true = it was for the group
    void dragGroup (const juce::MouseEvent& event);
    void endGroupDrag (const juce::MouseEvent& event);
    void splitGroupAtPlayhead (double playhead);
    bool isDraggingGroup = false;
    double groupShift = 0.0;             // how far the group has been dragged, in beats

    // Dragging a box from an empty spot selects every region it touches, like on the Windows desktop.
    struct SelectionBox
    {
        double startBeat;                // where the drag began (in beats, so it stays put if the timeline scrolls)
        int startY;
        RegionGroup::Ids alreadySelected; // Shift+drag or Ctrl+drag adds to these
        bool visible = false;            // not until the mouse has really moved: a plain click is still a click
        juce::Rectangle<float> area {};
    };
    std::optional<SelectionBox> selectionBox;
    void beginSelectionBox (const juce::MouseEvent& event, RegionGroup::Ids alreadySelected);
    void dragSelectionBox (const juce::MouseEvent& event);
    bool isDraggingRegion = false;
    int draggingTrack = 0;               // an audio track, or an instrument track (negative, see TrackLayout)
    int draggingRegionId = 0;
    DragMode dragMode = DragMode::none;
    AudioRegion regionBeforeDrag;        // the region as it was when the drag began
    MidiRegion midiRegionBeforeDrag;     // (the same, when dragging a Piano region)
    Snapshot snapshotBeforeDrag;         // saved to the undo history only if the drag changes something
    bool dragChangedSomething = false;

    // Loop-dragging: where the repeats would end (shown as outlines until you let go).
    std::optional<double> loopEndBeat;
    double getDraggedRegionLengthInBeats() const;
    double getDraggedRegionEndBeat() const;
    void placeLoopRepeats();
    void placeRepeats (int track, const MidiRegion& region, double untilBeat);  // copies, back to back after it
    void placeRepeats (int track, const AudioRegion& region, double untilBeat);
    template <typename Region> void addRepeatItem (juce::PopupMenu& menu, int track, const Region& region, double regionEnd);

    // --- Volume automation ---
    static constexpr int noTrack = std::numeric_limits<int>::min();
    TrackAutomation& automationOf (int track);
    bool isAutomationShown (int track) const;
    int getAutomationTrackAt (juce::Point<int> position) const; // a lane showing automation, or noTrack
    float automationValueToY (juce::Rectangle<int> lane, float value) const;
    float yToAutomationValue (juce::Rectangle<int> lane, float y) const;
    int findAutomationPointAt (int track, juce::Point<int> position) const; // or -1
    double automationBeatAt (const juce::MouseEvent& event) const;
    bool isOnRegionEdgeOverAutomation (const juce::MouseEvent& event) const; // (edges can be dragged even there)
    bool automationMouseDown (const juce::MouseEvent& event); // true = it was for the automation
    void dragAutomationPoint (const juce::MouseEvent& event);
    void deleteAutomationPoint (int track, int pointIndex);
    void drawAutomation (juce::Graphics& g, int track);
    bool isDraggingAutomation = false;
    int automationDragTrack = 0, automationDragPoint = -1;
    int hoveredAutomationTrack = noTrack, hoveredAutomationPoint = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TracksComponent)
};
