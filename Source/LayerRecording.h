#pragma once
// LayerRecording.h - building a beat in layers.
//
// Record drums or keys with the cycle (loop) on, and every pass ADDS to what's
// there: hi-hats the first time round, then a kick, then a snare, hearing the
// earlier layers as you play. (Audio tracks keep each pass as a separate take.)
//
// The recorder keeps every pass one after another. This folds them all back onto
// the loop, together with whatever the track already had there, into one region.
// It never changes the originals, so any layer can be taken off again.
//
// UI thread only. Everything is in beats.

#include <algorithm>
#include <set>
#include "MidiTrack.h"

class LayerRecording
{
public:
    // existing: the track's regions before recording. name: for the region, if there was none.
    void start (std::vector<MidiRegion> existing, double loopStartBeat, double loopLengthInBeats, const juce::String& name)
    {
        original = std::move (existing);
        loopStart = loopStartBeat;
        length = loopLengthInBeats;
        cuts.clear();
        alreadyThere.clear();

        region = MidiRegion();
        region.name = name;
        region.startBeat = loopStart;
        region.length = length;

        // What's in the loop already. The first region there decides the name and the
        // quantizing (a region quantized differently keeps the timing you hear).
        const double loopEnd = loopStart + length;
        bool first = true;
        for (const auto& old : original)
        {
            if (old.getEndBeat() <= loopStart + tiny || old.startBeat >= loopEnd - tiny)
                continue;

            if (first)
            {
                region.name = old.name;
                region.quantizeGrid = old.quantizeGrid;
                region.quantizeStrength = old.quantizeStrength;
                if (old.startBeat >= loopStart - tiny && old.getEndBeat() <= loopEnd + tiny)
                    region.id = old.id; // the same region, with more in it (so an open editor keeps showing it)
            }
            first = false;

            const bool sameQuantize = old.quantizeGrid == region.quantizeGrid && old.quantizeStrength == region.quantizeStrength;
            for (auto note : *old.notes)
            {
                if (note.startBeat < old.contentOffset - tiny || note.startBeat >= old.contentOffset + old.length - tiny)
                    continue; // trimmed off
                const double start = sameQuantize ? old.startBeat + note.startBeat - old.contentOffset : old.getNoteStart (note);
                if (start < loopStart - tiny || start >= loopEnd - tiny)
                    continue; // outside the loop: it stays where it is
                note.lengthInBeats = juce::jmin (note.lengthInBeats, juce::jmin (old.getEndBeat(), loopEnd) - start);
                note.startBeat = juce::jmax (0.0, start - loopStart);
                alreadyThere.push_back (note);
            }
        }
        usedExisting = ! first;
    }

    const std::vector<MidiRegion>& getOriginal() const { return original; }
    bool addsToExisting() const { return usedExisting; }

    // The passes that have something in them, in order. `recorded` = the recorder's
    // notes; only those played before `now` (beats since the recording started) count.
    std::vector<int> getLayers (const MidiNotes& recorded, double now) const
    {
        std::set<int> layers;
        for (const auto& note : recorded)
            if (const auto p = place (note); p.pass >= 0 && isHere (p, now))
                layers.insert (p.pass);
        return { layers.begin(), layers.end() };
    }

    int countNotes (const MidiNotes& recorded, double now) const
    {
        return (int) std::count_if (recorded.begin(), recorded.end(), [&] (const auto& n) { return isHere (place (n), now); });
    }

    // The track's regions with the layers on (up to pass `lastPass`). leadIn = the length
    // of the count-in: what you played in it is kept just before the region.
    std::vector<MidiRegion> build (const MidiNotes& recorded, double now, double leadIn,
                                   int lastPass = std::numeric_limits<int>::max()) const
    {
        auto notes = alreadyThere;
        for (auto& note : notes)
            note.startBeat += leadIn;

        bool playedSomething = false;
        for (auto note : recorded)
        {
            const auto p = place (note);
            if (p.pass > lastPass || ! isHere (p, now))
                continue;

            if (p.pass >= 0)
            {
                const double heldUntil = note.startBeat + note.lengthInBeats - p.pass * length; // (on the loop)
                if (heldUntil > p.position)
                    note.lengthInBeats = juce::jmin (heldUntil, length) - p.position; // never past the loop's end
                playedSomething = true;
            }
            note.lengthInBeats = juce::jmax (shortestNote, note.lengthInBeats);
            note.startBeat = leadIn + p.position;
            if (note.startBeat >= 0.0)
                notes.push_back (note);
        }
        if (! playedSomething)
            return original;

        std::stable_sort (notes.begin(), notes.end(), [] (const auto& a, const auto& b) { return a.startBeat < b.startBeat; });
        auto layered = region;
        layered.contentOffset = leadIn;
        layered.notes = std::make_shared<const MidiNotes> (std::move (notes));
        return MidiTrack::placeOnTop (original, layered);
    }

    // Takes the latest layer off (or puts the last one you took off back). False = nothing to do.
    bool undo (const MidiNotes& recorded, double now)
    {
        const auto layers = getLayers (recorded, now);
        if (layers.empty())
            return false;
        cuts.push_back ({ layers.back(), now });
        return true;
    }

    bool redo()
    {
        if (cuts.empty())
            return false;
        cuts.pop_back();
        return true;
    }

private:
    static constexpr double tiny = 1.0e-6;
    static constexpr double shortestNote = 1.0 / 64.0;

    // Where a recorded note goes on the loop, and in which pass (-1 = the count-in).
    // A key pressed a hair before the loop comes round was meant for its first beat.
    struct Place { int pass; double position; };
    Place place (const MidiNote& note) const
    {
        if (note.startBeat < -MidiRecorder::aHairEarly)
            return { -1, note.startBeat };
        const int pass = (int) std::floor ((note.startBeat + MidiRecorder::aHairEarly) / length);
        return { pass, juce::jmax (0.0, note.startBeat - pass * length) };
    }

    bool isHere (const Place& p, double now) const
    {
        const double when = juce::jmax (0, p.pass) * length + p.position;
        if (when > now)
            return false;
        return std::none_of (cuts.begin(), cuts.end(), [&] (const Cut& cut) { return cut.pass == p.pass && when <= cut.upTo; });
    }

    struct Cut { int pass; double upTo; }; // everything played in this pass, up to then, is off

    std::vector<MidiRegion> original;
    MidiRegion region;      // the loop's region, still without its notes
    MidiNotes alreadyThere; // what the loop had in it before (start times from the loop's start)
    std::vector<Cut> cuts;
    double loopStart = 0.0, length = 4.0;
    bool usedExisting = false;
};
