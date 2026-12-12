#pragma once
// MidiTrack.h - MIDI on the timeline. The same ideas as audio, but with notes:
//
//   MidiNote     = one note: which key, how hard, when it starts and how long.
//   MidiRegion   = a box on the timeline that plays (part of) a list of notes.
//   MidiTrack    = the Piano track: its regions, and the code that turns them
//                  into "key down" / "key up" messages for the instrument.
//   MidiRecorder = catches the keys you play while recording.
//
// Everything is measured in BEATS, not seconds or samples. So if you change the
// tempo, a recorded part speeds up or slows down with the song, and every note
// stays on the beat it was played on.

#include <array>
#include <limits>
#include "AudioTrack.h" // for AudioRegion::makeNewId (audio and MIDI regions share one ID counter)

struct MidiNote
{
    int noteNumber = 60;         // which key (60 = middle C)
    int velocity = 100;          // how hard it was played (1-127)
    double startBeat = 0.0;      // from the start of the recording
    double lengthInBeats = 0.25; // how long the key was held
};

using MidiNotes = std::vector<MidiNote>; // always sorted by startBeat

struct MidiRegion
{
    int id = AudioRegion::makeNewId();
    juce::String name;
    std::shared_ptr<const MidiNotes> notes; // shared and never changed, like an AudioClip
    double startBeat = 0.0;                 // where the box starts on the timeline
    double contentOffset = 0.0;             // how far into the notes the box starts (for trimming)
    double length = 4.0;                    // how long the box is, in beats

    double getEndBeat() const { return startBeat + length; }
};

class MidiTrack
{
public:
    MidiTrack() { keyUpAt.fill (notHeld); }

    // --- Audio thread ---
    // Adds this block's "key down" and "key up" messages to `output`. Notes from
    // muteFromBeat onwards stay silent (used while recording over a part).
    void addPlayback (juce::MidiBuffer& output, int numSamples, double blockStartBeat, double samplesPerBeat,
                      double muteFromBeat = std::numeric_limits<double>::max());

    // Lets go of every key the track is holding down (when you stop, or jump).
    void releaseAllNotes (juce::MidiBuffer& output);

    // --- UI thread ---
    std::vector<MidiRegion> getRegions() const;
    void setRegions (std::vector<MidiRegion> newRegions);
    void addRegionOnTop (const MidiRegion& newRegion) { setRegions (placeOnTop (getRegions(), newRegion)); }

    // Like AudioTrack::placeOnTop: anything underneath the new region is trimmed or split away.
    static std::vector<MidiRegion> placeOnTop (const std::vector<MidiRegion>& existing, const MidiRegion& topRegion);

private:
    mutable juce::SpinLock lock;
    std::vector<MidiRegion> regions;

    // Audio thread only: for each key we pressed, the beat at which to let it go.
    // We decide that the moment the key goes down, so it ALWAYS comes back up,
    // even if you move or delete the region while the note is sounding.
    static constexpr double notHeld = -1.0;
    std::array<double, 128> keyUpAt;
};

class MidiRecorder
{
public:
    MidiRecorder() { events.resize (maxEvents); } // reserve the memory up front (no allocating on the audio thread)

    // --- Audio thread ---
    void startRecording (double startBeat);
    void addKey (double beat, int noteNumber, int velocity); // velocity 0 = key released
    void setCurrentBeat (double beat) { endBeat = beat; }
    void finishRecording();

    // --- UI thread ---
    bool isRecording() const    { return recording; }
    bool takeNeedsSaving()      { return needsSaving.exchange (false); }
    double getStartBeat() const { return startBeat; }
    double getEndBeat() const   { return endBeat; }

    // The notes recorded so far, with start times counted from getStartBeat().
    // Keys still held down last until the current position.
    MidiNotes getNotes() const;

private:
    struct KeyEvent
    {
        double beat;
        int noteNumber;
        int velocity;
    };

    static constexpr int maxEvents = 100000; // ~50,000 notes per take
    std::vector<KeyEvent> events;
    std::atomic<int> numEvents { 0 };
    std::atomic<bool> recording { false }, needsSaving { false };
    std::atomic<double> startBeat { 0.0 }, endBeat { 0.0 };
};
