// TakesCheck - a small developer tool (not part of the app): checks that recording
// over a region keeps the old audio as takes, lined up to the sample.
//
//   TakesCheck.exe     (prints each check; exits 1 if any fails)

#include "../Source/AudioRecorder.h"
#include "../Source/AudioTrack.h"
#include "../Source/ClipPreview.h"
#include "../Source/LayerRecording.h"
#include "../Source/RegionGroup.h"
#include "../Source/SongShape.h"
#include "../Source/Transport.h"
#include <iostream>

namespace
{
    constexpr double testRate = 48000.0, bpm = 120.0, spb = testRate * 60.0 / bpm; // 24000 samples per beat
    int failures = 0;

    void check (bool ok, const char* what)
    {
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
        if (! ok) ++failures;
    }

    // A mono clip whose every sample says where it is: value = (marker + index) / 1e7.
    std::shared_ptr<const AudioClip> makeClip (double beats, int marker)
    {
        juce::AudioBuffer<float> audio (1, (int) (beats * spb));
        for (int i = 0; i < audio.getNumSamples(); ++i)
            audio.setSample (0, i, (float) ((marker + i) / 1.0e7));
        return std::make_shared<const AudioClip> (std::move (audio), testRate);
    }

    float sampleAt (const AudioRegion& r, juce::int64 position) // what the region plays at `position`
    {
        return r.clip->audio.getSample (0, (int) (r.clipOffset + position));
    }

    float expected (int marker, juce::int64 index) { return (float) ((marker + index) / 1.0e7); }
}

int main()
{
    const auto a = makeClip (10.0, 0);        // the old take: beats 0-10
    AudioRegion old;
    old.name = "Take 1"; old.clip = a; old.startBeat = 0.0; old.length = a->getLength();

    std::cout << "Recording over the middle of a region:\n";
    {
        const auto b = makeClip (4.0, 5000000);
        AudioRegion rec; rec.clip = b; rec.startBeat = 2.0; rec.length = b->getLength();
        auto kept = AudioTrack::keepOverlapsAsTakes ({ old }, rec, bpm);
        check (kept.getNumTakes() == 2 && kept.currentTake == 1, "two takes, the new one playing");
        check (kept.clip == b && sampleAt (kept, 100) == expected (5000000, 100), "plays the new recording");
        kept.chooseTake (0);
        check (kept.clip == a && sampleAt (kept, 0) == expected (0, (juce::int64) (2 * spb)), "take 1 = the old audio from beat 2");
        check (kept.length == b->getLength(), "same length");
        kept.chooseTake (1);
        check (kept.clip == b && kept.clipOffset == 0, "back to the new take");

        // Trim 1 beat off the front (as splitting or trimming does): every take moves along.
        kept.clipOffset += (juce::int64) spb; kept.length -= (juce::int64) spb; kept.startBeat += 1.0;
        kept.chooseTake (0);
        check (sampleAt (kept, 0) == expected (0, (juce::int64) (3 * spb)), "after trimming, take 1 still lines up (beat 3)");

        // Placed on the track: the old region is split around it, and it plays.
        AudioTrack track;
        track.setRegions (AudioTrack::placeOnTop ({ old }, AudioTrack::keepOverlapsAsTakes ({ old }, rec, bpm), bpm));
        check (track.getRegions().size() == 3, "the old region is split around the new one (3 regions)");
        juce::AudioBuffer<float> out (2, 512); out.clear();
        track.addPlayback (out, 0, 512, 2.0, spb, testRate);
        check (std::abs (out.getSample (0, 10) - expected (5000000, 10)) < 1.0e-6f, "playback at beat 2 plays the new take");
    }

    std::cout << "The count-in is kept in front of a recording:\n";
    {
        // Like the app: blocks of 480 samples, 1000 samples of delay, a 4-beat count-in, then 2 loops of 4 beats.
        // Every sample of the "mic" says where it is.
        AudioRecorder recorder;
        recorder.prepare (testRate, 20);
        recorder.startRecording (1000);
        const auto countIn = (int) (4 * spb), total = countIn + (int) (8 * spb) + 1000;
        std::vector<float> block (480);
        for (int at = 0; at < total; at += 480)
        {
            for (int i = 0; i < 480; ++i)
                block[(size_t) i] = expected (0, at + i);
            recorder.recordSamples (block.data(), juce::jmin (480, total - at), juce::jlimit (0, 480, countIn - at));
        }
        recorder.finishRecording();
        const auto beats = [] (double b) { return (juce::int64) (b * spb); };
        check (recorder.getLeadInSamples() == countIn && recorder.getLengthInSamples() == beats (8), "the take's length leaves out the count-in");

        const auto clip = recorder.createClip();
        AudioRegion rec; rec.clip = clip; rec.startBeat = 4.0; rec.clipOffset = countIn; rec.length = beats (4);
        rec.takes = { { clip, 0 }, { clip, beats (4) } };
        check (sampleAt (rec, 0) == expected (1000, countIn), "it starts exactly on the beat, as before");
        rec.chooseTake (1);
        check (sampleAt (rec, 0) == expected (1000, countIn + beats (4)), "so does the second loop");
        check (clip->audio.getSample (0, 0) == expected (1000, 0), "the whole count-in is in front of it");

        // Record over beats 0-10 (which has nothing before its first sample), then drag the left edge out by 3 beats.
        AudioRegion single = rec; single.takes.clear(); single.currentTake = 0; single.clipOffset = countIn;
        for (const double start : { 4.0, 1.0 })
        {
            single.startBeat = start;
            auto kept = AudioTrack::keepOverlapsAsTakes ({ old }, single, bpm);
            const double out = juce::jmin (3.0, start);
            check (kept.getNumTakes() == 2 && sampleAt (kept, 0) == expected (1000, countIn), "recorded over a region: starts on the beat");
            kept.startBeat -= out; kept.clipOffset -= beats (out); kept.length += beats (out);
            check (sampleAt (kept, 0) == expected (1000, countIn - beats (out)), "dragged out: the count-in is there");
            kept.chooseTake (0);
            check (sampleAt (kept, 5) == expected (0, beats (start - out) + 5) && sampleAt (kept, beats (out)) == expected (0, beats (start)),
                   "and the older take still lines up");
            kept.chooseTake (1);
            check (sampleAt (kept, 0) == expected (1000, countIn - beats (out)) && kept.length == beats (4 + out), "and back again");
        }

        recorder.startRecording (1000);
        recorder.recordSamples (block.data(), 480, 480);
        recorder.finishRecording();
        check (recorder.createClip() == nullptr, "stopping during the count-in makes no region");
    }

    std::cout << "Keys played in the count-in:\n";
    {
        MidiRecorder recorder;
        const auto play = [&] (double beat, int key, double length) { recorder.addKey (beat, key, 100); recorder.addKey (beat + length, key, 0); };
        recorder.startRecording (8.0, 4.0);
        recorder.addKey (5.0, MidiNote::sustainPedal, 127); // pedal down in the count-in, up in the song
        play (6.0, 60, 0.5);                                // a pickup note
        play (7.95, 36, 0.02);                              // a hair early: meant for beat 1
        play (9.0, 38, 0.5);
        recorder.addKey (10.0, MidiNote::sustainPedal, 0);
        recorder.setCurrentBeat (12.0);
        recorder.finishRecording();
        auto region = recorder.createRegion();
        const auto startOf = [&region] (int key) { for (const auto& n : *region.notes) if (n.noteNumber == key) return region.getNoteStart (n); return -1.0; };
        check (region.startBeat == 8.0 && region.length == 4.0, "the region starts and ends where the recording did");
        check (startOf (36) == 8.0, "a hit a hair early lands on the first beat");
        check (startOf (38) == 9.0, "the rest keep their timing");
        check (startOf (MidiNote::sustainPedal) == 8.0, "a pedal held over the start still counts");
        region.moveLeftEdge (-4.0);
        check (region.startBeat == 4.0 && region.contentOffset == 0.0 && startOf (60) == 6.0 && startOf (38) == 9.0, "dragged out: the pickup note is back, in time");

        recorder.startRecording (8.0, 4.0);
        play (5.0, 60, 0.5);
        recorder.setCurrentBeat (10.0);
        recorder.finishRecording();
        check (recorder.createRegion().notes->empty(), "playing only in the count-in makes no region");
    }

    std::cout << "Building a beat in layers (a 4-beat loop at beat 8):\n";
    {
        constexpr int hat = 42, kick = 36, snare = 38;
        MidiRecorder recorder;
        const auto hit = [&] (double beat, int key) { recorder.addKey (beat, key, 100); recorder.addKey (beat + 0.1, key, 0); };
        const auto text = [] (const std::vector<MidiRegion>& regions) // e.g. "8-12: 42@8 36@9 "
        {
            juce::String s;
            for (const auto& r : regions)
            {
                s << r.startBeat << "-" << r.getEndBeat() << ": ";
                for (const auto& n : *r.notes)
                    if (n.startBeat >= r.contentOffset && n.startBeat < r.contentOffset + r.length)
                        s << n.noteNumber << "@" << juce::roundToInt (r.getNoteStart (n) * 100.0) / 100.0 << " ";
            }
            return s;
        };
        const auto same = [&] (const std::vector<MidiRegion>& regions, const char* wanted, const char* what)
        {
            const bool ok = text (regions) == juce::String (wanted);
            check (ok, what);
            if (! ok) std::cout << "        got  " << text (regions) << "\n        want " << wanted << "\n";
        };

        LayerRecording layers;
        layers.start ({}, 8.0, 4.0, "Take 1");
        recorder.startRecording (8.0, 4.0);
        hit (8.0, hat); hit (10.0, hat);        // first time round
        hit (11.95, kick); hit (13.0, kick);    // second (the first one a hair early)
        hit (17.0, snare);                      // third
        recorder.setCurrentBeat (18.0);
        const auto notes = [&] { return recorder.getNotes(); };
        same (layers.build (notes(), 10.0, 4.0), "8-12: 42@8 36@8 36@9 38@9 42@10 ", "all the layers together, on one loop");
        check (layers.getLayers (notes(), 10.0) == std::vector<int> { 0, 1, 2 }, "three passes, three layers");
        check (layers.getLayers (notes(), 3.98) == std::vector<int> { 0 }, "a note a hair early waits for its own pass (so you don't hear it twice)");
        same (layers.build (notes(), 10.0, 4.0, 0), "8-12: 42@8 42@10 ", "one layer on its own");
        check (layers.undo (notes(), 10.0), "undo while recording...");
        same (layers.build (notes(), 10.0, 4.0), "8-12: 42@8 36@8 36@9 42@10 ", "...takes off just the snare");
        hit (18.5, snare); recorder.setCurrentBeat (19.0);
        same (layers.build (notes(), 11.0, 4.0), "8-12: 42@8 36@8 36@9 42@10 38@10.5 ", "and you can play it again in the same pass");
        check (layers.undo (notes(), 11.0) && layers.undo (notes(), 11.0) && layers.undo (notes(), 11.0) && ! layers.undo (notes(), 11.0),
               "undo goes back one layer at a time");
        check (layers.build (notes(), 11.0, 4.0).empty(), "until the track is as it was");
        check (layers.redo(), "redo...");
        same (layers.build (notes(), 11.0, 4.0), "8-12: 42@8 42@10 ", "...puts a layer back");

        // A key still held isn't added yet; let go in the next pass, it stops at the loop's end.
        recorder.startRecording (8.0, 0.0);
        recorder.addKey (11.0, 60, 100);
        recorder.setCurrentBeat (12.5);
        check (recorder.getNotes (false).empty() && recorder.getNotes().size() == 1, "a key you're still holding waits");
        recorder.addKey (13.0, 60, 0);
        layers.start ({}, 8.0, 4.0, "Take 1");
        const auto held = layers.build (recorder.getNotes (false), 5.0, 0.0);
        check (held.size() == 1 && (*held[0].notes)[0].lengthInBeats == 1.0, "and never lasts past the end of the loop");

        // On top of an 8-beat region that starts before the loop and is quantized to 1/8 notes.
        MidiRegion there; there.name = "Beat"; there.startBeat = 6.0; there.length = 8.0; there.quantizeGrid = 0.5;
        there.notes = std::make_shared<const MidiNotes> (MidiNotes { { hat, 100, 0.0, 0.1 }, { hat, 100, 3.1, 0.1 }, { hat, 100, 7.0, 0.1 } });
        layers.start ({ there }, 8.0, 4.0, "Take 2");
        recorder.startRecording (8.0, 4.0);
        recorder.setCurrentBeat (9.0);
        same (layers.build (notes(), 1.0, 4.0), "6-14: 42@6 42@9 42@13 ", "playing nothing leaves the track alone");
        hit (10.05, kick); recorder.setCurrentBeat (11.0);
        const auto added = layers.build (notes(), 3.0, 4.0);
        same (added, "6-8: 42@6 12-14: 42@13 8-12: 42@9 36@10 ", "adds to what's there, keeps the rest, quantized the same");
        check (added.back().name == "Beat" && layers.addsToExisting(), "and keeps its name");

        // Playing it back: the count-in's extra notes stay silent, every layer sounds once.
        MidiTrack track; track.setRegions (added);
        juce::MidiBuffer out; int noteOns = 0;
        for (int block = 0; block < 400; ++block)
        {
            out.clear();
            track.addPlayback (out, 480, 8.0 + block * 480 / spb, spb);
            for (const auto m : out) noteOns += m.getMessage().isNoteOn() ? 1 : 0;
        }
        check (noteOns == 3, "each note plays once");
    }

    std::cout << "Recording that only partly overlaps (beats 8-12 over 0-10):\n";
    {
        const auto c = makeClip (4.0, 7000000);
        AudioRegion rec; rec.clip = c; rec.startBeat = 8.0; rec.length = c->getLength();
        auto kept = AudioTrack::keepOverlapsAsTakes ({ old }, rec, bpm);
        check (kept.getNumTakes() == 2, "two takes");
        kept.chooseTake (0);
        check (kept.clip != a && kept.clip->getLength() == c->getLength(), "take 1 is a new clip as long as the recording");
        check (sampleAt (kept, 5) == expected (0, (juce::int64) (8 * spb) + 5), "its first 2 beats are the old audio (beat 8)");
        check (sampleAt (kept, (juce::int64) (3 * spb)) == 0.0f, "then silence where the old region had ended");
    }

    std::cout << "Barely touching (half a beat) doesn't make a take:\n";
    {
        const auto d = makeClip (4.0, 9000000);
        AudioRegion rec; rec.clip = d; rec.startBeat = 9.5; rec.length = d->getLength();
        check (AudioTrack::keepOverlapsAsTakes ({ old }, rec, bpm).getNumTakes() == 1, "still an ordinary region");
    }

    std::cout << "Loop recording (3 passes of 2 beats) over the region:\n";
    {
        const auto e = makeClip (6.0, 3000000);
        const auto spacing = (juce::int64) (2 * spb);
        AudioRegion rec; rec.clip = e; rec.startBeat = 4.0; rec.length = spacing;
        for (int p = 0; p < 3; ++p) rec.takes.push_back ({ e, p * spacing });
        rec.chooseTake (2);
        auto kept = AudioTrack::keepOverlapsAsTakes ({ old }, rec, bpm);
        check (kept.getNumTakes() == 4 && kept.currentTake == 3, "4 takes (old + 3 passes), the last pass playing");
        check (sampleAt (kept, 0) == expected (3000000, 2 * spacing), "plays pass 3");
        kept.chooseTake (1);
        check (sampleAt (kept, 0) == expected (3000000, 0), "take 2 = pass 1");
        kept.chooseTake (0);
        check (kept.clip == a && sampleAt (kept, 0) == expected (0, (juce::int64) (4 * spb)), "take 1 = the old audio from beat 4");
    }

    std::cout << "Recording over a region that already has takes keeps them all:\n";
    {
        const auto b = makeClip (4.0, 5000000);
        AudioRegion rec; rec.clip = b; rec.startBeat = 2.0; rec.length = b->getLength();
        const auto first = AudioTrack::keepOverlapsAsTakes ({ old }, rec, bpm); // 2 takes, beats 2-6
        const auto f = makeClip (4.0, 8000000);
        AudioRegion again; again.clip = f; again.startBeat = 2.0; again.length = f->getLength();
        auto kept = AudioTrack::keepOverlapsAsTakes ({ first }, again, bpm);
        check (kept.getNumTakes() == 3 && kept.currentTake == 2, "3 takes");
        kept.chooseTake (0);
        check (sampleAt (kept, 0) == expected (0, (juce::int64) (2 * spb)), "take 1 = the original");
        kept.chooseTake (1);
        check (sampleAt (kept, 0) == expected (5000000, 0), "take 2 = the second recording");
    }

    std::cout << "A 44.1 kHz take played on 48 kHz speakers keeps its timing and pitch:\n";
    {
        // The take: a click on every beat (120 BPM = 22050 samples at 44.1 kHz),
        // plus a quiet 441 Hz tone. It starts at beat 1, from 1 beat into the clip.
        constexpr double takeRate = 44100.0, takeSpb = takeRate * 60.0 / bpm;
        juce::AudioBuffer<float> audio (1, (int) (9 * takeSpb));
        for (int i = 0; i < audio.getNumSamples(); ++i)
            audio.setSample (0, i, (i % (int) takeSpb == 0 ? 1.0f : 0.0f)
                                    + 0.01f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 441.0 * i / takeRate));
        auto clip = std::make_shared<const AudioClip> (std::move (audio), takeRate);

        AudioRegion region; region.clip = clip; region.startBeat = 1.0;
        region.clipOffset = (juce::int64) takeSpb; region.length = (juce::int64) (7 * takeSpb);
        AudioTrack track;
        track.setRegions ({ region });

        // Play beats 0-10 at 48 kHz in odd-sized blocks (like a real audio device).
        juce::AudioBuffer<float> out (2, (int) (10 * spb)); out.clear();
        for (int pos = 0; pos < out.getNumSamples(); pos += 441)
        {
            const int n = juce::jmin (441, out.getNumSamples() - pos);
            track.addPlayback (out, pos, n, pos / spb, spb, testRate);
        }

        // Each click should land on its beat (beats 1-7 at 48 kHz = 24000 samples apart).
        bool onTheBeat = true;
        for (int beat = 1; beat <= 7; ++beat)
        {
            const int expectedAt = (int) (beat * spb);
            int loudest = expectedAt - 50;
            for (int i = expectedAt - 50; i <= expectedAt + 50; ++i)
                if (out.getSample (0, i) > out.getSample (0, loudest)) loudest = i;
            if (std::abs (loudest - expectedAt) > 1 || out.getSample (0, loudest) < 0.8f)
            {
                onTheBeat = false;
                std::cout << "        beat " << beat << ": click at " << loudest << ", expected " << expectedAt << "\n";
            }
        }
        check (onTheBeat, "every click is on its beat");

        // Pitch: count the tone's upward zero crossings over beats 2-3 (1 second at 120 BPM),
        // skipping the clicks: 441 Hz should stay 441 Hz.
        int crossings = 0;
        for (int i = (int) (2 * spb) + 100; i < (int) (4 * spb) - 100; ++i)
            if (std::abs (i - (int) (3 * spb)) > 100 && out.getSample (0, i - 1) < 0.0f && out.getSample (0, i) >= 0.0f)
                ++crossings;
        check (crossings >= 430 && crossings <= 442, "the tone stays at 441 Hz (same pitch)");
        check (out.getSample (0, (int) (0.5 * spb)) == 0.0f && out.getSample (0, (int) (9 * spb)) == 0.0f,
               "silent before beat 1 and after the region ends (beat 8)");
    }

    std::cout << "Pitch correction: the track plays the corrected copy, on time:\n";
    {
        // A steady 452 Hz tone (sung a bit sharp of A4 = 440 Hz) from beat 1 to 5.
        juce::AudioBuffer<float> audio (1, (int) (6 * spb));
        audio.clear();
        for (int i = (int) spb; i < (int) (5 * spb); ++i)
            audio.setSample (0, i, 0.3f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 452.0 * i / testRate));
        auto clip = std::make_shared<const AudioClip> (std::move (audio), testRate);

        AudioRegion region; region.clip = clip; region.length = clip->getLength();
        AudioTrack track;
        track.setRegions ({ region });

        const auto playAndCount = [&] (int& firstSoundAt)
        {
            juce::AudioBuffer<float> out (2, (int) (6 * spb)); out.clear();
            for (int pos = 0; pos < out.getNumSamples(); pos += 441)
                track.addPlayback (out, pos, juce::jmin (441, out.getNumSamples() - pos), pos / spb, spb, testRate);
            firstSoundAt = -1;
            for (int i = 0; i < out.getNumSamples() && firstSoundAt < 0; ++i)
                if (std::abs (out.getSample (0, i)) > 0.01f) firstSoundAt = i;
            int crossings = 0; // over beats 2-4 (one second at 120 BPM)
            for (int i = (int) (2 * spb); i < (int) (4 * spb); ++i)
                if (out.getSample (0, i - 1) < 0.0f && out.getSample (0, i) >= 0.0f)
                    ++crossings;
            return crossings;
        };

        int startOff = 0, startOn = 0, startAgain = 0;
        const int off = playAndCount (startOff);
        track.pitchCorrection = 1.0f;
        check (track.findClipNeedingCorrection() == clip, "turning it on: the recording needs correcting");
        track.correctEverythingNow();
        check (track.findClipNeedingCorrection() == nullptr, "after correcting: nothing left to do");
        const int on = playAndCount (startOn);
        track.pitchCorrection = 0.0f;
        track.forgetUnusedCorrections();
        const int again = playAndCount (startAgain);

        std::cout << "        off: " << off << " Hz, on: " << on << " Hz, off again: " << again << " Hz\n";
        check (std::abs (off - 452) <= 1, "off: plays the recording as it was (452 Hz)");
        check (std::abs (on - 440) <= 1, "on: plays it corrected to A (440 Hz)");
        check (std::abs (again - 452) <= 1, "off again: back to the recording");
        check (startOn == startOff && startAgain == startOff, "the sound starts at the same sample every time");

        // Changing the key (or "Limit to key") means correcting again.
        track.pitchCorrection = 1.0f;
        track.correctEverythingNow();
        const bool readyBefore = track.findClipNeedingCorrection() == nullptr;
        track.pitchKey = 9; // A major
        const bool needsAgain = track.findClipNeedingCorrection() == clip;
        track.correctEverythingNow();
        int startInKey = 0;
        const int inKey = playAndCount (startInKey);
        check (readyBefore && needsAgain, "a new key: the recording is corrected again");
        std::cout << "        in A major: " << inKey << " Hz\n";
        check (std::abs (inKey - 440) <= 1, "in A major it still lands on A");
    }

    std::cout << "The song strip:\n";
    {
        // At 120 bpm: 8 beats (4 s) of recording, quiet and then loud, starting at beat 4,
        // and a chord in a part from beat 16 to 20.
        juce::AudioBuffer<float> audio (1, 44100 * 4);
        for (int i = 0; i < audio.getNumSamples(); ++i)
            audio.setSample (0, i, i < 88200 ? 0.1f : 0.4f);
        std::vector<SongShape::Track> song (2);
        AudioRegion recording;
        recording.clip = std::make_shared<const AudioClip> (std::move (audio), 44100.0);
        recording.startBeat = 4.0;
        recording.length = recording.clip->getLength();
        song[0].recordings = { recording };
        MidiRegion part;
        part.startBeat = 16.0;
        part.length = 4.0;
        part.notes = std::make_shared<const MidiNotes> (MidiNotes { { 60, 127, 0.0, 4.0 } });
        song[1].notes = { part };

        check (std::abs (SongShape::getEndBeat (song, 120.0) - 20.0) < 0.001, "ends where the last part ends");
        const auto shape = SongShape::compute (song, 20.0, 120.0, 40); // (2 slices a beat)
        check (shape.size() == 40 && shape[4] == 0.0f && shape[26] == 0.0f, "nothing where nothing plays");
        check (std::abs (shape[20] - 1.0f) < 0.02f && std::abs (shape[12] - std::pow (0.25f, 1.4f)) < 0.02f, "loud and quiet parts are in the right place");
        check (std::abs (shape[36] - std::pow (0.75f, 1.4f)) < 0.02f, "notes show up too");

        const auto before = SongShape::getFingerprint (song, 20.0, 120.0, 40);
        check (before == SongShape::getFingerprint (song, 20.0, 120.0, 40), "not worked out again when nothing changed");
        song[0].muted = true;
        const auto muted = SongShape::compute (song, 20.0, 120.0, 40);
        check (muted[20] == 0.0f && muted[36] == 1.0f && before != SongShape::getFingerprint (song, 20.0, 120.0, 40), "muted tracks are left out");
        check (SongShape::compute ({}, 16.0, 120.0, 10) == std::vector<float> (10, 0.0f), "an empty song is flat");

        // How long does a big song take? (It's redone while you drag a fader.)
        song.clear();
        for (int i = 0; i < 32; ++i)
        {
            SongShape::Track track;
            AudioRegion region;
            juce::AudioBuffer<float> five (1, 44100 * 300);
            five.clear();
            region.clip = std::make_shared<const AudioClip> (std::move (five), 44100.0);
            region.length = region.clip->getLength();
            track.recordings = { region };
            song.push_back (track);
        }
        const auto start = juce::Time::getMillisecondCounterHiRes();
        SongShape::compute (song, 600.0, 120.0, 600);
        const double ms = juce::Time::getMillisecondCounterHiRes() - start;
        check (ms < 50.0, ("quick: 32 five-minute tracks in " + juce::String (ms, 1) + " ms").toRawUTF8());
    }

    std::cout << "The arrow keys:\n";
    {
        Transport t; // (4/4, 120 bpm)
        check (t.getNextBar (0.0) == 4.0 && t.getNextBar (5.0) == 8.0, "right: the start of the next bar");
        check (t.getPreviousBar (6.0, false) == 4.0 && t.getPreviousBar (4.0, false) == 0.0, "left: the start of this bar, then the one before");
        check (t.getPreviousBar (8.5, true) == 4.0 && t.getPreviousBar (10.5, true) == 8.0, "left while playing: just past a bar line goes back a whole bar");
        check (t.getPreviousBar (0.0, false) == 0.0, "never before the start");
        t.timeSigNumerator = 6; t.timeSigDenominator = 8;
        check (t.getNextBar (0.0) == 3.0, "and in 6/8");
    }

    std::cout << "Sliding several regions at once:\n";
    {
        using namespace RegionGroup;
        check (getShift (7.8, 0.0, 1.0) == 8.0 && getShift (7.8, 0.0, 0.0) == 7.8, "it moves by whole grid steps (or freely, with Alt)");
        check (getShift (-9.0, 5.3, 1.0) == -5.0 && getShift (-9.0, 5.3, 0.0) == -5.3, "it stops at the start of the song");

        AudioRegion first, b, c;
        for (auto* region : { &first, &b, &c }) { region->clip = makeClip (4.0, 0); region->length = (juce::int64) (4 * spb); }
        first.startBeat = 0.0; b.startBeat = 4.03; c.startBeat = 20.0;
        const auto place = [] (const auto& regions, const auto& region) { return AudioTrack::placeOnTop (regions, region, bpm); };

        auto moved = settle (slide (std::vector<AudioRegion> { first, b, c }, { first.id, b.id, c.id }, 8.0), { first.id, b.id, c.id }, place);
        check (moved.size() == 3 && moved[0].startBeat == 8.0 && std::abs (moved[1].startBeat - 12.03) < 1e-9 && moved[2].startBeat == 28.0,
               "everything: each region keeps its own timing");

        // first and b slide onto c: c is trimmed, first and b aren't touched (even where they overlap a hair).
        b.startBeat = 3.9999;
        moved = settle (slide (std::vector<AudioRegion> { first, b, c }, { first.id, b.id }, 14.0), { first.id, b.id }, place);
        bool whole = true;
        double cStart = 0.0;
        for (const auto& region : moved)
            if (region.id == first.id || region.id == b.id) whole = whole && region.length == (juce::int64) (4 * spb);
            else                                        cStart = region.startBeat;
        check (moved.size() == 3 && whole && std::abs (cStart - 21.9999) < 1e-3, "some of them: what they land on is trimmed, never each other");

        MidiRegion m, n;
        m.startBeat = 0.0; n.startBeat = 4.0;
        const auto notes = settle (slide (std::vector<MidiRegion> { m, n }, { m.id, n.id }, 8.0), { m.id, n.id },
                                   [] (const auto& regions, const auto& region) { return MidiTrack::placeOnTop (regions, region); });
        check (notes.size() == 2 && notes[0].startBeat == 8.0 && notes[1].startBeat == 12.0, "instrument regions too");

        // The volume curve comes along.
        const AutomationPoints points { { 2.0, 1.0f }, { 5.0, 0.5f }, { 30.0, 0.2f } };
        auto curve = slideAutomation (points, { { 0.0, 4.0, true }, { 4.0, 8.0, true } }, 8.0);
        check (curve.size() == 3 && curve[0].beat == 10.0 && curve[1].beat == 13.0 && curve[2].beat == 38.0, "every volume point moves with the song");
        curve = slideAutomation (points, { { 0.0, 4.0, false }, { 4.0, 8.0, true } }, 8.0);
        check (curve.size() == 3 && curve[0].beat == 2.0 && curve[1].beat == 13.0 && curve[2].beat == 38.0, "only part of it: points stay with their region");
        curve = slideAutomation (points, { { 4.0, 8.0, true } }, -4.0);
        check (curve.size() == 3 && curve[0].beat == 0.0 && std::abs (curve[0].value - AutomationCurve::valueAt (points, 4.0)) < 1e-6 && curve[1].beat == 1.0,
               "sliding back to the start keeps the level it starts at");
        check (slideAutomation (points, { { 0.0, 8.0, false } }, 8.0)[0].beat == 2.0, "a track that isn't moving keeps its curve");

        // Cutting, then sliding the second half.
        first.startBeat = 0.0; first.clipOffset = 0; first.fadeIn = 100; first.fadeOut = 200;
        const auto right = cut (first, 1.5, spb);
        check (right && first.length == 36000 && right->clipOffset == 36000 && right->length == 60000 && right->startBeat == 1.5
                && first.fadeIn == 100 && first.fadeOut == 0 && right->fadeIn == 0 && right->fadeOut == 200, "a cut loses nothing, and the fades stay at the ends");
        check (! cut (first, 1.5, spb) && ! cut (m, 0.0) && ! cut (m, 4.0), "no cut at a region's very edge");
        const auto rest = cut (m, 1.0);
        check (rest && m.length == 1.0 && rest->startBeat == 1.0 && rest->contentOffset == 1.0 && rest->length == 3.0, "instrument regions cut the same way");
    }

    std::cout << "Stretching an instrument region to the left:\n";
    {
        MidiRegion region;
        region.startBeat = 8.0; region.length = 8.0; region.contentOffset = 1.0;
        region.notes = std::make_shared<const MidiNotes> (MidiNotes { { 36, 100, 1.0, 0.25 }, { 38, 100, 3.0, 0.25 } });
        const auto original = region;
        const auto sameNotes = [&]
        {
            for (size_t i = 0; i < region.notes->size(); ++i)
                if (std::abs (region.getNoteStart ((*region.notes)[i]) - original.getNoteStart ((*original.notes)[i])) > 1e-9)
                    return false;
            return region.notes->size() == original.notes->size();
        };
        check (region.getFurthestLeft() == 8.0, "all the way to the start of the song");
        region.moveLeftEdge (-8.0);
        check (region.startBeat == 0.0 && region.length == 16.0 && region.contentOffset == 0.0 && sameNotes(), "empty space in front, and every note stays put");
        region.moveLeftEdge (8.0);
        check (region.startBeat == 8.0 && region.length == 8.0 && sameNotes(), "and back again");
        check (original.notes->front().startBeat == 1.0, "the original (for undo, and copies) isn't changed");
        region = original; region.numTakes = 2; region.takeSpacing = 8.0;
        check (region.getFurthestLeft() == 1.0, "with several takes: only as far as the recording goes");
    }

    std::cout << "Playing one moment of a recording by itself:\n";
    {
        ClipPreview preview;
        juce::AudioBuffer<float> audio (1, 44100 * 3), output (2, 480);
        audio.clear();
        for (int i = 44100; i < 88200; ++i)
            audio.setSample (0, i, 1.0f); // loud for the middle second
        preview.play (std::make_shared<const AudioClip> (std::move (audio), 44100.0), 44100, 66150); // half a second of it
        int played = 0;
        float loudest = 0.0f;
        for (int block = 0; block < 200; ++block) // (2 seconds)
        {
            output.clear();
            preview.addTo (output, 0, 480, testRate);
            loudest = juce::jmax (loudest, output.getMagnitude (0, 480));
            for (int i = 0; i < 480; ++i)
                played += output.getSample (1, i) > 0.0f ? 1 : 0;
        }
        check (std::abs (played - 24000) < 10, "plays exactly the part asked for, at its own speed");
        check (std::abs (loudest - ClipPreview::level) < 0.001f, "at half level, so the loudest moments don't blast");
        check (! preview.isPlaying(), "then stops by itself");
    }

    std::cout << "Every track in use, with every Smart Control turned up:\n";
    {
        // The worst case: recordings at another rate (converted as they play), all effects on.
        constexpr int blockSize = 480; // 10 ms
        constexpr int numBlocks = 1000;
        juce::AudioBuffer<float> audio (1, 44100 * 12);
        for (int i = 0; i < audio.getNumSamples(); ++i)
            audio.setSample (0, i, 0.2f * (float) std::sin (i * 0.03));
        const auto clip = std::make_shared<const AudioClip> (std::move (audio), 44100.0);

        auto list = std::make_unique<AudioTrackList>(); // (too big for the stack)
        for (int t = 0; t < AudioTrackList::maxTracks; ++t)
        {
            auto& track = (*list)[t];
            AudioRegion region;
            region.clip = clip;
            region.length = clip->getLength();
            track.setRegions ({ region });
            track.effects.prepare (testRate, 4096);
            for (int knob = 0; knob < TrackEffects::numKnobs; ++knob)
                track.effects.setKnob (knob, 0.8f);
        }
        list->count = AudioTrackList::maxTracks;

        juce::AudioBuffer<float> buffer (2, blockSize);
        double total = 0.0, worst = 0.0;
        int slowBlocks = 0, worstBlock = 0;
        bool allPlayed = true;
        for (int block = 0; block < numBlocks; ++block)
        {
            const double start = juce::Time::getMillisecondCounterHiRes();
            for (int t = 0; t < list->size(); ++t)
            {
                buffer.clear();
                (*list)[t].addPlayback (buffer, 0, blockSize, block * blockSize / spb, spb, testRate);
                (*list)[t].effects.process (buffer, blockSize, spb);
                if (block == numBlocks / 2)
                    allPlayed = allPlayed && buffer.getMagnitude (0, blockSize) > 0.001f;
            }
            const double ms = juce::Time::getMillisecondCounterHiRes() - start;
            total += ms;
            if (ms > 5.0)
                ++slowBlocks;
            if (ms > worst)
            {
                worst = ms;
                worstBlock = block;
            }
        }
        const double average = total / numBlocks;
        std::cout << "        " << list->size() << " tracks: each 10 ms of sound takes " << average
                  << " ms to make (slowest " << worst << " ms, block " << worstBlock
                  << "; " << slowBlocks << " of " << numBlocks << " took over 5 ms)\n";
        check (allPlayed, "every track plays");
        // (Only judged on our own computers: GitHub's build machines vary too much in speed.)
        if (juce::SystemStats::getEnvironmentVariable ("GITHUB_ACTIONS", {}).isEmpty())
            check (average < 5.0, "takes less than half the time available");
    }

    std::cout << (failures == 0 ? "All checks passed.\n" : "Some checks FAILED.\n");
    return failures == 0 ? 0 : 1;
}
