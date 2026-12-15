#include "LatencyMeasurer.h"
#include <algorithm>
#include <cmath>

namespace
{
    constexpr double maxRoundTripSeconds = 0.5;   // nothing real is slower than this
}

void LatencyMeasurer::makeTestSignal (double sampleRate, std::vector<float>& out,
                                      std::vector<int>& clickStarts, std::vector<float>& clickSound)
{
    // One click: 8 ms of noise that dies away. Noise has every frequency in
    // it, so it still gets through small headphones and a mic, and it can only
    // match itself in one place (a plain beep would match at every cycle).
    const int clickLength = juce::jmax (16, (int) std::round (0.008 * sampleRate));
    clickSound.assign ((size_t) clickLength, 0.0f);
    juce::Random random (20261214); // the same click every time
    for (int i = 0; i < clickLength; ++i)
    {
        const float envelope = std::exp (-3.0f * (float) i / (float) clickLength);
        clickSound[(size_t) i] = 0.3f * envelope * (random.nextFloat() * 2.0f - 1.0f);
    }

    // 8 clicks, each further apart than the longest delay we look for (so while
    // listening for one click we never hear the next), with uneven gaps (so a
    // room's echo can't line up the same way twice).
    const double gaps[numClicks] = { 0.62, 0.70, 0.65, 0.74, 0.63, 0.71, 0.67, 0.72 };
    clickStarts.clear();
    double t = 0.3; // a moment of quiet first
    for (double gap : gaps)
    {
        clickStarts.push_back ((int) std::round (t * sampleRate));
        t += gap;
    }

    const int total = clickStarts.back() + (int) std::round ((maxRoundTripSeconds + 0.3) * sampleRate);
    out.assign ((size_t) total, 0.0f);
    for (int start : clickStarts)
        std::copy (clickSound.begin(), clickSound.end(), out.begin() + start);
}

void LatencyMeasurer::start (double sampleRate, int inputChannelToHear)
{
    active = false; // (the audio thread stops touching the buffers)
    rate = sampleRate;
    inputChannel = juce::jmax (0, inputChannelToHear);
    makeTestSignal (sampleRate, signal, starts, click);
    capture.assign (signal.size(), 0.0f);
    position = 0;
    finished = false;
    active = true;
}

void LatencyMeasurer::process (juce::AudioBuffer<float>& buffer, int startSample, int numSamples)
{
    if (! active)
        return;

    auto pos = position.load();
    const int total = (int) signal.size();
    const int n = juce::jmin (numSamples, total - pos);

    if (n > 0 && buffer.getNumChannels() > 0)
    {
        // 1. What the input heard (it's in the buffer before we write the output).
        const int channel = juce::jmin (inputChannel, buffer.getNumChannels() - 1);
        std::copy_n (buffer.getReadPointer (channel, startSample), n, capture.begin() + pos);
    }

    // 2. The output: the test sound, and nothing else.
    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
    {
        buffer.clear (channel, startSample, numSamples);
        if (n > 0)
            buffer.copyFrom (channel, startSample, signal.data() + pos, n);
    }

    pos += juce::jmax (0, n);
    position = pos;
    if (pos >= total)
    {
        active = false;
        finished = true;
    }
}

LatencyMeasurer::Result LatencyMeasurer::analyse() const
{
    if (! finished)
    {
        Result r;
        r.problem = "The measurement didn't finish.";
        return r;
    }
    return findRoundTrip (starts, click, capture, rate);
}

LatencyMeasurer::Result LatencyMeasurer::findRoundTrip (const std::vector<int>& clickStarts, const std::vector<float>& clickSound,
                                                        const std::vector<float>& capturedIn, double sampleRate)
{
    Result result;

    // Remove rumble and mains hum (a quiet click drowns in it otherwise). The same
    // filter goes on the click we look for, so the match still peaks at the same place.
    const auto highPass = [sampleRate] (const std::vector<float>& in)
    {
        std::vector<float> out (in);
        const float a = std::exp (-2.0f * juce::MathConstants<float>::pi * 300.0f / (float) sampleRate);
        for (int pass = 0; pass < 2; ++pass) // twice: a steeper filter
        {
            float previousIn = 0.0f, previousOut = 0.0f;
            for (auto& sample : out)
            {
                const float filtered = a * (previousOut + sample - previousIn);
                previousIn = sample;
                previousOut = filtered;
                sample = filtered;
            }
        }
        return out;
    };
    const std::vector<float> captured = highPass (capturedIn);
    const std::vector<float> clickSoundFiltered = highPass (clickSound);

    const int maxLag = (int) std::round (maxRoundTripSeconds * sampleRate);
    const int clickLength = (int) clickSound.size();
    const int tolerance = juce::jmax (2, (int) std::round (0.001 * sampleRate)); // 1 ms

    // For each click: slide the click along what came back and find where it
    // matches best. Also note how clear that match is compared with the rest.
    std::vector<int> lags;
    for (int start : clickStarts)
    {
        std::vector<double> match ((size_t) maxLag + 1, 0.0);
        for (int lag = 0; lag <= maxLag; ++lag)
        {
            const int from = start + lag;
            if (from + clickLength > (int) captured.size())
                break;
            double sum = 0.0;
            for (int i = 0; i < clickLength; ++i)
                sum += (double) clickSoundFiltered[(size_t) i] * captured[(size_t) (from + i)];
            match[(size_t) lag] = std::abs (sum);
        }

        const auto best = std::max_element (match.begin(), match.end());
        if (*best <= 0.0)
            continue;

        // Clear enough? The best match must stand well above the typical one.
        std::vector<double> sorted (match);
        std::nth_element (sorted.begin(), sorted.begin() + (long) sorted.size() / 2, sorted.end());
        const double typical = sorted[sorted.size() / 2];
        if (*best < 8.0 * typical)
            continue;

        // A speaker and mic blur the click: the match can peak a little after the
        // sound really starts. Take the EARLIEST strong match just before the peak.
        int lag = (int) std::distance (match.begin(), best);
        const int searchFrom = juce::jmax (0, lag - tolerance * 3);
        for (int l = searchFrom; l < lag; ++l)
            if (match[(size_t) l] > 0.7 * *best) { lag = l; break; }

        lags.push_back (lag);
    }

    for (int lag : lags)
        result.clickMs.push_back (1000.0 * lag / sampleRate);

    if (lags.size() < (size_t) numClicks / 2)
    {
        result.clicksHeard = (int) lags.size();
        result.problem = "BandSketch couldn't hear the clicks clearly.";
        return result;
    }

    // Most clicks must agree (within 1 ms of the middle answer).
    std::vector<int> sortedLags (lags);
    std::sort (sortedLags.begin(), sortedLags.end());
    const int median = sortedLags[sortedLags.size() / 2];
    std::vector<int> agreeing;
    for (int lag : lags)
        if (std::abs (lag - median) <= tolerance)
            agreeing.push_back (lag);

    result.clicksHeard = (int) agreeing.size();
    if (agreeing.size() < (size_t) numClicks / 2 + 1)
    {
        result.problem = "The clicks came back at different times (a noisy room, or echo).";
        return result;
    }

    double sum = 0.0;
    for (int lag : agreeing)
        sum += lag;
    result.roundTripSamples = (int) std::round (sum / (double) agreeing.size());
    result.roundTripMs = 1000.0 * result.roundTripSamples / sampleRate;
    result.ok = true;
    return result;
}
