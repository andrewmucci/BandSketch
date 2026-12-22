#include "MidiTrack.h"

//==============================================================================
// MidiTrack: playback

namespace
{
    // "Let go": a note-off for a key, or "pedal up" for the sustain pedal.
    juce::MidiMessage makeKeyUp (int key)
    {
        return key == MidiNote::sustainPedal ? juce::MidiMessage::controllerEvent (1, 64, 0)
                                             : juce::MidiMessage::noteOff (1, key);
    }
}

void MidiTrack::addPlayback (juce::MidiBuffer& output, int numSamples, double blockStartBeat,
                             double samplesPerBeat, double muteFromBeat)
{
    const double blockEndBeat = blockStartBeat + numSamples / samplesPerBeat;

    // Which sample of this block does a beat fall on?
    const auto sampleFor = [&] (double beat)
    {
        return juce::jlimit (0, numSamples - 1, (int) std::floor ((beat - blockStartBeat) * samplesPerBeat));
    };

    // 1. Keys going DOWN in this block.
    {
        const juce::SpinLock::ScopedTryLockType tryLock (lock);

        if (tryLock.isLocked()) // (if the UI is mid-edit, skip; key-ups below still happen)
        {
            for (const auto& region : regions)
            {
                const double regionEnd = juce::jmin (region.getEndBeat(), muteFromBeat);

                for (const auto& note : *region.notes)
                {
                    if (note.startBeat < region.contentOffset)
                        continue; // trimmed off the left of the region

                    // Where this note lands on the timeline (after quantizing).
                    const double noteStart = region.getNoteStart (note);
                    if (noteStart >= regionEnd || noteStart < blockStartBeat || noteStart >= blockEndBeat)
                        continue; // not in this block (or trimmed off the right)

                    const int position = sampleFor (noteStart);
                    auto& keyUp = keyUpAt[(size_t) note.noteNumber];

                    if (keyUp != notHeld) // same key still down from an earlier note: lift it first
                        output.addEvent (makeKeyUp (note.noteNumber), position);

                    output.addEvent (note.isPedal() ? juce::MidiMessage::controllerEvent (1, 64, 127)
                                                    : juce::MidiMessage::noteOn (1, note.noteNumber, (juce::uint8) note.velocity),
                                     position);
                    keyUp = juce::jmin (noteStart + note.lengthInBeats, regionEnd); // a note never outlasts its region
                }
            }
        }
    }

    // 2. Keys coming UP in this block.
    for (int key = 0; key < MidiNote::numKeys; ++key)
    {
        auto& keyUp = keyUpAt[(size_t) key];
        if (keyUp != notHeld && keyUp < blockEndBeat)
        {
            output.addEvent (makeKeyUp (key), sampleFor (keyUp));
            keyUp = notHeld;
        }
    }
}

void MidiTrack::releaseAllNotes (juce::MidiBuffer& output)
{
    for (int key = 0; key < MidiNote::numKeys; ++key)
    {
        if (keyUpAt[(size_t) key] != notHeld)
        {
            output.addEvent (makeKeyUp (key), 0);
            keyUpAt[(size_t) key] = notHeld;
        }
    }
}

//==============================================================================
// MidiTrack: editing (UI thread)

std::vector<MidiRegion> MidiTrack::getRegions() const
{
    const juce::SpinLock::ScopedLockType scopedLock (lock);
    return regions;
}

void MidiTrack::setRegions (std::vector<MidiRegion> newRegions)
{
    {
        const juce::SpinLock::ScopedLockType scopedLock (lock);
        std::swap (regions, newRegions);
    }
    // the old list is freed here, outside the lock
}

std::vector<MidiRegion> MidiTrack::placeOnTop (const std::vector<MidiRegion>& existing, const MidiRegion& newRegion)
{
    const double newStart = newRegion.startBeat;
    const double newEnd = newRegion.getEndBeat();

    std::vector<MidiRegion> result;

    for (const auto& old : existing)
    {
        if (old.id == newRegion.id)
            continue; // the region's own old copy (after moving it)

        if (old.getEndBeat() <= newStart || old.startBeat >= newEnd)
        {
            result.push_back (old); // not overlapping: keep it
            continue;
        }

        if (old.startBeat < newStart) // the part before the new region
        {
            MidiRegion leftPiece = old;
            leftPiece.length = newStart - old.startBeat;
            result.push_back (leftPiece);
        }

        if (old.getEndBeat() > newEnd) // the part after it
        {
            const double cut = newEnd - old.startBeat;

            MidiRegion rightPiece = old;
            rightPiece.id = AudioRegion::makeNewId();
            rightPiece.startBeat = newEnd;
            rightPiece.contentOffset = old.contentOffset + cut;
            rightPiece.length = old.length - cut;
            result.push_back (rightPiece);
        }
    }

    result.push_back (newRegion);
    return result;
}

//==============================================================================
// MidiRecorder

void MidiRecorder::startRecording (double beat, double leadIn)
{
    numEvents = 0;
    startBeat = beat;
    endBeat = beat;
    leadInBeats = leadIn;
    recording = true;
}

void MidiRecorder::addKey (double beat, int noteNumber, int velocity)
{
    const int index = numEvents.load();
    if (! recording || index >= maxEvents)
        return;

    events[(size_t) index] = { beat, noteNumber, velocity };
    numEvents = index + 1; // publish it only once it's fully written
}

void MidiRecorder::finishRecording()
{
    if (recording.exchange (false))
        needsSaving = true;
}

MidiNotes MidiRecorder::getNotes (bool includeHeldKeys) const
{
    // The recorder stores separate "key down" and "key up" events. Here we pair
    // them up into notes with a start and a length.
    constexpr double shortestNote = 1.0 / 64.0;
    const double start = startBeat;
    const int count = numEvents;

    MidiNotes notes;
    std::array<int, MidiNote::numKeys> noteStillDown; // index into `notes`, or -1
    noteStillDown.fill (-1);

    const auto release = [&] (int key, double beat)
    {
        auto& note = notes[(size_t) noteStillDown[(size_t) key]];
        note.lengthInBeats = juce::jmax (shortestNote, beat - start - note.startBeat);
        noteStillDown[(size_t) key] = -1;
    };

    for (int i = 0; i < count; ++i)
    {
        const auto& event = events[(size_t) i];

        if (noteStillDown[(size_t) event.noteNumber] >= 0)
            release (event.noteNumber, event.beat); // a key-up, or the same key pressed again

        if (event.velocity > 0)
        {
            noteStillDown[(size_t) event.noteNumber] = (int) notes.size();
            notes.push_back ({ event.noteNumber, event.velocity, event.beat - start, shortestNote });
        }
    }

    if (! includeHeldKeys)
    {
        MidiNotes finished;
        for (int i = 0; i < (int) notes.size(); ++i)
            if (noteStillDown[(size_t) notes[(size_t) i].noteNumber] != i)
                finished.push_back (notes[(size_t) i]);
        return finished;
    }

    // Keys still held: they last until now.
    for (int key = 0; key < MidiNote::numKeys; ++key)
        if (noteStillDown[(size_t) key] >= 0)
            release (key, endBeat);

    return notes; // already in start order, because that's the order you played them
}

MidiRegion MidiRecorder::createRegion() const
{
    const double leadIn = leadInBeats;

    auto notes = getNotes();
    bool playedSomething = false;
    for (auto& note : notes)
    {
        const double end = note.startBeat + note.lengthInBeats;
        const bool pedalHeldOver = note.isPedal() && end > 0.0; // pressed in the count-in, still down on beat 1
        if (note.startBeat < 0.0 && (note.startBeat >= -aHairEarly || pedalHeldOver))
        {
            if (end > 0.0)
                note.lengthInBeats = end;
            note.startBeat = 0.0;
        }
        playedSomething = playedSomething || note.startBeat >= 0.0;
        note.startBeat += leadIn; // (counted from the start of the count-in from now on)
    }

    MidiRegion region;
    region.startBeat = startBeat;
    region.contentOffset = leadIn;
    region.length = juce::jmax (0.25, endBeat - startBeat);
    if (! playedSomething)
        notes.clear();
    std::stable_sort (notes.begin(), notes.end(), [] (const auto& a, const auto& b) { return a.startBeat < b.startBeat; });
    region.notes = std::make_shared<const MidiNotes> (std::move (notes));
    return region;
}
