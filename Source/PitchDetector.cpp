#include "PitchDetector.h"
#include <cmath>

void PitchDetector::prepare (double newSampleRate)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    std::fill (ring.begin(), ring.end(), 0.0f);
    writePosition = 0;
}

void PitchDetector::pushSamples (const float* samples, int numSamples) noexcept
{
    auto position = writePosition.load (std::memory_order_relaxed);
    for (int i = 0; i < numSamples; ++i)
        ring[(size_t) ((position + (juce::uint32) i) & (ringSize - 1))] = samples[i];
    writePosition.store (position + (juce::uint32) numSamples, std::memory_order_release);
}

PitchDetector::Reading PitchDetector::analyse()
{
    // The last ~85 ms. Above 60 kHz (e.g. 96 kHz), every 2 samples are averaged
    // into 1 first: the same sound at half the rate, and half the work.
    const int step = sampleRate > 60000.0 ? 2 : 1;
    const double rate = sampleRate / step;
    const int count = juce::jlimit (1024, ringSize / 2 / step, (int) (rate * 0.085));

    scratch.resize ((size_t) count);
    const auto end = writePosition.load (std::memory_order_acquire);
    const auto start = end - (juce::uint32) (count * step);
    for (int i = 0; i < count; ++i)
    {
        float sum = 0.0f;
        for (int s = 0; s < step; ++s)
            sum += ring[(size_t) ((start + (juce::uint32) (i * step + s)) & (ringSize - 1))];
        scratch[(size_t) i] = sum / (float) step;
    }

    return detect (scratch.data(), count, rate);
}

PitchDetector::Reading PitchDetector::detect (const float* x, int n, double rate)
{
    Reading reading;

    double energy = 0.0;
    for (int i = 0; i < n; ++i)
        energy += (double) x[i] * x[i];
    reading.level = (float) std::sqrt (energy / juce::jmax (1, n));
    if (reading.level < 0.002f) // about -54 dB: silence, or just room noise
        return reading;

    const int tauMin = juce::jmax (2, (int) (rate / highestFrequency));
    const int tauMax = juce::jmin (n / 2, (int) (rate / lowestFrequency) + 2);
    const int window = n - tauMax; // how much sound is compared at each shift
    if (tauMax <= tauMin + 2 || window < 64)
        return reading;

    // d(tau): how different the sound is from itself shifted by tau samples...
    // ...then "normalised" so it's about 1 for no match and near 0 for a match.
    std::vector<double> diff ((size_t) tauMax + 1, 1.0);
    double runningSum = 0.0;
    for (int tau = 1; tau <= tauMax; ++tau)
    {
        double d = 0.0;
        for (int j = 0; j < window; ++j)
        {
            const double delta = (double) x[j] - x[j + tau];
            d += delta * delta;
        }
        runningSum += d;
        diff[(size_t) tau] = runningSum > 0.0 ? d * tau / runningSum : 1.0;
    }

    // The FIRST good dip (below the threshold), followed down to its bottom.
    // (Taking the first one, not the deepest, avoids jumping an octave down.)
    constexpr double threshold = 0.15;
    int best = -1;
    for (int tau = tauMin; tau < tauMax; ++tau)
    {
        if (diff[(size_t) tau] < threshold)
        {
            while (tau + 1 < tauMax && diff[(size_t) tau + 1] < diff[(size_t) tau])
                ++tau;
            best = tau;
            break;
        }
    }

    if (best < 0) // no clear dip: accept the deepest one only if it's fairly clear
    {
        int deepest = tauMin;
        for (int tau = tauMin; tau < tauMax; ++tau)
            if (diff[(size_t) tau] < diff[(size_t) deepest])
                deepest = tau;
        if (diff[(size_t) deepest] > 0.35)
            return reading;
        best = deepest;
    }

    // Between samples: fit a curve through the dip and its neighbours.
    double period = best;
    if (best > 1 && best < tauMax)
    {
        const double a = diff[(size_t) best - 1], b = diff[(size_t) best], c = diff[(size_t) best + 1];
        const double bend = a - 2.0 * b + c;
        if (bend > 0.0)
            period += 0.5 * (a - c) / bend;
    }

    reading.frequency = rate / period;
    reading.found = reading.frequency >= lowestFrequency * 0.95 && reading.frequency <= highestFrequency * 1.05;
    return reading;
}

double PitchDetector::frequencyToNote (double frequency, double a4)
{
    return 69.0 + 12.0 * std::log2 (frequency / a4);
}

juce::String PitchDetector::noteName (int noteNumber)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return names[((noteNumber % 12) + 12) % 12];
}
