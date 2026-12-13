#include "MidiExport.h"
#include <array>

namespace MidiExport
{
juce::String write (const juce::File& file, const std::vector<Part>& parts,
                    double bpm, int timeSigNumerator, int timeSigDenominator, double startBeat)
{
    constexpr int ticksPerBeat = 960; // the file's resolution: 960 steps per quarter note
    const auto toTicks = [&] (double beat) { return juce::jmax (0.0, std::round ((beat - startBeat) * ticksPerBeat)); };

    juce::MidiFile midiFile;
    midiFile.setTicksPerQuarterNote (ticksPerBeat);

    // Track 1: the tempo and time signature.
    {
        juce::MidiMessageSequence conductor;
        conductor.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::round (60000000.0 / bpm)), 0.0);
        conductor.addEvent (juce::MidiMessage::timeSignatureMetaEvent (timeSigNumerator, timeSigDenominator), 0.0);
        midiFile.addTrack (conductor);
    }

    // One track per part, each on its own channel (1-16, skipping 10, which is for drums).
    int nextChannel = 1;

    for (const auto& part : parts)
    {
        int channel = 10;
        if (! part.isDrums)
        {
            channel = nextChannel;
            nextChannel = nextChannel == 9 ? 11 : (nextChannel % 16) + 1;
        }

        // 1. Every note as it plays, in ticks: { start, end, key, velocity }.
        struct Note { double start, end; int key, velocity; };
        std::vector<Note> notes;

        for (const auto& region : part.regions)
        {
            const double regionEnd = region.getEndBeat();

            for (const auto& note : *region.notes)
            {
                if (note.startBeat < region.contentOffset)
                    continue; // trimmed off the left of the region

                const double noteStart = region.getNoteStart (note);
                if (noteStart >= regionEnd || noteStart < startBeat)
                    continue; // trimmed off the right (or before what we're exporting)

                const double noteEnd = juce::jmin (noteStart + note.lengthInBeats, regionEnd); // a note never outlasts its region
                notes.push_back ({ toTicks (noteStart), juce::jmax (toTicks (noteStart) + 1.0, toTicks (noteEnd)), note.noteNumber, juce::jlimit (1, 127, note.velocity) });
            }
        }

        std::stable_sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });

        // 2. Like playback: pressing a key that's still held lifts it first. So a
        //    note ends where the next one on the same key starts. (Overlapping
        //    notes on one key confuse other apps.) And every note lasts at least
        //    a moment, so its press and release are never in the wrong order.
        std::array<Note*, MidiNote::numKeys> held {};
        for (auto& note : notes)
        {
            if (auto* earlier = held[(size_t) note.key]; earlier != nullptr && earlier->end > note.start)
                earlier->end = note.start;
            held[(size_t) note.key] = &note;
        }

        // 3. Presses and releases in time order (a release before a press at the same moment).
        struct Event { double tick; bool isPress; int key, velocity; };
        std::vector<Event> events;
        for (const auto& note : notes)
        {
            if (note.end <= note.start)
                continue; // (cut to nothing by the next note on its key)
            events.push_back ({ note.start, true,  note.key, note.velocity });
            events.push_back ({ note.end,   false, note.key, 0 });
        }
        std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b)
        {
            return a.tick != b.tick ? a.tick < b.tick : (! a.isPress && b.isPress);
        });

        juce::MidiMessageSequence sequence;
        sequence.addEvent (juce::MidiMessage::textMetaEvent (3, part.name), 0.0); // 3 = the track's name

        for (const auto& event : events)
        {
            if (event.key == MidiNote::sustainPedal)
                sequence.addEvent (juce::MidiMessage::controllerEvent (channel, 64, event.isPress ? 127 : 0), event.tick);
            else if (event.isPress)
                sequence.addEvent (juce::MidiMessage::noteOn (channel, event.key, (juce::uint8) event.velocity), event.tick);
            else
                sequence.addEvent (juce::MidiMessage::noteOff (channel, event.key), event.tick);
        }

        midiFile.addTrack (sequence);
    }

    file.deleteFile();
    juce::FileOutputStream stream (file);
    if (stream.failedToOpen())
        return "Couldn't write to " + file.getFullPathName() + ". Is it open in another program?";

    if (! midiFile.writeTo (stream, 1)) // type 1: several tracks played together
        return "Couldn't write the MIDI file.";

    return {};
}
}
