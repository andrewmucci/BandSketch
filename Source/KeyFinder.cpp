#include "KeyFinder.h"
#include "PitchCorrector.h"
#include <cmath>
#include <numeric>

void KeyFinder::addNote (int note, double length)
{
    if (length > 0.0)
        seconds[(size_t) (((note % 12) + 12) % 12)] += length;
}

void KeyFinder::addRecording (const float* samples, int numSamples, double sampleRate)
{
    const auto points = PitchCorrector::followPitch (samples, numSamples, sampleRate);
    const double each = points.size() > 1 ? points[1].seconds - points[0].seconds : 0.005;
    for (const auto& point : points)
        if (point.voiced)
            addNote ((int) std::lround (point.note), each);
}

double KeyFinder::getTotalSeconds() const
{
    return std::accumulate (seconds.begin(), seconds.end(), 0.0);
}

KeyFinder::Guess KeyFinder::guess() const
{
    Guess result;
    if (getTotalSeconds() < 2.0) // a couple of seconds of notes, at least
        return result;

    // How much each note of a key is used, from its home note up (Krumhansl & Kessler, 1982).
    static const double majorShape[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double minorShape[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };

    // How alike two lists of 12 are (correlation: 1 = the same shape, 0 = unrelated).
    const auto likeness = [] (const double* a, const double* b)
    {
        double meanA = 0.0, meanB = 0.0;
        for (int i = 0; i < 12; ++i) { meanA += a[i] / 12.0; meanB += b[i] / 12.0; }
        double together = 0.0, spreadA = 0.0, spreadB = 0.0;
        for (int i = 0; i < 12; ++i)
        {
            together += (a[i] - meanA) * (b[i] - meanB);
            spreadA += (a[i] - meanA) * (a[i] - meanA);
            spreadB += (b[i] - meanB) * (b[i] - meanB);
        }
        return spreadA > 0.0 && spreadB > 0.0 ? together / std::sqrt (spreadA * spreadB) : 0.0;
    };

    result.match = result.runnerUpMatch = -2.0;
    for (int key = 0; key < 24; ++key)
    {
        double shape[12];
        const double* profile = SongKey::isMinor (key) ? minorShape : majorShape;
        for (int note = 0; note < 12; ++note)
            shape[note] = profile[((note - SongKey::root (key)) % 12 + 12) % 12];

        const double match = likeness (seconds.data(), shape);
        if (match > result.match)
        {
            result.runnerUp = result.key;
            result.runnerUpMatch = result.match;
            result.key = key;
            result.match = match;
        }
        else if (match > result.runnerUpMatch)
        {
            result.runnerUp = key;
            result.runnerUpMatch = match;
        }
    }

    if (result.match < 0.3) // nothing fits: maybe it's all drums or noise
        result.key = result.runnerUp = SongKey::notSet;
    else
        result.closeCall = result.match - result.runnerUpMatch < 0.08;
    return result;
}
