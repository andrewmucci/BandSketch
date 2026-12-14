// TakesCheck - a small developer tool (not part of the app): checks that recording
// over a region keeps the old audio as takes, lined up to the sample.
//
//   TakesCheck.exe     (prints each check; exits 1 if any fails)

#include "../Source/AudioTrack.h"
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
        track.addPlayback (out, 0, 512, 2.0, spb);
        check (std::abs (out.getSample (0, 10) - expected (5000000, 10)) < 1.0e-6f, "playback at beat 2 plays the new take");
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

    std::cout << (failures == 0 ? "All checks passed.\n" : "Some checks FAILED.\n");
    return failures == 0 ? 0 : 1;
}
