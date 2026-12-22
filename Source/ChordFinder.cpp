#include "ChordFinder.h"

namespace
{
    constexpr double lowest = 65.0, highest = 1400.0; // Hz: where chords live (a bit below a guitar's low E, up to its high notes)
    constexpr double bassBelow = 175.0;
    constexpr int lowestBassNote = 52;                // keyboard notes below this (E3) count as bass

    int wrap (int note) { return ((note % 12) + 12) % 12; }

    template <typename Notes> double total (const Notes& notes)
    {
        double sum = 0.0;
        for (const double n : notes)
            sum += n;
        return sum;
    }
}

double ChordFinder::addAudio (const float* x, int numSamples, double samplesPerBeat, double rate, double startBeat)
{
    if (numSamples <= 0 || samplesPerBeat <= 0.0 || rate <= 0.0)
        return 0.0;

    // About a third of a second at a time: long enough to tell a low E from an F.
    const int order = rate > 60000.0 ? 15 : 14, size = 1 << order;
    juce::dsp::FFT fft (order);
    juce::dsp::WindowingFunction<float> window ((size_t) size, juce::dsp::WindowingFunction<float>::hann, false);
    std::vector<float> data ((size_t) size * 2);

    // Quiet moments (hiss, the ring of the last chord) shouldn't count as much as playing.
    double loudest = 0.0;
    std::vector<std::pair<size_t, Beat>> heard;
    std::vector<double> loudness, chordLike, low;

    for (size_t b = 0; b < beats.size(); ++b)
    {
        const double middle = ((double) b + 0.5 - startBeat) * samplesPerBeat;
        const auto from = (juce::int64) (middle - size / 2);
        if (middle < 0.0 || middle >= numSamples)
            continue;

        std::fill (data.begin(), data.end(), 0.0f);
        double power = 0.0;
        for (int i = 0; i < size; ++i)
            if (const auto at = from + i; at >= 0 && at < numSamples)
            {
                data[(size_t) i] = x[at];
                power += (double) x[at] * x[at];
            }
        const double level = std::sqrt (power / size);
        if (level < 1.0e-4)
            continue;

        window.multiplyWithWindowingTable (data.data(), (size_t) size);
        fft.performFrequencyOnlyForwardTransform (data.data(), true);

        Beat beat;
        const double width = rate / size;
        for (int bin = juce::jmax (2, (int) (lowest / width)); bin * width < highest && bin < size / 2 - 1; ++bin)
        {
            const double a = data[(size_t) bin - 1], m = data[(size_t) bin], c = data[(size_t) bin + 1];
            if (m < a || m <= c)
                continue; // only the peaks: each one is a note, or an overtone of one
            const double bend = a - 2.0 * m + c, exact = (bin + (bend < 0.0 ? 0.5 * (a - c) / bend : 0.0)) * width;
            const double note = 69.0 + 12.0 * std::log2 (exact / 440.0), nearest = std::round (note);
            const double inTune = 1.0 - juce::jmin (1.0, std::abs (note - nearest) * 1.4);
            // Higher sounds are mostly overtones, so they count for less.
            beat.notes[(size_t) wrap ((int) nearest)] += m * inTune * juce::jmin (1.0, 500.0 / exact);
            if (exact < bassBelow)
                beat.bass[(size_t) wrap ((int) nearest)] += m * inTune;
        }
        // A chord has three different notes, all clearly there. A voice has one (and its overtones).
        double best = 0.0, sum = total (beat.notes);
        const double most = *std::max_element (beat.notes.begin(), beat.notes.end());
        for (size_t root = 0; root < 12 && most > 0.0; ++root)
            for (const size_t third : { 3, 4 })
                best = juce::jmax (best, juce::jmin (beat.notes[root], beat.notes[(root + third) % 12], beat.notes[(root + 7) % 12]) / most);
        chordLike.push_back (best);
        low.push_back (sum > 0.0 ? total (beat.bass) / sum : 0.0);
        heard.emplace_back (b, beat);
        loudness.push_back (level);
        loudest = juce::jmax (loudest, level);
    }

    if (heard.empty())
        return 0.0;
    const auto middleOf = [] (std::vector<double> values)
    {
        std::nth_element (values.begin(), values.begin() + (long) values.size() / 2, values.end());
        return values[values.size() / 2];
    };
    const double chordness = middleOf (chordLike), lowness = middleOf (low);
    // (Measured: a strummed guitar about 0.5, singers 0.11 to 0.17. A bass plays single notes too, but they're the chord's root.)
    // (Only a real bass counts as the bass: a guitar's lowest string often isn't the chord's root.)
    const bool isBass = lowness > 0.6;
    const double weight = isBass ? 1.0 : juce::jlimit (0.03, 1.0, (chordness - 0.2) / 0.12);

    // Every track that plays chords counts the same, however loud it was recorded.
    for (size_t i = 0; i < heard.size(); ++i)
    {
        const double importance = weight * juce::jmin (1.0, loudness[i] / (0.15 * loudest));
        auto& to = beats[heard[i].first];
        const double notes = total (heard[i].second.notes), bass = total (heard[i].second.bass);
        for (size_t n = 0; n < 12; ++n)
        {
            if (notes > 0.0) to.notes[n] += importance * heard[i].second.notes[n] / notes;
            if (isBass && bass > 0.0) to.bass[n] += importance * heard[i].second.bass[n] / bass;
        }
    }
    return weight;
}

void ChordFinder::addNote (int note, double startBeat, double length)
{
    const double end = startBeat + length;
    for (int b = juce::jmax (0, (int) std::floor (startBeat)); b < (int) beats.size() && b < end; ++b)
    {
        const double share = juce::jmin (end, b + 1.0) - juce::jmax (startBeat, (double) b);
        if (share <= 0.0)
            continue;
        auto& beat = beats[(size_t) b];
        beat.notes[(size_t) wrap (note)] += 0.35 * share;
        if (note < lowestBassNote)
            beat.bass[(size_t) wrap (note)] += share;
    }
}

std::vector<ChordFinder::Chord> ChordFinder::find (int key, int beatsPerBar, const std::vector<double>& barStarts) const
{
    std::vector<Chord> result;
    constexpr int numChords = 24; // 0-11 major, 12-23 minor
    const size_t count = beats.size();

    // The key's own chords are likelier (in C major: C, Dm, Em, F, G, Am).
    std::array<double, numChords> belongs {};
    if (key >= 0 && key < 24)
    {
        const int home = key >= 12 ? (key + 3) % 12 : key; // (A minor's chords are C major's)
        for (const int step : { 0, 5, 7 })
            belongs[(size_t) wrap (home + step)] = 0.12;
        for (const int step : { 2, 4, 9 })
            belongs[(size_t) (12 + wrap (home + step))] = 0.09; // (a little less: they share two notes with a major one)
        if (key >= 12)
            belongs[(size_t) wrap (key + 7)] = 0.09; // minor songs often use a major fifth chord
    }

    // How well every chord fits every beat. The contrast is how much that counts against staying
    // on the same chord: tuned on a real strummed song with short chords (two or three beats).
    constexpr double contrast = 2.0;
    std::vector<std::array<double, numChords>> fits (count);
    bool anything = false;
    for (size_t b = 0; b < count; ++b)
    {
        fits[b].fill (0.0);
        const double sum = total (beats[b].notes), bass = total (beats[b].bass);
        if (sum < 0.05)
            continue; // nothing playing: whatever chord was there stays
        anything = true;
        double length = 0.0;
        for (const double n : beats[b].notes)
            length += n * n;
        length = std::sqrt (length);
        for (int c = 0; c < numChords; ++c)
        {
            const auto root = (size_t) (c % 12), third = (size_t) ((c + (c >= 12 ? 3 : 4)) % 12), fifth = (size_t) ((c + 7) % 12);
            const auto& n = beats[b].notes;
            double fit = (n[root] + 0.85 * n[third] + 0.9 * n[fifth]) / (length * 1.589); // 1 = exactly this chord
            if (bass > 0.0)
                fit += 0.25 * beats[b].bass[root] / bass;
            fits[b][(size_t) c] = juce::jmin (1.0, sum * 2.0) * (contrast * fit + belongs[(size_t) c]);
        }
    }
    if (! anything)
        return result;

    // The most likely path: every change costs a bit, least at the start of a bar.
    std::vector<std::array<int, numChords>> cameFrom (count);
    std::array<double, numChords> score = fits[0];
    for (size_t b = 1; b < count; ++b)
    {
        int sinceBar = (int) b;
        for (const double start : barStarts)
            if (const int whole = juce::roundToInt (start); whole <= (int) b)
                sinceBar = juce::jmin (sinceBar, (int) b - whole);
        const int inBar = sinceBar % juce::jmax (1, beatsPerBar);
        const double cost = inBar == 0 ? 0.25 : (beatsPerBar % 2 == 0 && inBar == beatsPerBar / 2 ? 0.35 : 0.55);
        int best = 0;
        for (int c = 1; c < numChords; ++c)
            if (score[(size_t) c] > score[(size_t) best])
                best = c;
        auto next = score;
        for (int c = 0; c < numChords; ++c)
        {
            const bool change = score[(size_t) best] - cost > score[(size_t) c];
            cameFrom[b][(size_t) c] = change ? best : c;
            next[(size_t) c] = (change ? score[(size_t) best] - cost : score[(size_t) c]) + fits[b][(size_t) c];
        }
        score = next;
    }

    std::vector<int> path (count);
    path.back() = (int) (std::max_element (score.begin(), score.end()) - score.begin());
    for (size_t b = count; --b > 0;)
        path[b - 1] = cameFrom[b][(size_t) path[b]];
    for (size_t b = 0; b < count; ++b)
        if (b == 0 || path[b] != path[b - 1])
            result.push_back ({ (double) b, path[b] % 12, path[b] >= 12 });
    return result;
}

const ChordFinder::Chord* ChordFinder::at (const std::vector<Chord>& chords, double beat)
{
    const Chord* found = nullptr;
    for (const auto& c : chords)
        if (c.startBeat <= beat + 1.0e-6)
            found = &c;
    return found;
}
