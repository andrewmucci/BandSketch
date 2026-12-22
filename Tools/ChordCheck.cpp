// ChordCheck - a small developer tool (not part of the app): checks that ChordFinder
// hears the right chords.
//
//   ChordCheck.exe                                       made-up songs with known chords
//   ChordCheck.exe <bpm> <start beat> <key> <bar starts, e.g. 40,110 or -> <wav>...   prints the chords in real recordings

#include "../Source/ChordFinder.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>

namespace
{
    constexpr double rate = 48000.0;
    int failures = 0;
    struct Part { int root; bool minor; int beats; };
    using Song = std::vector<Part>;

    juce::String name (int root, bool minor)
    {
        static const char* names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return juce::String (names[root]) + (minor ? "m" : "");
    }

    int lengthOf (const Song& song) { int n = 0; for (const auto& p : song) n += p.beats; return n; }

    // A strummed guitar: six strings, each with its overtones, dying away; a bit of noise; perhaps out of tune.
    std::vector<float> strum (const Song& song, double spb, double cents, double noise, bool passingNotes)
    {
        std::vector<float> out ((size_t) (lengthOf (song) * spb), 0.0f);
        juce::Random random (7);
        int beat = 0;
        for (const auto& p : song)
            for (int b = 0; b < p.beats; ++b, ++beat)
            {
                std::vector<int> strings;
                for (int n = 40; n <= 67 && strings.size() < 6; ++n)
                    if (ChordFinder::Chord { 0.0, p.root, p.minor }.contains (n) && (strings.empty() ? n % 12 == p.root : n - strings.back() >= 3))
                        strings.push_back (n);
                if (passingNotes && b % 4 == 3)
                    strings.push_back (72 + (p.root + 2) % 12); // a melody note that isn't in the chord
                for (const int n : strings)
                    for (int h = 1; h <= 6; ++h)
                    {
                        const double f = 440.0 * std::pow (2.0, (n - 69 + cents / 100.0) / 12.0) * h, phase = random.nextDouble() * 6.28;
                        for (int i = 0; i < (int) spb && beat * spb + i < (double) out.size(); ++i)
                            out[(size_t) (beat * spb) + (size_t) i] += (float) (0.05 / h * std::exp (-2.5 * i / rate) * std::sin (6.283185307 * f * i / rate + phase));
                    }
            }
        for (auto& s : out)
            s += (float) (noise * (random.nextDouble() * 2.0 - 1.0));
        return out;
    }

    double percentRight (const std::vector<ChordFinder::Chord>& found, const Song& song)
    {
        int right = 0, beat = 0;
        for (const auto& p : song)
            for (int b = 0; b < p.beats; ++b, ++beat)
                if (const auto* c = ChordFinder::at (found, beat))
                    right += c->root == p.root && c->minor == p.minor;
        return 100.0 * right / juce::jmax (1, beat);
    }

    void check (const char* what, const std::vector<ChordFinder::Chord>& found, const Song& song, double needed)
    {
        const double percent = percentRight (found, song);
        std::cout << (percent >= needed ? "  ok    " : "  FAIL  ") << what << ": " << juce::String (percent, 0) << "% of beats right\n";
        if (percent < needed)
        {
            ++failures;
            for (const auto& c : found) std::cout << " " << c.startBeat << ":" << name (c.root, c.minor);
            std::cout << "\n";
        }
    }

    Song operator* (const Song& song, int times)
    {
        Song all;
        for (int i = 0; i < times; ++i) all.insert (all.end(), song.begin(), song.end());
        return all;
    }

    std::vector<ChordFinder::Chord> listen (const Song& song, double bpm, int key, double cents = 0.0, double noise = 0.002, bool passing = false, int perBar = 4)
    {
        const double spb = rate * 60.0 / bpm;
        const auto sound = strum (song, spb, cents, noise, passing);
        ChordFinder finder (lengthOf (song));
        finder.addAudio (sound.data(), (int) sound.size(), spb, rate, 0.0);
        return finder.find (key, perBar);
    }
}

int main (int argc, char** argv)
{
    if (argc > 5)
    {
        const double bpm = std::atof (argv[1]), start = std::atof (argv[2]);
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        ChordFinder finder (240);
        for (int i = 5; i < argc; ++i)
        {
            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (juce::File (juce::String::fromUTF8 (argv[i]))));
            if (reader == nullptr) { std::cout << "Can't open " << argv[i] << "\n"; return 1; }
            juce::AudioBuffer<float> audio (1, (int) reader->lengthInSamples);
            reader->read (&audio, 0, audio.getNumSamples(), 0, true, false);
            finder.addAudio (audio.getReadPointer (0), audio.getNumSamples(), reader->sampleRate * 60.0 / bpm, reader->sampleRate, start);
        }
        std::vector<double> barStarts;
        for (const auto& t : juce::StringArray::fromTokens (argv[4], ",", ""))
            barStarts.push_back (t.getDoubleValue());
        for (const auto& c : finder.find (std::atoi (argv[3]), 4, barStarts))
            std::cout << c.startBeat << ":" << name (c.root, c.minor) << " ";
        std::cout << "\n";
        return 0;
    }

    const Song pop = Song { { 0, false, 4 }, { 7, false, 4 }, { 9, true, 4 }, { 5, false, 4 } } * 3;          // C G Am F
    const Song sad = Song { { 9, true, 4 }, { 5, false, 4 }, { 2, true, 4 }, { 4, false, 4 } } * 3;           // Am F Dm E
    const Song quick = Song { { 7, false, 2 }, { 2, false, 2 }, { 4, true, 2 }, { 0, false, 2 } } * 4;        // G D Em C, two beats each
    const Song odd = Song { { 2, false, 4 }, { 9, false, 6 }, { 7, false, 4 }, { 2, false, 6 } } * 2;         // changes halfway through bars
    const Song waltz = Song { { 5, false, 3 }, { 10, false, 3 }, { 0, false, 3 }, { 5, false, 3 } } * 3;      // F Bb C F in 3/4

    std::cout << "Strummed guitar:\n";
    check ("a pop song in C", listen (pop, 120, 0), pop, 95);
    check ("the same, with no key set", listen (pop, 120, -1), pop, 90);
    check ("a sad song in A minor", listen (sad, 90, 21), sad, 95);
    check ("fast (170), two chords a bar", listen (quick, 170, 7), quick, 85);
    check ("chords that change halfway through a bar", listen (odd, 149, 2), odd, 90);
    check ("a waltz", listen (waltz, 100, 5, 0.0, 0.002, false, 3), waltz, 95);
    check ("a guitar 20 cents flat", listen (pop, 120, 0, -20.0), pop, 90);
    check ("a noisy recording", listen (pop, 120, 0, 0.0, 0.05), pop, 90);
    check ("melody notes that aren't in the chord", listen (pop, 120, 0, 0.0, 0.002, true), pop, 95);

    std::cout << "Keyboard notes:\n";
    {
        ChordFinder piano (lengthOf (pop)), bassOnly (lengthOf (pop));
        int beat = 0;
        for (const auto& p : pop)
        {
            for (const int above : { 0, p.minor ? 3 : 4, 7 }) piano.addNote (60 + p.root + above, beat, p.beats);
            bassOnly.addNote (36 + p.root, beat, p.beats);
            beat += p.beats;
        }
        check ("piano chords", piano.find (0, 4), pop, 100);
        check ("just a bass line, in a known key", bassOnly.find (0, 4), pop, 95);
    }

    std::cout << "With a singer on another track:\n";
    {
        // A voice wandering up and down the scale, much louder than the guitar.
        const double spb = 24000.0;
        const auto guitar = strum (pop, spb, 0.0, 0.002, false);
        std::vector<float> voice (guitar.size(), 0.0f);
        const int scale[] { 62, 64, 65, 67, 69, 71, 72, 71, 69, 65, 64, 60, 59 };
        for (size_t i = 0; i < voice.size(); ++i)
        {
            const double f = 440.0 * std::pow (2.0, (scale[(size_t) (i / spb * 1.5) % 13] - 69) / 12.0), t = i / rate;
            for (int h = 1; h <= 5; ++h)
                voice[i] += (float) (0.3 / h * std::sin (6.283185307 * f * h * t));
        }
        ChordFinder finder (lengthOf (pop));
        const double g = finder.addAudio (guitar.data(), (int) guitar.size(), spb, rate, 0.0), v = finder.addAudio (voice.data(), (int) voice.size(), spb, rate, 0.0);
        check ("the guitar's chords, not the singer's notes", finder.find (0, 4), pop, 95);
        const bool ok = g > 0.9 && v < 0.1;
        std::cout << (ok ? "  ok    " : "  FAIL  ") << "tells a guitar from a singer\n";
        failures += ! ok;
    }

    std::cout << "Nothing to go on:\n";
    {
        const std::vector<float> silence (48000 * 8, 0.0f);
        ChordFinder finder (16);
        finder.addAudio (silence.data(), (int) silence.size(), 24000.0, rate, 0.0);
        const bool ok = finder.find (0, 4).empty() && ChordFinder (0).find (0, 4).empty();
        std::cout << (ok ? "  ok    " : "  FAIL  ") << "silence, or an empty song, has no chords\n";
        failures += ! ok;
    }

    std::cout << (failures == 0 ? "All checks passed.\n" : "Some checks FAILED.\n");
    return failures == 0 ? 0 : 1;
}
