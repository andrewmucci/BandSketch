#include "SongShape.h"
#include <cstring>

namespace SongShape
{
double getEndBeat (const std::vector<Track>& tracks, double bpm)
{
    double end = 0.0;
    for (const auto& track : tracks)
    {
        for (const auto& region : track.recordings)
            if (region.clip != nullptr)
                end = juce::jmax (end, region.getEndBeat (region.clip->sampleRate * 60.0 / bpm));
        for (const auto& region : track.notes)
            end = juce::jmax (end, region.getEndBeat());
    }
    return end;
}

std::vector<float> compute (const std::vector<Track>& tracks, double lengthInBeats, double bpm, int columns)
{
    std::vector<float> shape ((size_t) juce::jmax (0, columns), 0.0f);
    if (columns <= 0 || lengthInBeats <= 0.0 || bpm <= 0.0)
        return shape;

    const double beatsPerColumn = lengthInBeats / columns;
    std::vector<double> energy (shape.size(), 0.0); // tracks add up by energy (loudness squared)

    for (const auto& track : tracks)
    {
        if (track.muted || track.volume <= 0.0f)
            continue;

        const auto gainAt = [&track] (double beat) { return (double) track.volume * AutomationCurve::valueAt (track.automation, beat); };

        for (const auto& region : track.recordings)
        {
            if (region.clip == nullptr || region.length <= 0)
                continue;
            const double samplesPerBeat = region.clip->sampleRate * 60.0 / bpm;
            const double endBeat = region.getEndBeat (samplesPerBeat);
            const int first = juce::jmax (0, (int) std::floor (region.startBeat / beatsPerColumn));
            const int last = juce::jmin (columns - 1, (int) std::floor (endBeat / beatsPerColumn));

            // Several looks per slice, so one loud click doesn't make a whole slice loud.
            constexpr int looks = 6;
            for (int column = first; column <= last; ++column)
            {
                double sum = 0.0;
                for (int look = 0; look < looks; ++look)
                {
                    const double beat = (column + (look + 0.5) / looks) * beatsPerColumn;
                    if (beat < region.startBeat || beat >= endBeat)
                        continue;
                    const auto position = (juce::int64) ((beat - region.startBeat) * samplesPerBeat);
                    const auto half = (juce::int64) (beatsPerColumn * samplesPerBeat / looks / 2.0);
                    const auto from = juce::jmax ((juce::int64) 0, position - half);
                    const auto to = juce::jmin (region.length, position + half);
                    const double level = region.clip->getPeakBetween (region.clipOffset + from, region.clipOffset + to)
                                           * region.getFadeGain (position) * gainAt (beat);
                    sum += level * level;
                }
                energy[(size_t) column] += sum / looks;
            }
        }

        for (const auto& region : track.notes)
        {
            if (region.notes == nullptr)
                continue;
            for (const auto& note : *region.notes)
            {
                if (note.isPedal() || note.startBeat < region.contentOffset)
                    continue;
                const double start = region.getNoteStart (note);
                if (start >= region.getEndBeat())
                    continue;

                // About as loud as a recorded track. Drum hits are written very short, but ring on.
                const double end = juce::jmin (region.getEndBeat(), start + juce::jlimit (0.25, 4.0, note.lengthInBeats));
                const double level = 0.3 * note.velocity / 127.0 * gainAt (start);
                const int first = juce::jmax (0, (int) (start / beatsPerColumn));
                const int last = juce::jmin (columns - 1, (int) (end / beatsPerColumn));
                for (int column = first; column <= last; ++column)
                {
                    const double covered = juce::jmin (end, (column + 1) * beatsPerColumn) - juce::jmax (start, column * beatsPerColumn);
                    energy[(size_t) column] += level * level * juce::jmax (0.0, covered) / beatsPerColumn;
                }
            }
        }
    }

    // Full height is the loud parts of the song, not its one loudest moment (a few
    // peaks would squash everything else flat). And the differences are drawn a
    // little bigger than they are, so quiet parts and choruses stand out.
    std::vector<double> playing;
    for (const double e : energy)
        if (e > 0.0)
            playing.push_back (e);
    if (playing.empty())
        return shape;
    std::sort (playing.begin(), playing.end());
    const double loud = playing[(size_t) ((double) (playing.size() - 1) * 0.95)];
    for (size_t i = 0; i < shape.size(); ++i)
        shape[i] = (float) std::pow (juce::jmin (1.0, std::sqrt (energy[i] / loud)), 1.4);
    return shape;
}

juce::uint64 getFingerprint (const std::vector<Track>& tracks, double lengthInBeats, double bpm, int columns)
{
    juce::uint64 hash = 1469598103934665603ull; // (FNV-1a)
    const auto add = [&hash] (auto value)
    {
        unsigned char bytes[sizeof (value)];
        std::memcpy (bytes, &value, sizeof (value));
        for (const auto byte : bytes)
            hash = (hash ^ byte) * 1099511628211ull;
    };

    add (lengthInBeats);
    add (bpm);
    add (columns);
    for (const auto& track : tracks)
    {
        add (track.volume);
        add (track.muted ? 1 : 0);
        add (track.automation.size());
        for (const auto& point : track.automation) { add (point.beat); add (point.value); }
        add (track.recordings.size());
        for (const auto& region : track.recordings)
        {
            add (region.clip.get());
            add (region.startBeat);
            add (region.clipOffset);
            add (region.length);
            add (region.fadeIn);
            add (region.fadeOut);
        }
        add (track.notes.size());
        for (const auto& region : track.notes)
        {
            add (region.notes.get());
            add (region.notes != nullptr ? region.notes->size() : (size_t) 0);
            add (region.startBeat);
            add (region.contentOffset);
            add (region.length);
        }
    }
    return hash;
}
}
