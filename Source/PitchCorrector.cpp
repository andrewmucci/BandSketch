#include "PitchCorrector.h"
#include "PitchDetector.h"
#include <algorithm>
#include <cmath>

namespace
{
    constexpr double hopSeconds = 0.005;   // the pitch is followed every 5 ms
    constexpr double frameSeconds = 0.04;  // ...looking at 40 ms of sound each time
    constexpr double lowestVoice = 70.0;   // Hz: below a bass singer's low notes
    constexpr double highestVoice = 1000.0; // Hz: above a soprano's high C (1047 is the very top)
    constexpr double detectRate = 12000.0; // the lower-rate copy used to find the pitch

    // A simple low-pass filter (a "biquad", from Robert Bristow-Johnson's cookbook).
    struct LowPass
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

        LowPass (double cutoff, double rate)
        {
            const double w = 2.0 * 3.14159265358979323846 * cutoff / rate;
            const double alpha = std::sin (w) / (2.0 * 0.7071);
            const double a0 = 1.0 + alpha;
            b0 = (1.0 - std::cos (w)) / 2.0 / a0;
            b1 = (1.0 - std::cos (w)) / a0;
            b2 = b0;
            a1 = -2.0 * std::cos (w) / a0;
            a2 = (1.0 - alpha) / a0;
        }

        double process (double x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    double noteToFrequency (double note, double a4) { return a4 * std::pow (2.0, (note - 69.0) / 12.0); }

    // The exact period near `centre`, at the full sample rate, starting from a
    // rough guess: the shift (in samples, with a fraction) where the sound best
    // matches itself.
    double refinePeriod (const float* x, int n, int centre, double guess, int searchWidth)
    {
        const int lowest = juce::jmax (2, (int) std::floor (guess) - searchWidth);
        const int highest = (int) std::ceil (guess) + searchWidth;
        const int window = juce::jmax (64, (int) std::ceil (guess * 2.0));
        const int start = juce::jlimit (0, juce::jmax (0, n - window - highest - 1), centre - window / 2);
        if (start + window + highest + 1 >= n)
            return guess;

        std::vector<double> difference ((size_t) (highest - lowest + 1));
        for (int tau = lowest; tau <= highest; ++tau)
        {
            double d = 0.0;
            for (int j = 0; j < window; ++j)
            {
                const double delta = (double) x[start + j] - x[start + j + tau];
                d += delta * delta;
            }
            difference[(size_t) (tau - lowest)] = d;
        }

        size_t best = 0;
        for (size_t i = 1; i < difference.size(); ++i)
            if (difference[i] < difference[best])
                best = i;

        double period = (double) lowest + (double) best;
        if (best > 0 && best + 1 < difference.size())
        {
            const double a = difference[best - 1], b = difference[best], c = difference[best + 1];
            const double bend = a - 2.0 * b + c;
            if (bend > 0.0)
                period += 0.5 * (a - c) / bend;
        }

        // If the best match is at the edge of the search, the guess was off: keep it.
        return (best == 0 || best + 1 == difference.size()) ? guess : period;
    }
}

namespace PitchCorrector
{
    float strengthFor (float amount)
    {
        return std::sqrt (juce::jlimit (0.0f, 1.0f, amount));
    }

    float retuneSecondsFor (float amount)
    {
        return 0.25f * std::pow (1.0f - juce::jlimit (0.0f, 1.0f, amount), 1.5f);
    }

    std::vector<PitchPoint> followPitch (const float* x, int n, double rate)
    {
        std::vector<PitchPoint> points;
        if (n <= 0 || rate <= 0.0)
            return points;

        // The lower-rate copy: filter out everything above 2.5 kHz, then keep
        // every `step`th sample (48 kHz -> 12 kHz). Four times less sound to
        // search through, and voices' notes are all well below 2.5 kHz.
        const int step = juce::jmax (1, (int) std::lround (rate / detectRate));
        const double lowRate = rate / step;
        std::vector<float> low;
        low.reserve ((size_t) (n / step + 1));
        {
            LowPass first (2500.0, rate), second (2500.0, rate);
            for (int i = 0; i < n; ++i)
            {
                const double y = second.process (first.process (x[i]));
                if (i % step == 0)
                    low.push_back ((float) y);
            }
        }

        const int frameLength = (int) std::lround (frameSeconds * lowRate);
        const int frames = (int) (n / rate / hopSeconds) + 1;
        points.resize ((size_t) frames);

        for (int k = 0; k < frames; ++k)
        {
            auto& point = points[(size_t) k];
            point.seconds = k * hopSeconds;

            const int start = (int) std::lround (point.seconds * lowRate) - frameLength / 2;
            if (start < 0 || start + frameLength > (int) low.size())
                continue;

            const auto reading = PitchDetector::detect (low.data() + start, frameLength, lowRate);
            if (! reading.found || reading.frequency < lowestVoice || reading.frequency > highestVoice)
                continue;

            // The lower-rate copy only gets within a sample or so; find the exact
            // period on the full sound, near that.
            const double period = refinePeriod (x, n, (int) std::lround (point.seconds * rate), rate / reading.frequency, step + 1);
            point.voiced = true;
            point.note = PitchDetector::frequencyToNote (rate / period);
        }

        // Tidy up:
        // - a single frame an octave (or more) away from its neighbours is a mistake
        //   by the detector, not a sung note: use the neighbours' pitch.
        for (int k = 2; k + 2 < frames; ++k)
        {
            if (! points[(size_t) k].voiced)
                continue;
            std::vector<double> around;
            for (int j = k - 2; j <= k + 2; ++j)
                if (points[(size_t) j].voiced)
                    around.push_back (points[(size_t) j].note);
            if (around.size() < 3)
                continue;
            std::nth_element (around.begin(), around.begin() + (long) around.size() / 2, around.end());
            const double median = around[around.size() / 2];
            if (std::abs (points[(size_t) k].note - median) > 7.0)
                points[(size_t) k].note = median;
        }

        // - a 5-10 ms gap in the middle of a note is a hiccup: fill it in.
        for (int k = 1; k + 2 < frames; ++k)
        {
            if (points[(size_t) k].voiced || ! points[(size_t) k - 1].voiced)
                continue;
            const int next = points[(size_t) k + 1].voiced ? k + 1 : (points[(size_t) k + 2].voiced ? k + 2 : -1);
            if (next < 0 || std::abs (points[(size_t) next].note - points[(size_t) k - 1].note) > 1.0)
                continue;
            for (int j = k; j < next; ++j)
            {
                const double t = (double) (j - (k - 1)) / (double) (next - (k - 1));
                points[(size_t) j].voiced = true;
                points[(size_t) j].note = points[(size_t) k - 1].note + t * (points[(size_t) next].note - points[(size_t) k - 1].note);
            }
        }

        // - a "note" shorter than 30 ms is a click or a scrape, not singing.
        for (int k = 0; k < frames;)
        {
            if (! points[(size_t) k].voiced) { ++k; continue; }
            int end = k;
            while (end < frames && points[(size_t) end].voiced)
                ++end;
            if (end - k < 6)
                for (int j = k; j < end; ++j)
                    points[(size_t) j].voiced = false;
            k = end;
        }

        return points;
    }

    std::vector<float> correct (const float* x, int n, double rate, const Settings& settings, std::vector<PitchPoint>* pitchOut)
    {
        return std::move (correctChannels (&x, 1, n, rate, settings, pitchOut).front());
    }

    std::vector<std::vector<float>> correctChannels (const float* const* channels, int numChannels, int n, double rate,
                                                     const Settings& settings, std::vector<PitchPoint>* pitchOut)
    {
        std::vector<std::vector<float>> outputs;
        for (int c = 0; c < numChannels; ++c)
            outputs.emplace_back (channels[c], channels[c] + juce::jmax (0, n));
        if (pitchOut != nullptr)
            *pitchOut = {};
        if (settings.amount <= 0.0f || n <= 0 || rate <= 0.0 || numChannels <= 0)
            return outputs;

        // The pitch is followed on all the channels mixed together.
        std::vector<float> mixed;
        const float* x = channels[0];
        if (numChannels > 1)
        {
            mixed.assign ((size_t) n, 0.0f);
            for (int c = 0; c < numChannels; ++c)
                for (int i = 0; i < n; ++i)
                    mixed[(size_t) i] += channels[c][i] / (float) numChannels;
            x = mixed.data();
        }

        auto points = followPitch (x, n, rate);

        // ---- 2. The target note and how far to move, every 5 ms ----
        bool allowed[12];
        for (int i = 0; i < 12; ++i)
            allowed[i] = true;
        if (settings.keyRoot >= 0)
        {
            static const int major[] = { 0, 2, 4, 5, 7, 9, 11 }, minor[] = { 0, 2, 3, 5, 7, 8, 10 };
            for (int i = 0; i < 12; ++i)
                allowed[i] = false;
            for (int interval : (settings.minorKey ? minor : major))
                allowed[(settings.keyRoot + interval) % 12] = true;
        }

        auto nearestAllowed = [&] (double note)
        {
            int best = (int) std::lround (note);
            double bestDistance = 1.0e9;
            for (int candidate = (int) std::floor (note) - 2; candidate <= (int) std::ceil (note) + 2; ++candidate)
                if (allowed[((candidate % 12) + 12) % 12] && std::abs (note - candidate) < bestDistance)
                {
                    best = candidate;
                    bestDistance = std::abs (note - candidate);
                }
            return best;
        };

        // A4 = 440 is note 69; other tunings move every note by the same amount.
        const double tuningOffset = 12.0 * std::log2 (settings.a4 / 440.0);
        const double strength = strengthFor (settings.amount);
        const double retuneSeconds = retuneSecondsFor (settings.amount);
        const double follow = retuneSeconds <= 0.0 ? 1.0 : 1.0 - std::exp (-hopSeconds / retuneSeconds);

        int target = -1000;   // the note being aimed for (-1000: none yet)
        double shift = 0.0;   // the smoothed move, in semitones
        for (auto& point : points)
        {
            if (! point.voiced)
            {
                target = -1000;
                shift = 0.0;
                point.shift = 0.0;
                continue;
            }

            const double note = point.note - tuningOffset;
            const int nearest = nearestAllowed (note);
            // Only switch to another target note once the voice is clearly closer
            // to it, so a note sung right between two doesn't flicker between them.
            if (target == -1000 || std::abs (note - target) > std::abs (note - nearest) + 0.2)
                target = nearest;

            shift += follow * (strength * (target - note) - shift);
            point.shift = shift;
        }

        if (pitchOut != nullptr)
            *pitchOut = points;
        return movePitch (channels, numChannels, n, rate, points);
    }

    std::vector<std::vector<float>> movePitch (const float* const* channels, int numChannels, int n, double rate,
                                               const std::vector<PitchPoint>& points)
    {
        std::vector<std::vector<float>> outputs;
        for (int c = 0; c < numChannels; ++c)
            outputs.emplace_back (channels[c], channels[c] + juce::jmax (0, n));
        const int frames = (int) points.size();
        if (n <= 0 || rate <= 0.0 || frames == 0)
            return outputs;

        auto frameAt = [&] (double sample) { return juce::jlimit (0, frames - 1, (int) std::lround (sample / rate / hopSeconds)); };
        auto voicedAt = [&] (double sample) { return points[(size_t) frameAt (sample)].voiced; };

        // Between two 5 ms points, slide smoothly from one to the next.
        auto blend = [&] (double sample, auto value)
        {
            const double position = juce::jlimit (0.0, (double) (frames - 1), sample / rate / hopSeconds);
            const int k = juce::jmin (frames - 2, (int) position);
            if (k < 0)
                return value (points[0]);
            const double t = position - k;
            const auto& a = points[(size_t) k];
            const auto& b = points[(size_t) k + 1];
            if (a.voiced && b.voiced)
                return value (a) + t * (value (b) - value (a));
            return value (t < 0.5 ? (a.voiced ? a : b) : (b.voiced ? b : a));
        };

        // ---- 3. Move the pitch (PSOLA) ----
        // "Marks": one per wave of the note where it's sung, every 5 ms elsewhere.
        const double quietStep = std::round (rate * 0.005);
        std::vector<int> marks;
        for (double position = 0.0; position < n + 2.0 * quietStep;)
        {
            marks.push_back ((int) std::lround (position));
            double period = quietStep;
            if (voicedAt (position))
                period = rate / noteToFrequency (blend (position, [] (const PitchPoint& p) { return p.note; }), 440.0);
            position += juce::jmax (8.0, period);
        }
        if (marks.size() < 3)
            return outputs;

        std::vector<std::vector<double>> sums ((size_t) numChannels, std::vector<double> ((size_t) n, 0.0));
        std::vector<double> weight ((size_t) n, 0.0);
        const double pi = 3.14159265358979323846;

        // Copies the piece around mark k (fading in from the mark before, out to
        // the mark after) to `centre` in the output.
        auto addPiece = [&] (size_t k, int centre)
        {
            const int mark = marks[k];
            const int before = k > 0 ? mark - marks[k - 1] : marks[1] - marks[0];
            const int after = marks[k + 1] - mark;
            for (int i = -before; i < after; ++i)
            {
                const int to = centre + i;
                if (to < 0 || to >= n)
                    continue;
                const double w = i < 0 ? 0.5 - 0.5 * std::cos (pi * (i + before) / before)
                                       : 0.5 + 0.5 * std::cos (pi * i / after);
                const int from = mark + i;
                if (from >= 0 && from < n)
                    for (int c = 0; c < numChannels; ++c)
                        sums[(size_t) c][(size_t) to] += w * channels[c][from];
                weight[(size_t) to] += w;
            }
        };

        size_t k = 0;
        double position = 0.0; // where the next piece goes in the output
        while (position < n && k + 1 < marks.size())
        {
            // The mark nearest to this moment: pieces always come from the same
            // moment they're played at, so the timing never drifts.
            while (k + 2 < marks.size() && std::abs (marks[k + 1] - position) <= std::abs (marks[k] - position))
                ++k;

            if (! voicedAt (marks[k]))
            {
                // Not a note (silence, breath, "s"...): copy it exactly as it is.
                addPiece (k, marks[k]);
                position = marks[k + 1];
                ++k;
                continue;
            }

            const double ratio = std::pow (2.0, blend (marks[k], [] (const PitchPoint& p) { return p.shift; }) / 12.0);
            addPiece (k, (int) std::lround (position));
            position += (marks[k + 1] - marks[k]) / ratio;
        }

        for (int c = 0; c < numChannels; ++c)
            for (int i = 0; i < n; ++i)
                outputs[(size_t) c][(size_t) i] = weight[(size_t) i] > 1.0e-4 ? (float) (sums[(size_t) c][(size_t) i] / weight[(size_t) i]) : 0.0f;

        return outputs;
    }
}
