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
    // The sustain pedal is stored as a "note" too, on this made-up key number
    // (real keys are 0-127): it starts when you press the pedal and lasts until
    // you let go. That way recording, editing and saving all just work for it.
    static constexpr int sustainPedal = 128;
    static constexpr int numKeys = 129; // 128 real keys + the pedal

    bool isPedal() const { return noteNumber == sustainPedal; }

    int noteNumber = 60;         // which key (60 = middle C), or sustainPedal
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

    // Quantize: pull each note's start towards the nearest grid line.
    // The notes themselves never change; this is just how they're PLAYED, so
    // you can change your mind (or turn it off) and get your original timing back.
    double quantizeGrid = 0.0;    // in beats: 0.5 = 1/8 notes, 0.25 = 1/16, 0 = off
    float quantizeStrength = 1.0f; // 1 = right onto the grid, 0.5 = halfway there

    // Loop recording: the passes ("takes") lie one after another in `notes`,
    // takeSpacing beats apart. Picking another take moves contentOffset.
    int numTakes = 1, currentTake = 0;
    double takeSpacing = 0.0;

    // Written by the Drummer (so changing its style can rewrite it). Once you
    // edit the notes yourself, it's yours, and the Drummer leaves it alone.
    bool byDrummer = false;

    void chooseTake (int take)
    {
        take = juce::jlimit (0, numTakes - 1, take);
        contentOffset = juce::jmax (0.0, contentOffset + (take - currentTake) * takeSpacing);
        currentTake = take;
    }

    double getEndBeat() const { return startBeat + length; }

    // Dragging the left edge: every note stays where it is in time. Past the start of
    // the recording you get empty space, to draw a lead-in in. (Not with several takes:
    // the space before a take is the end of the one before it.)
    double getFurthestLeft() const { return numTakes > 1 ? juce::jmin (contentOffset, startBeat) : startBeat; } // in beats
    void moveLeftEdge (double shift) // + = later (shorter), - = earlier (longer)
    {
        startBeat += shift;
        length -= shift;
        contentOffset += shift;
        if (contentOffset < 0.0)
        {
            MidiNotes later;
            if (notes != nullptr)
                later = *notes;
            for (auto& note : later)
                note.startBeat -= contentOffset;
            notes = std::make_shared<const MidiNotes> (std::move (later));
            contentOffset = 0.0;
        }
    }

    // Where a note actually starts on the timeline, after quantizing.
    double getNoteStart (const MidiNote& note) const
    {
        const double played = startBeat + (note.startBeat - contentOffset);
        if (quantizeGrid <= 0.0 || note.isPedal()) // (the pedal keeps your timing)
            return played;

        const double nearestGridLine = std::round (played / quantizeGrid) * quantizeGrid;
        return juce::jmax (startBeat, played + (nearestGridLine - played) * quantizeStrength);
    }
};

class MidiTrack
{
public:
    MidiTrack() { keyUpAt.fill (notHeld); }

    std::atomic<bool> muted { false }, soloed { false }; // the Piano header's M and S buttons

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
    std::array<double, MidiNote::numKeys> keyUpAt;
};

class MidiRecorder
{
public:
    MidiRecorder() { events.resize (maxEvents); } // reserve the memory up front (no allocating on the audio thread)

    // --- Audio thread ---
    // leadIn: the count-in before startBeat, in beats. Keys you play in it are kept too.
    void startRecording (double startBeat, double leadIn = 0.0);
    void addKey (double beat, int noteNumber, int velocity); // velocity 0 = key released
    void setCurrentBeat (double beat) { endBeat = beat; }
    void finishRecording();

    // --- UI thread ---
    bool isRecording() const    { return recording; }
    bool takeNeedsSaving()      { return needsSaving.exchange (false); }
    double getStartBeat() const { return startBeat; }
    double getEndBeat() const   { return endBeat; }
    double getLeadIn() const    { return leadInBeats; }

    // The notes recorded so far, with start times counted from getStartBeat().
    // Keys still held down last until the current position. Notes from the count-in
    // start before 0.
    MidiNotes getNotes (bool includeHeldKeys = true) const;

    // The finished take as a region, from where the recording started. What you played in
    // the count-in is in there too, just before the region: drag its left edge to the left
    // to bring it back. A key pressed only a hair early was meant for the first beat, so it
    // moves onto it. No notes = you didn't play anything after the count-in.
    MidiRegion createRegion() const;

    // Half a 16th note: a key pressed closer than this to the first beat was aiming for it.
    static constexpr double aHairEarly = 0.125;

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
    std::atomic<double> startBeat { 0.0 }, endBeat { 0.0 }, leadInBeats { 0.0 };
};
