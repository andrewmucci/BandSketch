#include "MidiImport.h"
#include <map>

bool MidiImport::canImport (const juce::File& file)
{
    return file.hasFileExtension ("mid;midi;smf;kar");
}

MidiImport::Result MidiImport::read (const juce::File& file)
{
    juce::FileInputStream stream (file);
    if (! stream.openedOk())
    {
        Result result;
        result.error = "Couldn't open \"" + file.getFileName() + "\"";
        return result;
    }
    return read (stream, file.getFileNameWithoutExtension());
}

MidiImport::Result MidiImport::read (juce::InputStream& stream, const juce::String& fallbackName)
{
    Result result;
    juce::MidiFile midiFile;
    if (! midiFile.readFrom (stream, true))
    {
        result.error = "\"" + fallbackName + "\" isn't a MIDI file BandSketch can read";
        return result;
    }

    const int ticksPerQuarterNote = midiFile.getTimeFormat();
    if (ticksPerQuarterNote <= 0)
    {
        // (Negative = timed in SMPTE frames, used for film work: rare in song files.)
        result.error = "\"" + fallbackName + "\" is timed in video frames, not beats, so BandSketch can't place its notes";
        return result;
    }
    const auto toBeats = [ticksPerQuarterNote] (double ticks) { return ticks / ticksPerQuarterNote; };

    // The song's tempo and time signature: the first ones in the file.
    {
        juce::MidiMessageSequence tempos, signatures;
        midiFile.findAllTempoEvents (tempos);
        midiFile.findAllTimeSigEvents (signatures);
        if (tempos.getNumEvents() > 0)
        {
            const double secondsPerQuarter = tempos.getEventPointer (0)->message.getTempoSecondsPerQuarterNote();
            if (secondsPerQuarter > 0.0)
                result.bpm = 60.0 / secondsPerQuarter;
        }
        if (signatures.getNumEvents() > 0)
            signatures.getEventPointer (0)->message.getTimeSignatureInfo (result.timeSigNumerator, result.timeSigDenominator);
    }

    for (int trackIndex = 0; trackIndex < midiFile.getNumTracks(); ++trackIndex)
    {
        juce::MidiMessageSequence sequence (*midiFile.getTrack (trackIndex));
        sequence.updateMatchedPairs(); // links each key down to its key up

        juce::String trackName;
        for (const auto* event : sequence)
            if (event->message.isTrackNameEvent())
            {
                trackName = event->message.getTextFromTextMetaEvent().trim();
                break;
            }

        // One part per channel the track uses (most tracks use one).
        std::map<int, MidiNotes> byChannel;
        std::map<int, double> pedalDownAt; // channel -> beat the pedal went down

        for (const auto* event : sequence)
        {
            const auto& message = event->message;
            const int channel = message.getChannel(); // 1-16 (0 for meta events)
            const double beat = toBeats (message.getTimeStamp());

            if (message.isNoteOn())
            {
                MidiNote note;
                note.noteNumber = message.getNoteNumber();
                note.velocity = juce::jlimit (1, 127, (int) message.getVelocity());
                note.startBeat = beat;
                const double end = event->noteOffObject != nullptr ? toBeats (event->noteOffObject->message.getTimeStamp())
                                                                   : beat + 0.25; // (a key that never comes up: a short note)
                note.lengthInBeats = juce::jmax (1.0 / 64.0, end - beat);
                byChannel[channel].push_back (note);
            }
            else if (message.isSustainPedalOn() && channel != 10)
            {
                if (pedalDownAt.count (channel) == 0)
                    pedalDownAt[channel] = beat;
            }
            else if (message.isSustainPedalOff() && channel != 10)
            {
                if (auto it = pedalDownAt.find (channel); it != pedalDownAt.end())
                {
                    MidiNote pedal;
                    pedal.noteNumber = MidiNote::sustainPedal;
                    pedal.velocity = 127;
                    pedal.startBeat = it->second;
                    pedal.lengthInBeats = juce::jmax (1.0 / 64.0, beat - it->second);
                    byChannel[channel].push_back (pedal);
                    pedalDownAt.erase (it);
                }
            }
        }

        // A pedal still held at the end lets go with the last note.
        for (auto& [channel, downAt] : pedalDownAt)
        {
            auto& notes = byChannel[channel];
            double last = downAt;
            for (const auto& note : notes)
                last = juce::jmax (last, note.startBeat + note.lengthInBeats);
            if (last > downAt)
                notes.push_back ({ MidiNote::sustainPedal, 127, downAt, last - downAt });
        }

        // (A track holding several instruments: its drums are just called "Drums".)
        const bool sharedTrack = std::count_if (byChannel.begin(), byChannel.end(), [] (const auto& entry)
        {
            return std::any_of (entry.second.begin(), entry.second.end(), [] (const MidiNote& n) { return ! n.isPedal(); });
        }) > 1;

        int partsFromThisTrack = 0;
        for (auto& [channel, notes] : byChannel)
        {
            const bool hasKeys = std::any_of (notes.begin(), notes.end(), [] (const MidiNote& n) { return ! n.isPedal(); });
            if (! hasKeys)
                continue; // (only pedal, no notes: nothing to hear)

            std::stable_sort (notes.begin(), notes.end(), [] (const MidiNote& a, const MidiNote& b) { return a.startBeat < b.startBeat; });

            Part part;
            part.isDrums = channel == 10;
            if (part.isDrums && (sharedTrack || trackName.isEmpty()))
                part.name = "Drums";
            else
            {
                part.name = trackName.isNotEmpty() ? trackName : fallbackName;
                if (++partsFromThisTrack > 1)
                    part.name << " " << partsFromThisTrack;
            }
            for (const auto& note : notes)
                part.endBeat = juce::jmax (part.endBeat, note.startBeat + note.lengthInBeats);
            part.notes = std::move (notes);
            result.parts.push_back (std::move (part));
        }
    }

    if (result.parts.empty())
        result.error = "\"" + fallbackName + "\" has no notes in it";
    return result;
}
