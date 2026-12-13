#include "MidiExport.h"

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

        juce::MidiMessageSequence sequence;
        sequence.addEvent (juce::MidiMessage::textMetaEvent (3, part.name), 0.0); // 3 = the track's name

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

                const double noteEnd = juce::jmin (noteStart + note.lengthInBeats, regionEnd);

                if (note.isPedal())
                {
                    sequence.addEvent (juce::MidiMessage::controllerEvent (channel, 64, 127), toTicks (noteStart));
                    sequence.addEvent (juce::MidiMessage::controllerEvent (channel, 64, 0), toTicks (noteEnd));
                }
                else
                {
                    sequence.addEvent (juce::MidiMessage::noteOn (channel, note.noteNumber, (juce::uint8) juce::jlimit (1, 127, note.velocity)),
                                       toTicks (noteStart));
                    sequence.addEvent (juce::MidiMessage::noteOff (channel, note.noteNumber), toTicks (noteEnd));
                }
            }
        }

        sequence.sort();
        sequence.updateMatchedPairs();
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
