// MidiImportCheck - a small developer tool (not part of the app): checks that
// MIDI files come into BandSketch with every note where it should be.
//
//   1. Round trip: parts written by MidiExport (piano with pedal, drums on
//      channel 10) read back the same: notes, lengths, velocities, tempo.
//   2. A file like other apps write: one track with three channels (piano,
//      bass, drums), key-ups written as "key down at velocity 0", 480 ticks a beat.
//   3. Files that aren't MIDI, or have no notes, give a message (no crash).
//
//   MidiImportCheck.exe               (exits 1 if any check fails)
//   MidiImportCheck.exe song.mid      (just lists what BandSketch would import from song.mid)

#include "../Source/MidiImport.h"
#include "../Source/MidiExport.h"
#include <iostream>

namespace
{
    int failures = 0;

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
        if (! ok) ++failures;
    }

    bool near (double a, double b) { return std::abs (a - b) < 1.0e-3; }

    MidiImport::Result readBytes (const juce::MemoryBlock& bytes, const juce::String& name)
    {
        juce::MemoryInputStream stream (bytes, false);
        return MidiImport::read (stream, name);
    }

    const MidiImport::Part* findPart (const MidiImport::Result& result, bool drums)
    {
        for (const auto& part : result.parts)
            if (part.isDrums == drums)
                return &part;
        return nullptr;
    }

    int countKeys (const MidiNotes& notes)
    {
        return (int) std::count_if (notes.begin(), notes.end(), [] (const MidiNote& n) { return ! n.isPedal(); });
    }
}

int main (int argc, char* argv[])
{
    if (argc > 1)
    {
        const auto result = MidiImport::read (juce::File (juce::String (argv[1])));
        std::cout << "Tempo " << result.bpm << ", time signature " << result.timeSigNumerator << "/" << result.timeSigDenominator << "\n";
        for (const auto& part : result.parts)
            std::cout << "  " << part.name << (part.isDrums ? " (drums)" : "") << ": " << countKeys (part.notes) << " notes, "
                      << (part.notes.size() - (size_t) countKeys (part.notes)) << " pedal, ends on beat " << part.endBeat << "\n";
        if (result.error.isNotEmpty())
            std::cout << "Message: " << result.error << "\n";
        return result.parts.empty() ? 1 : 0;
    }

    // ---- 1. Round trip through MidiExport ---------------------------------
    std::cout << "Round trip (BandSketch's own MIDI export)\n";
    {
        auto pianoNotes = std::make_shared<MidiNotes> (MidiNotes {
            { MidiNote::sustainPedal, 127, 0.0, 3.5 },
            { 60, 100, 0.0, 1.0 }, { 64, 90, 1.0, 0.5 }, { 67, 80, 1.5, 0.5 }, { 72, 127, 2.0, 2.0 } });
        auto drumNotes = std::make_shared<MidiNotes> (MidiNotes {
            { 36, 110, 0.0, 0.25 }, { 42, 70, 0.5, 0.25 }, { 38, 105, 1.0, 0.25 }, { 42, 70, 1.5, 0.25 } });

        MidiRegion piano;  piano.name = "Piano"; piano.notes = pianoNotes; piano.startBeat = 0.0; piano.length = 4.0;
        MidiRegion drums;  drums.name = "Drums"; drums.notes = drumNotes;  drums.startBeat = 0.0; drums.length = 4.0;

        std::vector<MidiExport::Part> parts;
        parts.push_back ({ "Piano", { piano }, false });
        parts.push_back ({ "Drums", { drums }, true });

        const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("MidiImportCheck.mid");
        const auto error = MidiExport::write (file, parts, 93.0, 3, 4);
        check (error.isEmpty(), "MidiExport wrote a test file " + error);

        const auto result = MidiImport::read (file);
        check (result.error.isEmpty(), "read it without a message (" + result.error + ")");
        check (result.parts.size() == 2, "two parts (got " + juce::String ((int) result.parts.size()) + ")");
        check (near (result.bpm, 93.0), "tempo 93 (got " + juce::String (result.bpm) + ")");
        check (result.timeSigNumerator == 3 && result.timeSigDenominator == 4, "time signature 3/4");

        if (auto* p = findPart (result, false))
        {
            check (p->name == "Piano", "the piano part keeps its name (got \"" + p->name + "\")");
            check (countKeys (p->notes) == 4, "4 piano notes");
            const auto pedals = std::count_if (p->notes.begin(), p->notes.end(), [] (const MidiNote& n) { return n.isPedal(); });
            check (pedals == 1, "the sustain pedal comes back");
            bool same = true;
            for (const auto& want : *pianoNotes)
            {
                const bool found = std::any_of (p->notes.begin(), p->notes.end(), [&want] (const MidiNote& got)
                {
                    return got.noteNumber == want.noteNumber && near (got.startBeat, want.startBeat)
                        && near (got.lengthInBeats, want.lengthInBeats)
                        && (want.isPedal() || got.velocity == want.velocity);
                });
                same = same && found;
            }
            check (same, "every piano note (and the pedal) has the same key, start, length and velocity");
            check (std::is_sorted (p->notes.begin(), p->notes.end(), [] (const MidiNote& a, const MidiNote& b) { return a.startBeat < b.startBeat; }),
                   "notes are sorted by start");
            check (near (p->endBeat, 4.0), "the part ends on beat 4 (got " + juce::String (p->endBeat) + ")");
        }
        else check (false, "a piano part");

        if (auto* d = findPart (result, true))
            check (countKeys (d->notes) == 4 && d->notes[0].noteNumber == 36, "the drum part (channel 10) has its 4 hits, kick first");
        else check (false, "a drum part on channel 10");

        file.deleteFile();
    }

    // ---- 2. One track, three channels, velocity-0 key-ups ----------------
    std::cout << "A file from another app (one track, three channels)\n";
    {
        juce::MidiMessageSequence track;
        auto add = [&track] (juce::MidiMessage m, double tick) { m.setTimeStamp (tick); track.addEvent (m); };
        add (juce::MidiMessage::textMetaEvent (3, "Song"), 0);
        add (juce::MidiMessage::tempoMetaEvent (500000), 0);           // 120 BPM
        add (juce::MidiMessage::timeSignatureMetaEvent (6, 8), 0);
        for (int beat = 0; beat < 8; ++beat)                            // piano: 8 quarter notes, channel 1
        {
            add (juce::MidiMessage::noteOn (1, 60 + beat, (juce::uint8) 100), beat * 480.0);
            add (juce::MidiMessage::noteOn (1, 60 + beat, (juce::uint8) 0), beat * 480.0 + 240.0); // "off" as velocity 0
        }
        add (juce::MidiMessage::noteOn (2, 36, (juce::uint8) 90), 0);   // bass: one long note, channel 2
        add (juce::MidiMessage::noteOff (2, 36), 1920.0);
        for (int hit = 0; hit < 16; ++hit)                              // drums: 16 hats, channel 10
        {
            add (juce::MidiMessage::noteOn (10, 42, (juce::uint8) 80), hit * 240.0);
            add (juce::MidiMessage::noteOff (10, 42), hit * 240.0 + 60.0);
        }
        track.sort();

        juce::MidiFile midiFile;
        midiFile.setTicksPerQuarterNote (480);
        midiFile.addTrack (track);
        juce::MemoryOutputStream out;
        midiFile.writeTo (out, 0); // format 0: everything in one track
        const auto result = readBytes (out.getMemoryBlock(), "from another app");

        check (result.error.isEmpty(), "read it without a message (" + result.error + ")");
        check (result.parts.size() == 3, "three parts, one per channel (got " + juce::String ((int) result.parts.size()) + ")");
        check (near (result.bpm, 120.0), "tempo 120");
        check (result.timeSigNumerator == 6 && result.timeSigDenominator == 8, "time signature 6/8");

        int pianoKeys = -1, bassKeys = -1, drumHits = -1;
        double pianoLength = 0.0, bassLength = 0.0;
        juce::StringArray names;
        for (const auto& part : result.parts)
        {
            names.add (part.name);
            if (part.isDrums) drumHits = countKeys (part.notes);
            else if (! part.notes.empty() && part.notes[0].noteNumber == 36) { bassKeys = countKeys (part.notes); bassLength = part.notes[0].lengthInBeats; }
            else if (! part.notes.empty()) { pianoKeys = countKeys (part.notes); pianoLength = part.notes[0].lengthInBeats; }
        }
        check (pianoKeys == 8 && near (pianoLength, 0.5), "piano: 8 notes, each half a beat (velocity-0 key-ups understood)");
        check (bassKeys == 1 && near (bassLength, 4.0), "bass: one note, 4 beats long");
        check (drumHits == 16, "drums: 16 hats");
        check (names.contains ("Song") && names.contains ("Song 2") && names.contains ("Drums"),
               "parts named after the track, drums called Drums: " + names.joinIntoString (", "));
    }

    // ---- 3. Not a MIDI file / no notes -----------------------------------
    std::cout << "Files that can't be imported\n";
    {
        juce::MemoryBlock junk ("this is not a midi file at all", 30);
        const auto notMidi = readBytes (junk, "notes");
        check (notMidi.parts.empty() && notMidi.error.isNotEmpty(), "not a MIDI file: a message (\"" + notMidi.error + "\")");

        juce::MidiMessageSequence onlyTempo;
        onlyTempo.addEvent (juce::MidiMessage::tempoMetaEvent (500000), 0);
        juce::MidiFile empty;
        empty.setTicksPerQuarterNote (96);
        empty.addTrack (onlyTempo);
        juce::MemoryOutputStream out;
        empty.writeTo (out);
        const auto noNotes = readBytes (out.getMemoryBlock(), "empty");
        check (noNotes.parts.empty() && noNotes.error.contains ("no notes"), "no notes: a message (\"" + noNotes.error + "\")");

        check (MidiImport::canImport (juce::File ("C:\\x\\song.MID")) && MidiImport::canImport (juce::File ("C:\\x\\song.midi"))
                   && ! MidiImport::canImport (juce::File ("C:\\x\\song.mp3")),
               ".mid and .midi are recognised, .mp3 isn't");
    }

    std::cout << (failures == 0 ? "\nAll MIDI import checks passed\n" : "\nSome MIDI import checks FAILED\n");
    return failures == 0 ? 0 : 1;
}
