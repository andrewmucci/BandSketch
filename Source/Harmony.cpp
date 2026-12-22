#include "Harmony.h"
#include "PitchCorrector.h"

namespace
{
    using PitchCorrector::PitchPoint;
    constexpr double hopSeconds = 0.005; // followPitch: a point every 5 ms

    bool isInKey (int note, int key)
    {
        const int home = key >= 12 ? (key + 3) % 12 : key; // (A minor has C major's notes)
        const int step = (((note - home) % 12) + 12) % 12;
        return step == 0 || step == 2 || step == 4 || step == 5 || step == 7 || step == 9 || step == 11;
    }

    struct Stretch { size_t from, to; int sung, harmony; }; // (points)

    double middleOf (std::vector<double>& values)
    {
        std::nth_element (values.begin(), values.begin() + (long) values.size() / 2, values.end());
        return values[values.size() / 2];
    }

    // What was sung, as steady notes: slides and wobbles belong to the note next to them.
    std::vector<Stretch> findNotes (const std::vector<PitchPoint>& points, const Harmony::Settings& settings,
                                    const std::function<double (size_t)>& beatAt)
    {
        std::vector<Stretch> result;
        for (size_t start = 0; start < points.size();)
        {
            if (! points[start].voiced) { ++start; continue; }
            size_t end = start;
            while (end < points.size() && points[end].voiced)
                ++end;

            std::vector<Stretch> run;
            for (size_t k = start; k < end; ++k)
            {
                std::vector<double> around;
                for (size_t j = k > start + 6 ? k - 6 : start; j < juce::jmin (end, k + 7); ++j)
                    around.push_back (points[j].note);
                const double note = middleOf (around);

                // The nearest note in the key. When it's between two, the one in the chord wins.
                const auto* chord = ChordFinder::at (settings.chords, beatAt (k));
                const auto distance = [&] (int n) { return std::abs (note - n) - (chord != nullptr && chord->contains (n) ? 0.3 : 0.0); };
                int best = (int) std::lround (note);
                double least = 1.0e9;
                for (int n = (int) std::floor (note) - 2; n <= (int) std::floor (note) + 3; ++n)
                    if ((isInKey (n, settings.key) || (chord != nullptr && chord->contains (n))) && distance (n) < least)
                    {
                        least = distance (n);
                        best = n;
                    }
                if (! run.empty() && distance (run.back().sung) <= least + 0.35)
                    best = run.back().sung; // (no flickering between two notes)

                if (run.empty() || run.back().sung != best)
                    run.push_back ({ k, k + 1, best, best });
                else
                    run.back().to = k + 1;
            }

            constexpr size_t shortest = 18; // 90 ms
            for (size_t k = 0; run.size() > 1 && k < run.size();)
            {
                if (run[k].to - run[k].from >= shortest) { ++k; continue; }
                const auto length = [&run] (size_t i) { return run[i].to - run[i].from; };
                if (k > 0 && (k + 1 == run.size() || length (k - 1) >= length (k + 1)))
                    run[k - 1].to = run[k].to;
                else
                    run[k + 1].from = run[k].from;
                run.erase (run.begin() + (long) k);
                k = 0;
            }
            for (const auto& s : run)
                if (! result.empty() && result.back().to == s.from && result.back().sung == s.sung)
                    result.back().to = s.to;
                else
                    result.push_back (s);
            start = end;
        }
        return result;
    }
}

namespace Harmony
{
    int pickNote (int sung, const ChordFinder::Chord* chord, int key, Voice voice)
    {
        const int direction = voice == Voice::high ? 1 : -1;
        if (chord != nullptr)
            for (int distance = 3; distance <= 12; ++distance)
                if (chord->contains (sung + direction * distance))
                    return sung + direction * distance;

        int note = sung;
        for (int steps = 0; steps < 2;) // a third: two steps along the scale
            if (isInKey (note += direction, key))
                ++steps;
        return note;
    }

    std::vector<std::vector<float>> sing (const float* const* channels, int numChannels, int n, double rate,
                                          const Settings& settings, Voice voice, std::vector<Note>* notes)
    {
        if (notes != nullptr)
            notes->clear();
        std::vector<std::vector<float>> result ((size_t) juce::jmax (0, numChannels), std::vector<float> ((size_t) juce::jmax (0, n), 0.0f));
        if (n <= 0 || rate <= 0.0 || numChannels <= 0 || settings.samplesPerBeat <= 0.0)
            return result;

        std::vector<float> mixed ((size_t) n, 0.0f);
        for (int c = 0; c < numChannels; ++c)
            for (int i = 0; i < n; ++i)
                mixed[(size_t) i] += channels[c][i] / (float) numChannels;

        auto points = PitchCorrector::followPitch (mixed.data(), n, rate);
        const auto beatAt = [&] (size_t point) { return settings.startBeat + (double) point * hopSeconds * rate / settings.samplesPerBeat; };

        // ---- Which note to sing, and when ----
        std::vector<Stretch> harmony;
        for (const auto& s : findNotes (points, settings, beatAt))
        {
            const auto* chord = ChordFinder::at (settings.chords, beatAt ((s.from + juce::jmin (s.to, s.from + 40)) / 2));
            harmony.push_back ({ s.from, s.to, s.sung, pickNote (s.sung, chord, settings.key, voice) });

            // Held while the chord changes? Move along, if the note doesn't fit the new chord.
            for (size_t k = s.from + 30; k + 30 < s.to; ++k)
                if (const auto* now = ChordFinder::at (settings.chords, beatAt (k)); now != chord)
                {
                    chord = now;
                    if (now != nullptr && ! now->contains (harmony.back().harmony))
                    {
                        harmony.back().to = k;
                        harmony.push_back ({ k, s.to, s.sung, pickNote (s.sung, now, settings.key, voice) });
                    }
                }
        }
        if (harmony.empty())
            return result; // no singing in here

        // ---- How far to move every moment ----
        for (const auto& h : harmony)
        {
            if (notes != nullptr)
                notes->push_back ({ (double) h.from * hopSeconds, (double) h.to * hopSeconds, h.sung, h.harmony });
            for (size_t k = h.from; k < h.to; ++k)
            {
                // In tune, but with a third of the singer's own slides and vibrato, and a slow drift of 5 cents.
                const double own = 0.3 * juce::jlimit (-1.5, 1.5, points[k].note - h.sung);
                const double drift = 0.05 * std::sin (points[k].seconds * 2.3 + (voice == Voice::high ? 1.0 : -1.0));
                points[k].shift = h.harmony + own + drift - points[k].note;
            }
        }
        const auto before = points; // no sudden jumps: spread them over 25 ms
        for (size_t k = 0; k < points.size(); ++k)
        {
            if (! points[k].voiced)
                continue;
            double sum = 0.0;
            int count = 0;
            for (size_t j = k > 2 ? k - 2 : 0; j < juce::jmin (points.size(), k + 3); ++j)
                if (before[j].voiced)
                {
                    sum += before[j].shift;
                    ++count;
                }
            points[k].shift = sum / count;
        }

        const auto moved = PitchCorrector::movePitch (channels, numChannels, n, rate, points);

        // ---- A second person: a little later, and quieter "s" sounds and breaths ----
        const int late = (int) ((voice == Voice::high ? 0.012 : 0.020) * rate);
        const double follow = 1.0 - std::exp (-1.0 / (0.008 * rate));
        constexpr double quiet = 0.3;
        double gain = quiet;
        for (int i = 0; i + late < n; ++i)
        {
            const auto k = juce::jmin (points.size() - 1, (size_t) (i / rate / hopSeconds + 0.5));
            gain += follow * ((points[k].voiced ? 1.0 : quiet) - gain);
            for (size_t c = 0; c < result.size(); ++c)
                result[c][(size_t) (i + late)] = (float) (moved[c][(size_t) i] * gain);
        }
        return result;
    }
}
