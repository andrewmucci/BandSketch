#include "MixCheck.h"
#include "Loudness.h"
#include <algorithm>

namespace
{
    using Finding = MixCheck::Finding;
    using Kind = Finding::Kind;

    juce::String quoted (const juce::String& name) { return "\"" + name + "\""; }

    juce::String db (double value)
    {
        return (value > 0.0 ? "+" : "") + juce::String (value, 1) + " dB";
    }

    juce::String nameList (const juce::StringArray& names)
    {
        if (names.size() <= 1)
            return names.joinIntoString ({});
        return names.joinIntoString (", ", 0, names.size() - 1) + " and " + names[names.size() - 1];
    }

    double getFaderDb (const MixCheck::Track& track) { return juce::Decibels::gainToDecibels (track.volume, -100.0f); }

    bool isFaderDown (const MixCheck::Track& track)
    {
        return track.hasParts && ! track.muted && ! track.hasVolumeAutomation && getFaderDb (track) < MixCheck::quietFaderDb;
    }

    juce::String faderDownDetail (const MixCheck::Track& track)
    {
        const auto level = getFaderDb (track) <= -100.0 ? juce::String ("all the way down") : "at " + db (getFaderDb (track));
        return "Its fader is " + level + ", so it's very hard to hear. If that's not on purpose, turn it up.";
    }

    const MixCheck::Track* findTrack (const MixCheck::Song& song, int id)
    {
        for (const auto& track : song.tracks)
            if (track.id == id)
                return &track;
        return nullptr;
    }

    // Did you say this one is fine?
    bool isOnPurpose (const Finding& finding, const MixCheck::Song& song)
    {
        const auto name = MixCheck::getTopicName (finding.topic);
        if (name.isEmpty())
            return false;
        if (finding.trackId == -1)
            return song.onPurpose.contains (name);
        const auto* track = findTrack (song, finding.trackId);
        return track != nullptr && track->onPurpose.contains (name);
    }

    // Tracks whose Pitch Correction follows the song's key (once it has one).
    juce::StringArray getTracksFollowingKey (const MixCheck::Song& song)
    {
        juce::StringArray names;
        for (const auto& track : song.tracks)
            if (track.isRecorded && track.hasParts && track.pitchCorrection > 0.01f && track.limitToKey)
                names.add (quoted (track.name));
        return names;
    }
}

MixCheck::Clipping MixCheck::findClipping (const Recording& recording)
{
    Clipping result;
    if (recording.audio == nullptr)
        return result;

    const auto& audio = *recording.audio;
    const auto start = juce::jlimit ((juce::int64) 0, (juce::int64) audio.getNumSamples(), recording.start);
    const auto end = juce::jlimit (start, (juce::int64) audio.getNumSamples(), recording.start + recording.length);

    // Clipped samples close together are one "place" (one loud word or strum).
    constexpr juce::int64 sameplace = 4096; // about a tenth of a second
    juce::int64 lastClip = -sameplace - 1;
    for (auto i = start; i < end; ++i)
    {
        float loudest = 0.0f;
        for (int ch = 0; ch < audio.getNumChannels(); ++ch)
            loudest = juce::jmax (loudest, std::abs (audio.getSample (ch, (int) i)));
        result.peak = juce::jmax (result.peak, loudest);
        if (loudest >= clippedLevel)
        {
            if (i - lastClip > sameplace)
            {
                ++result.places;
                result.positions.push_back (i);
            }
            lastClip = i;
        }
    }
    return result;
}

MixCheck::Balance MixCheck::measureBalance (const juce::AudioBuffer<float>& mix, double sampleRate)
{
    // Three bands, each through two filters for a cleaner split:
    //   bass    below 150 Hz   (kick, 808, bass guitar)
    //   middle  150 - 2500 Hz  (voices, guitars, piano: the body of the song)
    //   treble  above 2500 Hz  (cymbals, the "air" and clarity of a voice)
    struct Band
    {
        juce::IIRFilter a, b, c, d;
        double sum = 0.0;
    };
    Band low, mid, high;
    low.a.setCoefficients (juce::IIRCoefficients::makeLowPass (sampleRate, 150.0));
    low.b.setCoefficients (juce::IIRCoefficients::makeLowPass (sampleRate, 150.0));
    mid.a.setCoefficients (juce::IIRCoefficients::makeHighPass (sampleRate, 150.0));
    mid.b.setCoefficients (juce::IIRCoefficients::makeHighPass (sampleRate, 150.0));
    mid.c.setCoefficients (juce::IIRCoefficients::makeLowPass (sampleRate, 2500.0));
    mid.d.setCoefficients (juce::IIRCoefficients::makeLowPass (sampleRate, 2500.0));
    high.a.setCoefficients (juce::IIRCoefficients::makeHighPass (sampleRate, 2500.0));
    high.b.setCoefficients (juce::IIRCoefficients::makeHighPass (sampleRate, 2500.0));

    // Mono (left + right), a block at a time; silent blocks (gaps, the ring-out) don't count.
    constexpr int blockSize = 2048;
    std::vector<float> mono (blockSize), work (blockSize);
    juce::int64 counted = 0;
    const int channels = juce::jmin (2, mix.getNumChannels());
    if (channels == 0)
        return {};

    for (int start = 0; start < mix.getNumSamples(); start += blockSize)
    {
        const int n = juce::jmin (blockSize, mix.getNumSamples() - start);
        float loudest = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            float v = 0.0f;
            for (int ch = 0; ch < channels; ++ch)
                v += mix.getSample (ch, start + i);
            mono[(size_t) i] = v / (float) channels;
            loudest = juce::jmax (loudest, std::abs (mono[(size_t) i]));
        }

        const bool counts = loudest > 0.001f; // (-60 dB)
        const auto run = [&] (Band& band, std::initializer_list<juce::IIRFilter*> filters)
        {
            std::copy (mono.begin(), mono.begin() + n, work.begin());
            for (auto* filter : filters)
                filter->processSamples (work.data(), n);
            if (counts)
                for (int i = 0; i < n; ++i)
                    band.sum += (double) work[(size_t) i] * work[(size_t) i];
        };
        run (low, { &low.a, &low.b });
        run (mid, { &mid.a, &mid.b, &mid.c, &mid.d });
        run (high, { &high.a, &high.b });
        if (counts)
            counted += n;
    }

    Balance balance;
    if (counted == 0)
        return balance;
    const auto toDb = [counted] (double sum) { return juce::Decibels::gainToDecibels (std::sqrt (sum / (double) counted), -100.0); };
    balance.lowDb = toDb (low.sum);
    balance.midDb = toDb (mid.sum);
    balance.highDb = toDb (high.sum);
    return balance;
}

std::vector<MixCheck::Finding> MixCheck::check (const Song& song)
{
    std::vector<Finding> findings;
    const auto add = [&findings] (Kind kind, const juce::String& title, const juce::String& detail, int trackId = -1,
                                 Finding::Topic topic = Finding::Topic::other)
    {
        Finding finding { kind, title, detail, trackId };
        finding.topic = topic;
        findings.push_back (finding);
    };

    const bool anyParts = std::any_of (song.tracks.begin(), song.tracks.end(), [] (const Track& t) { return t.hasParts; });
    if (! anyParts)
    {
        add (Kind::tip, "Nothing to check yet", "Record something or add some drums, then check your mix.");
        return findings;
    }

    // ---- Solo and mute: what's left out of the export ----
    juce::StringArray soloed;
    for (const auto& track : song.tracks)
        if (track.soloed)
            soloed.add (quoted (track.name));
    if (! soloed.isEmpty())
        add (Kind::problem, "Solo is on",
             "Only " + nameList (soloed) + (soloed.size() == 1 ? " is" : " are") + " heard, so the rest of your song is left out of the "
             "export. Click S again to turn Solo off.", -1, Finding::Topic::soloed);

    for (const auto& track : song.tracks)
        if (track.muted && track.hasParts && soloed.isEmpty())
            add (Kind::tip, quoted (track.name) + " is muted",
                 "It won't be in your export. If that's not on purpose, unmute it.", track.id, Finding::Topic::muted);

    // ---- Each recording: too loud (clipped) or very quiet ----
    for (const auto& track : song.tracks)
    {
        if (! track.isRecorded || ! track.hasParts)
            continue;

        int places = 0;
        float peak = 0.0f;
        juce::String worstTake;
        int worstPlaces = 0;
        std::vector<Moment> moments;
        for (const auto& recording : track.recordings)
        {
            const auto clipping = findClipping (recording);
            places += clipping.places;
            for (const auto position : clipping.positions)
                moments.push_back ({ recording.regionId, position });
            peak = juce::jmax (peak, clipping.peak);
            if (clipping.places > worstPlaces)
            {
                worstPlaces = clipping.places;
                worstTake = recording.name;
            }
        }

        const bool faderLow = isFaderDown (track);

        if (places >= clippedPlacesForProblem)
        {
            auto detail = quoted (worstTake) + " hits the top in " + juce::String (places) + " places, so those moments are distorted (flattened). ";
            detail << (faderLow ? "Turning the track down, as it is now, makes it quieter but keeps the distortion. "
                                : "Turning the track down won't remove it. ");
            detail << "To fix it, record it again with the gain knob on your audio interface or mic turned down, "
                      "so your loudest part reaches about three quarters of the meter.";
            add (Kind::problem, quoted (track.name) + " was recorded too loud", detail, track.id, Finding::Topic::clipped);
            findings.back().moments = moments;
        }
        else if (places > 0)
        {
            add (Kind::tip, quoted (track.name) + " touched the top " + (places == 1 ? juce::String ("once") : juce::String (places) + " times"),
                 "A short moment may sound crunchy. Have a listen; next time, turn the input gain down a little before recording.", track.id, Finding::Topic::clipped);
            findings.back().moments = moments;
        }
        else if (peak > 0.0f && juce::Decibels::gainToDecibels (peak) < quietRecordingDb)
        {
            add (Kind::tip, quoted (track.name) + " was recorded very quietly",
                 "Its loudest moment is only " + db (juce::Decibels::gainToDecibels (peak)) + ". Turning it up also turns up hiss and "
                 "room noise. Next time, turn the input gain up until your loudest part reaches about three quarters of the meter.", track.id, Finding::Topic::recordedQuietly);
        }

        if (faderLow && places < clippedPlacesForProblem)
            add (Kind::tip, quoted (track.name) + " is turned almost all the way down",
                 faderDownDetail (track), track.id, Finding::Topic::faderDown);
    }

    // Instrument tracks turned almost all the way down.
    for (const auto& track : song.tracks)
    {
        if (! track.isRecorded && isFaderDown (track))
            add (Kind::tip, quoted (track.name) + " is turned almost all the way down",
                 faderDownDetail (track), track.id, Finding::Topic::faderDown);
    }

    // ---- Pitch Correction and the song's key ----
    const auto correcting = getTracksFollowingKey (song);
    if (! correcting.isEmpty())
    {
        if (! song.hasKey)
        {
            Finding finding { Kind::tip, "Set your song's key",
                              "Pitch Correction is on for " + nameList (correcting) + ", but the song has no key yet, so it pulls each note to "
                              "the nearest of all 12 notes, sharps and flats included. Click KEY at the top and pick your key (or let "
                              "BandSketch suggest it), and it'll only use the notes that belong in your song." };
            finding.aboutKey = true;
            finding.topic = Finding::Topic::key;
            findings.push_back (finding);
        }
        else
            add (Kind::good, "Pitch Correction follows your key", "It only pulls notes towards the ones in your song's key.");
    }

    // ---- The whole mix ----
    if (song.mix != nullptr && song.mix->getNumSamples() > 0)
    {
        const auto& mix = *song.mix;
        const float peak = mix.getMagnitude (0, mix.getNumSamples());
        const double lufs = Loudness::measureLufs (mix, song.sampleRate);

        if (peak > 1.0f)
            add (Kind::problem, "Your mix goes over the maximum",
                 "At its loudest it's " + db (juce::Decibels::gainToDecibels (peak)) + " over, so those moments would be distorted. "
                 "Tick \"Make it louder\" when you export (it catches the peaks without distortion), or turn the Master fader down a little.", -1, Finding::Topic::overMaximum);

        if (lufs > -70.0)
        {
            if (lufs < quietMixLufs)
                add (Kind::tip, "Your song is quieter than songs on Spotify",
                     "It measures " + juce::String (lufs, 1) + " LUFS (how loud it feels); released songs are around -14. Tick \"Make it "
                     "louder\" when you export and it will match them, without distortion.", -1, Finding::Topic::quietMix);
            else
                add (Kind::good, "Loudness: " + juce::String (lufs, 1) + " LUFS",
                     lufs < -15.0 ? "A little under streaming level (-14). \"Make it louder\" will bring it up when you export."
                                  : "Right around streaming level (-14 LUFS).");
        }

        const auto balance = measureBalance (mix, song.sampleRate);
        if (balance.midDb > -90.0)
        {
            const double bass = balance.lowDb - balance.midDb, treble = balance.highDb - balance.midDb;
            bool balanced = true;
            if (bass > strongBassDb)
            {
                balanced = false;
                add (Kind::tip, "The bass is very strong",
                     "The low end (808, kick, bass) is louder than your vocals and guitars put together. It can sound big on headphones "
                     "but boomy in a car or on a phone. If you hear that, turn the 808 or bass fader down 2 or 3 dB, or turn up "
                     "Brightness on the vocals.", -1, Finding::Topic::strongBass);
            }
            else if (bass < thinBassDb)
            {
                balanced = false;
                add (Kind::tip, "The mix is light on bass",
                     "There's not much low end, so it may sound thin. Try turning up the kick, 808 or bass, or add a bass part.", -1, Finding::Topic::thinBass);
            }
            if (treble < darkTrebleDb)
            {
                balanced = false;
                add (Kind::tip, "The mix sounds a bit dull",
                     "There's very little treble (the clear, crisp part of voices and cymbals). Try turning up Brightness on the vocals "
                     "or guitar.", -1, Finding::Topic::dull);
            }
            if (balanced)
                add (Kind::good, "Bass, middle and treble are balanced", "No part of the sound is crowding out the rest.");
        }
    }

    for (auto& finding : findings)
        finding.onPurpose = isOnPurpose (finding, song);

    const bool anythingToFix = std::any_of (findings.begin(), findings.end(),
                                            [] (const Finding& f) { return f.kind != Kind::good && ! f.onPurpose; });
    if (! anythingToFix)
        findings.insert (findings.begin(), { Kind::good, "Nothing to fix", "Your mix looks good. Export it and share it!" });

    std::stable_sort (findings.begin(), findings.end(), [] (const Finding& a, const Finding& b) { return (int) a.kind < (int) b.kind; });
    return findings;
}

juce::String MixCheck::getTopicName (Finding::Topic topic)
{
    switch (topic)
    {
        case Finding::Topic::muted:            return "muted";
        case Finding::Topic::faderDown:        return "faderDown";
        case Finding::Topic::key:              return "key";
        case Finding::Topic::clipped:          return "clipped";
        case Finding::Topic::recordedQuietly:  return "recordedQuietly";
        case Finding::Topic::quietMix:         return "quietMix";
        case Finding::Topic::strongBass:       return "strongBass";
        case Finding::Topic::thinBass:         return "thinBass";
        case Finding::Topic::dull:             return "dull";
        case Finding::Topic::other:
        case Finding::Topic::soloed:
        case Finding::Topic::overMaximum:      break;
    }
    return {};
}

MixCheck::Status MixCheck::getStatus (const Finding& finding, const Song& songNow)
{
    Status status;
    status.detail = finding.detail;
    status.onPurpose = isOnPurpose (finding, songNow);

    const Track* track = nullptr;
    if (finding.trackId != -1)
    {
        track = findTrack (songNow, finding.trackId);
        if (track == nullptr) // you deleted the track (undo brings it, and the finding, back)
        {
            status.fixed = true;
            return status;
        }
        status.volume = track->volume;
    }

    switch (finding.topic)
    {
        case Finding::Topic::muted:
            status.fixed = track != nullptr && (! track->muted || ! track->hasParts);
            if (status.fixed && track->hasParts)
                status.detail = "It's back in your song.";
            break;

        case Finding::Topic::soloed:
            status.fixed = std::none_of (songNow.tracks.begin(), songNow.tracks.end(), [] (const Track& t) { return t.soloed; });
            break;

        case Finding::Topic::faderDown:
            // (Muting it doesn't count: that's not turning it up.)
            status.fixed = track != nullptr && (! track->hasParts || track->hasVolumeAutomation || getFaderDb (*track) >= quietFaderDb);
            if (track != nullptr && ! status.fixed)
                status.detail = faderDownDetail (*track);
            else if (track != nullptr && track->hasParts && ! track->hasVolumeAutomation)
                status.detail = "Its fader is now at " + db (getFaderDb (*track)) + ".";
            break;

        case Finding::Topic::key:
            status.fixed = songNow.hasKey || getTracksFollowingKey (songNow).isEmpty();
            break;

        default: // recordings and the mix need another listen
            break;
    }
    return status;
}
