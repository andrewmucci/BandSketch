// MixCheckCheck - a small developer tool (not part of the app): checks "Check
// my mix" finds what it should, and nothing it shouldn't.
//
//   MixCheckCheck.exe                  (exits 1 if any check fails)
//   MixCheckCheck.exe song.mp3 ...     (prints the measurements of real files:
//                                       clipping, loudness, bass/middle/treble)

#include "../Source/MixCheck.h"
#include "../Source/Loudness.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>

namespace
{
    int failures = 0;
    constexpr double rate = 44100.0;
    const double twoPi = juce::MathConstants<double>::twoPi;

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
        if (! ok) ++failures;
    }

    // A few sine waves added up: { frequency, level }.
    juce::AudioBuffer<float> tones (double seconds, std::initializer_list<std::pair<double, float>> parts, int channels = 2)
    {
        juce::AudioBuffer<float> b (channels, (int) (rate * seconds));
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            double v = 0.0;
            for (auto [hz, level] : parts)
                v += level * std::sin (twoPi * hz * i / rate);
            for (int ch = 0; ch < channels; ++ch)
                b.setSample (ch, i, (float) v);
        }
        return b;
    }

    const MixCheck::Finding* find (const std::vector<MixCheck::Finding>& findings, const juce::String& titlePart)
    {
        for (const auto& f : findings)
            if (f.title.containsIgnoreCase (titlePart))
                return &f;
        return nullptr;
    }

    void printFindings (const std::vector<MixCheck::Finding>& findings)
    {
        for (const auto& f : findings)
            std::cout << "          [" << (f.kind == MixCheck::Finding::Kind::problem ? "problem" : f.kind == MixCheck::Finding::Kind::tip ? "tip" : "good")
                      << "] " << f.title << "\n";
    }

    int measureFiles (int argc, char* argv[])
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        for (int i = 1; i < argc; ++i)
        {
            const juce::File file (juce::String::fromUTF8 (argv[i]));
            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
            if (reader == nullptr) { std::cout << file.getFileName() << ": can't read\n"; continue; }
            juce::AudioBuffer<float> audio ((int) reader->numChannels, (int) reader->lengthInSamples);
            reader->read (&audio, 0, (int) reader->lengthInSamples, 0, true, true);

            const auto clipping = MixCheck::findClipping ({ "", &audio, 0, audio.getNumSamples() });
            const auto balance = MixCheck::measureBalance (audio, reader->sampleRate);
            std::cout << file.getFileName() << "\n"
                      << "  peak " << juce::Decibels::gainToDecibels (clipping.peak) << " dB, clipped in " << clipping.places << " places\n"
                      << "  loudness " << Loudness::measureLufs (audio, reader->sampleRate) << " LUFS\n"
                      << "  bass " << balance.lowDb << " dB, middle " << balance.midDb << " dB, treble " << balance.highDb << " dB"
                      << "  (bass - middle " << balance.lowDb - balance.midDb << ", treble - middle " << balance.highDb - balance.midDb << ")\n";
        }
        return 0;
    }
}

int main (int argc, char* argv[])
{
    if (argc > 1)
        return measureFiles (argc, argv);

    using Kind = MixCheck::Finding::Kind;

    // ---- Clipping ----------------------------------------------------------
    std::cout << "Clipping\n";
    {
        auto take = tones (10.0, { { 220.0, 0.3f } }, 1);
        for (int second : { 1, 3, 5, 7, 9 })              // 5 loud moments, each a few clipped samples
            for (int i = 0; i < 40; ++i)
                take.setSample (0, second * (int) rate + i * 3, i % 2 == 0 ? 1.0f : -1.0f);
        const auto all = MixCheck::findClipping ({ "Take 1", &take, 0, take.getNumSamples() });
        check (all.places == 5, "5 separate clipped moments found (got " + juce::String (all.places) + ")");
        check (all.positions.size() == 5 && all.positions[2] == 5 * (int) rate, "...and exactly where each one starts");
        const auto part = MixCheck::findClipping ({ "Take 1", &take, (juce::int64) (rate * 1.5), (juce::int64) (rate * 1.0) });
        check (part.places == 0, "a region that plays only a clean stretch: no clipping");
        const auto clean = tones (2.0, { { 220.0, 0.5f } }, 1);
        check (MixCheck::findClipping ({ "Take 2", &clean, 0, clean.getNumSamples() }).places == 0, "a clean recording: no clipping");
    }

    // ---- Bass / middle / treble --------------------------------------------
    std::cout << "Balance\n";
    {
        const auto bassHeavy = tones (4.0, { { 55.0, 0.6f }, { 440.0, 0.15f }, { 4000.0, 0.03f } });
        const auto even      = tones (4.0, { { 80.0, 0.25f }, { 300.0, 0.25f }, { 1000.0, 0.25f }, { 5000.0, 0.08f } });
        const auto noBass    = tones (4.0, { { 500.0, 0.3f }, { 1200.0, 0.2f }, { 5000.0, 0.05f } });
        const auto dull      = tones (4.0, { { 100.0, 0.2f }, { 400.0, 0.3f }, { 800.0, 0.2f } });

        const auto b1 = MixCheck::measureBalance (bassHeavy, rate);
        const auto b2 = MixCheck::measureBalance (even, rate);
        const auto b3 = MixCheck::measureBalance (noBass, rate);
        const auto b4 = MixCheck::measureBalance (dull, rate);
        check (b1.lowDb - b1.midDb > MixCheck::strongBassDb, "a booming 55 Hz bass counts as very strong (" + juce::String (b1.lowDb - b1.midDb, 1) + " dB)");
        check (b2.lowDb - b2.midDb < MixCheck::strongBassDb && b2.lowDb - b2.midDb > MixCheck::thinBassDb, "an even mix isn't flagged (" + juce::String (b2.lowDb - b2.midDb, 1) + " dB)");
        check (b3.lowDb - b3.midDb < MixCheck::thinBassDb, "no bass at all counts as thin (" + juce::String (b3.lowDb - b3.midDb, 1) + " dB)");
        check (b4.highDb - b4.midDb < MixCheck::darkTrebleDb, "no treble counts as dull (" + juce::String (b4.highDb - b4.midDb, 1) + " dB)");
        check (b2.highDb - b2.midDb > MixCheck::darkTrebleDb, "a mix with cymbals isn't dull (" + juce::String (b2.highDb - b2.midDb, 1) + " dB)");
    }

    // ---- The findings ------------------------------------------------------
    std::cout << "Findings\n";
    {
        MixCheck::Song empty;
        empty.tracks.push_back ({ 1, "Audio 1", true, false });
        const auto none = MixCheck::check (empty);
        check (none.size() == 1 && none[0].title.contains ("Nothing to check"), "an empty song: \"Nothing to check yet\"");

        // A song like "Up On The Housetop": a clipped harmony turned way down,
        // pitch correction with no key, a quiet mix.
        auto vocal = tones (10.0, { { 220.0, 0.3f } }, 1);
        for (int second : { 1, 2, 4, 6 })
            for (int i = 0; i < 20; ++i)
                vocal.setSample (0, second * (int) rate + i, 1.0f);
        const auto quietTake = tones (10.0, { { 330.0, 0.02f } }, 1);
        auto mix = tones (10.0, { { 60.0, 0.05f }, { 300.0, 0.05f }, { 3000.0, 0.01f } });

        MixCheck::Song song;
        song.sampleRate = rate;
        song.mix = &mix;
        MixCheck::Track lead { 1, "Vocals - Main", true, true, 0.6f };
        lead.pitchCorrection = 0.2f;
        lead.recordings.push_back ({ "Take 14", &quietTake, 0, quietTake.getNumSamples() });
        MixCheck::Track harmony { 2, "Vocals - Low", true, true, 0.03f };
        harmony.recordings.push_back ({ "Take 19", &vocal, 0, vocal.getNumSamples(), 77 });
        MixCheck::Track drums { 3, "Drums", false, true, 0.36f };
        MixCheck::Track keys { 4, "Keys", false, true, 0.01f };
        MixCheck::Track muted { 5, "Guitar", true, true, 0.5f };
        muted.muted = true;
        song.tracks = { lead, harmony, drums, keys, muted };

        const auto findings = MixCheck::check (song);
        printFindings (findings);
        const auto* tooLoud = find (findings, "Vocals - Low\" was recorded too loud");
        check (tooLoud != nullptr && tooLoud->kind == Kind::problem && tooLoud->trackId == 2, "the clipped harmony is a problem, on its track");
        check (tooLoud != nullptr && tooLoud->detail.contains ("Take 19") && tooLoud->detail.contains ("4 places")
                   && tooLoud->detail.contains ("as it is now"), "...naming the take, the 4 places, and that turning it down didn't fix it");
        check (find (findings, "Vocals - Low\" is turned almost") == nullptr, "...and isn't ALSO reported as turned down (one finding is enough)");
        check (find (findings, "recorded very quietly") != nullptr, "the very quiet lead take is a tip");
        const auto* key = find (findings, "Set your song's key");
        check (key != nullptr && key->aboutKey && key->detail.contains ("Vocals - Main"), "pitch correction without a key: \"Set your song's key\"");
        check (find (findings, "\"Keys\" is turned almost") != nullptr, "an instrument turned down to -40 dB is a tip");
        check (find (findings, "\"Guitar\" is muted") != nullptr, "a muted track with parts is a tip");
        check (find (findings, "quieter than songs on Spotify") != nullptr, "a quiet mix: suggest Make it louder");
        check (findings.front().kind == Kind::problem, "problems come first");
        check (find (findings, "Nothing to fix") == nullptr, "not \"Nothing to fix\" when there is");

        // Working through the list: things are ticked off as they're fixed.
        const auto isFixed = [&findings] (const juce::String& title, const MixCheck::Song& now)
        {
            const auto* finding = find (findings, title);
            return finding != nullptr && MixCheck::getStatus (*finding, now).fixed;
        };
        MixCheck::Song now = song;
        now.mix = nullptr;
        for (auto& t : now.tracks)
            t.recordings.clear(); // (the quick look has no audio)
        bool noneFixed = true;
        for (const auto& f : findings)
            noneFixed = noneFixed && ! MixCheck::getStatus (f, now).fixed;
        check (noneFixed, "nothing changed yet: nothing is ticked off");

        now.tracks[3].volume = 0.02f; // Keys: up a bit, but still very low
        check (! isFixed ("\"Keys\" is turned almost", now)
                   && MixCheck::getStatus (*find (findings, "\"Keys\" is turned almost"), now).detail.contains ("-34.0 dB"),
               "a fader moved, but still too low: not ticked off, and it shows the new level");
        now.tracks[3].muted = true;
        check (! isFixed ("\"Keys\" is turned almost", now), "muting it doesn't count as fixing it");
        now.tracks[3].muted = false;
        now.tracks[3].volume = 0.5f;
        now.tracks[4].muted = false;
        check (isFixed ("\"Keys\" is turned almost", now) && isFixed ("\"Guitar\" is muted", now), "turned up and unmuted: both ticked off");
        check (MixCheck::getStatus (*find (findings, "\"Keys\" is turned almost"), now).detail.contains ("now at -6.0 dB"), "...and it says where the fader is now");
        check (! isFixed ("Set your song's key", now), "the key isn't ticked off yet...");
        now.hasKey = true;
        check (isFixed ("Set your song's key", now), "...until the song has one");
        check (! isFixed ("was recorded too loud", now) && ! isFixed ("quieter than songs on Spotify", now),
               "recordings and loudness wait for another listen");

        // "It's on purpose": put away, and remembered on the next check.
        check (tooLoud != nullptr && tooLoud->moments.size() == 4 && tooLoud->moments[1].sample == 2 * (int) rate
                   && tooLoud->moments[1].regionId == 77, "\"Play it\" knows the region and the place of each distorted moment");
        MixCheck::Song put = song;
        put.tracks[3].onPurpose.add ("faderDown"); // Keys
        put.onPurpose.add ("quietMix");
        const auto again = MixCheck::check (put);
        const auto isAway = [&again] (const juce::String& title) { const auto* f = find (again, title); return f != nullptr && f->onPurpose; };
        check (isAway ("\"Keys\" is turned almost") && isAway ("quieter than songs on Spotify"), "on purpose: put away, for a track and for the whole song");
        check (! isAway ("\"Guitar\" is muted") && ! isAway ("was recorded too loud"), "...and nothing else is");
        check (MixCheck::getStatus (*find (findings, "\"Keys\" is turned almost"), put).onPurpose, "...straight away, without checking again");
        check (MixCheck::getTopicName (MixCheck::Finding::Topic::soloed).isEmpty(), "Solo can't be put away (it spoils the export)");

        std::swap (now.tracks[0], now.tracks[4]);
        now.tracks[0].muted = true; // Guitar, now first
        check (! isFixed ("\"Guitar\" is muted", now), "undone (and the tracks moved): back on the list, on the right track");
        now.tracks.erase (now.tracks.begin());
        check (isFixed ("\"Guitar\" is muted", now), "a deleted track's finding is ticked off");

        // The same song with a key, nothing muted, loud and clean.
        auto loudMix = tones (10.0, { { 80.0, 0.3f }, { 300.0, 0.3f }, { 1000.0, 0.25f }, { 5000.0, 0.08f } });
        song.mix = &loudMix;
        song.hasKey = true;
        song.tracks = { lead, drums };
        song.tracks[0].recordings[0] = { "Take 14", &mix, 0, 0 }; // (a recording whose level is fine)
        auto fine = tones (2.0, { { 220.0, 0.5f } }, 1);
        song.tracks[0].recordings[0] = { "Take 14", &fine, 0, fine.getNumSamples() };
        const auto good = MixCheck::check (song);
        printFindings (good);
        check (find (good, "Nothing to fix") != nullptr && good.front().kind == Kind::good, "a clean, loud, keyed song: \"Nothing to fix\" first");
        check (find (good, "Pitch Correction follows your key") != nullptr, "...and Pitch Correction follows the key");

        // Solo on: the rest is left out.
        song.tracks[1].soloed = true;
        const auto solo = MixCheck::check (song);
        check (find (solo, "Solo is on") != nullptr && find (solo, "Solo is on")->kind == Kind::problem, "solo on: a problem");
        const bool openWhileOn = ! MixCheck::getStatus (*find (solo, "Solo is on"), song).fixed;
        song.tracks[1].soloed = false;
        check (openWhileOn && MixCheck::getStatus (*find (solo, "Solo is on"), song).fixed, "...ticked off when it's turned off");

        // Over the top.
        auto hot = tones (4.0, { { 100.0, 0.9f }, { 500.0, 0.6f } });
        song.mix = &hot;
        song.tracks[1].soloed = false;
        check (find (MixCheck::check (song), "goes over the maximum") != nullptr, "a mix over 0 dB: a problem");
    }

    std::cout << (failures == 0 ? "\nAll mix checks passed\n" : "\nSome mix checks FAILED\n");
    return failures == 0 ? 0 : 1;
}
