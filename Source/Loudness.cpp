#include "Loudness.h"
#include <cmath>
#include <deque>

namespace
{
    // One "biquad" filter (2 poles, 2 zeros), run on a whole channel.
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        double process (double x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    // The "K-weighting": the ear's sensitivity, as BS.1770 defines it. A gentle
    // treble lift (+4 dB) and a cut of the deepest bass. (Formulas worked out for
    // any sample rate, matching the standard's 48 kHz numbers.)
    void makeKWeighting (double rate, Biquad& shelf, Biquad& highPass)
    {
        {
            const double f0 = 1681.974450955533, gainDb = 3.999843853973347, q = 0.7071752369554196;
            const double k = std::tan (juce::MathConstants<double>::pi * f0 / rate);
            const double vh = std::pow (10.0, gainDb / 20.0), vb = std::pow (vh, 0.4996667741545416);
            const double a0 = 1.0 + k / q + k * k;
            shelf.b0 = (vh + vb * k / q + k * k) / a0;
            shelf.b1 = 2.0 * (k * k - vh) / a0;
            shelf.b2 = (vh - vb * k / q + k * k) / a0;
            shelf.a1 = 2.0 * (k * k - 1.0) / a0;
            shelf.a2 = (1.0 - k / q + k * k) / a0;
        }
        {
            const double f0 = 38.13547087602444, q = 0.5003270373238773;
            const double k = std::tan (juce::MathConstants<double>::pi * f0 / rate);
            const double a0 = 1.0 + k / q + k * k;
            highPass.b0 = 1.0; highPass.b1 = -2.0; highPass.b2 = 1.0;
            highPass.a1 = 2.0 * (k * k - 1.0) / a0;
            highPass.a2 = (1.0 - k / q + k * k) / a0;
        }
    }

    double powerToLufs (double power) { return power > 0.0 ? -0.691 + 10.0 * std::log10 (power) : -200.0; }
}

double Loudness::measureLufs (const juce::AudioBuffer<float>& audio, double rate)
{
    const int n = audio.getNumSamples();
    const int channels = juce::jmin (2, audio.getNumChannels());
    if (n == 0 || channels == 0)
        return -200.0;

    // 1. Each channel through the ear filter, squared, summed per 100 ms step.
    const int step = juce::jmax (1, (int) std::round (rate * 0.1));
    const int steps = n / step;
    std::vector<double> stepPower ((size_t) steps, 0.0);
    for (int ch = 0; ch < channels; ++ch)
    {
        Biquad shelf, highPass;
        makeKWeighting (rate, shelf, highPass);
        const auto* x = audio.getReadPointer (ch);
        for (int s = 0; s < steps; ++s)
        {
            double sum = 0.0;
            for (int i = s * step; i < (s + 1) * step; ++i)
            {
                const double y = highPass.process (shelf.process (x[i]));
                sum += y * y;
            }
            stepPower[(size_t) s] += sum / step; // (a mono song counts once; BS.1770 doesn't double it)
        }
    }

    // 2. Blocks of 400 ms (4 steps), moving along 100 ms at a time.
    std::vector<double> blocks;
    for (int s = 0; s + 4 <= steps; ++s)
        blocks.push_back ((stepPower[(size_t) s] + stepPower[(size_t) s + 1] + stepPower[(size_t) s + 2] + stepPower[(size_t) s + 3]) / 4.0);
    if (blocks.empty())
        return -200.0;

    // 3. Ignore silence (below -70), then ignore the parts more than 10 below
    //    the average (quiet gaps between phrases don't make a song "quiet").
    const auto gatedAverage = [&blocks] (double gateLufs)
    {
        double sum = 0.0;
        int count = 0;
        for (auto p : blocks)
            if (powerToLufs (p) > gateLufs) { sum += p; ++count; }
        return count > 0 ? sum / count : 0.0;
    };
    const double absolute = gatedAverage (-70.0);
    if (absolute <= 0.0)
        return -200.0;
    return powerToLufs (gatedAverage (powerToLufs (absolute) - 10.0));
}

void Loudness::limit (juce::AudioBuffer<float>& audio, double rate, float ceiling)
{
    // A "look-ahead" limiter: it sees each peak coming 5 ms early and turns down
    // smoothly before it, then lets go gently over ~150 ms. (Turning down
    // instantly would click; turning down late would let the peak through.)
    const int n = audio.getNumSamples();
    const int channels = audio.getNumChannels();
    const int ahead = juce::jmax (1, (int) (rate * 0.005));
    const double release = std::exp (-1.0 / (rate * 0.15));

    // How far each sample must come down (1 = not at all).
    std::vector<float> need ((size_t) n, 1.0f);
    for (int i = 0; i < n; ++i)
    {
        float peak = 0.0f;
        for (int ch = 0; ch < channels; ++ch)
            peak = juce::jmax (peak, std::abs (audio.getSample (ch, i)));
        if (peak > ceiling)
            need[(size_t) i] = ceiling / peak;
    }

    // The smallest "need" in the next `ahead` samples (a sliding minimum)...
    std::vector<float> gain ((size_t) n, 1.0f);
    std::deque<int> window;
    for (int i = n - 1; i >= 0; --i)
    {
        while (! window.empty() && need[(size_t) window.back()] >= need[(size_t) i])
            window.pop_back();
        window.push_back (i);
        while (window.front() > i + ahead)
            window.pop_front();
        gain[(size_t) i] = need[(size_t) window.front()];
    }

    // ...letting go slowly after each peak...
    double held = 1.0;
    for (int i = 0; i < n; ++i)
    {
        held = juce::jmin ((double) gain[(size_t) i], 1.0 - (1.0 - held) * release);
        gain[(size_t) i] = (float) held;
    }

    // ...and smoothed over the look-ahead time, so it never clicks. (Every value
    // in the average is already low enough for the peak, so the average is too.)
    std::vector<float> smooth ((size_t) n);
    double sum = 0.0;
    for (int i = 0; i < n; ++i)
    {
        sum += gain[(size_t) i];
        if (i >= ahead) sum -= gain[(size_t) (i - ahead)];
        const int count = juce::jmin (i + 1, ahead);
        smooth[(size_t) i] = (float) (sum / count);
    }

    for (int ch = 0; ch < channels; ++ch)
    {
        auto* x = audio.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
            x[i] = juce::jlimit (-ceiling, ceiling, x[i] * smooth[(size_t) i]); // (the clamp is just a safety net)
    }
}

Loudness::Result Loudness::makeLouder (juce::AudioBuffer<float>& audio, double rate, double target)
{
    Result result;
    result.lufsBefore = measureLufs (audio, rate);
    const float ceiling = juce::Decibels::decibelsToGain (ceilingDb);

    if (result.lufsBefore < -69.0) // silence: nothing to turn up
    {
        result.lufsAfter = result.lufsBefore;
        return result;
    }

    // Turn up (never down, and at most 24 dB), catch the peaks, measure again.
    // The limiter takes a little loudness off, so a second small nudge makes up for it.
    double totalGain = 0.0;
    double lufs = result.lufsBefore;
    for (int pass = 0; pass < 3 && lufs < target - 0.2 && totalGain < 24.0; ++pass)
    {
        const double gainDb = juce::jmin (target - lufs, 24.0 - totalGain);
        audio.applyGain (juce::Decibels::decibelsToGain ((float) gainDb));
        limit (audio, rate, ceiling);
        totalGain += gainDb;
        lufs = measureLufs (audio, rate);
    }

    if (totalGain == 0.0) // already loud: just make sure nothing clips
        limit (audio, rate, ceiling);

    result.gainDb = totalGain;
    result.lufsAfter = totalGain == 0.0 ? measureLufs (audio, rate) : lufs;
    return result;
}
