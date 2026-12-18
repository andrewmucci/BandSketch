// PitchCheck - a small developer tool (not part of the app): checks pitch
// correction on voice-like tones whose pitch we know exactly.
//
//   PitchCheck.exe                          (prints each check; exits 1 if any fails)
//   PitchCheck.exe in.wav out.wav 0.5 [key] (corrects a recording, to listen to;
//                                            key e.g. C, Am, F#; leave out for any note)
//
// The pitch that comes out is measured a different way from how the corrector
// finds it (a fine frequency scan, not YIN), so it isn't marking its own homework.

#include "../Source/PitchCorrector.h"
#include "../Source/PitchDetector.h"
#include "../Source/KeyFinder.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <iostream>
#include <random>

namespace
{
    int failures = 0;
    const double pi = 3.14159265358979323846;

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
        if (! ok) ++failures;
    }

    double cents (double frequency, double reference) { return 1200.0 * std::log2 (frequency / reference); }

    // A voice-like tone: 12 overtones, a 30 ms fade in and out, silence around it.
    // `vibratoCents` wobbles the pitch 5.5 times a second, like a singer.
    std::vector<float> voice (double frequency, double rate, double vibratoCents = 0.0,
                              double silenceBefore = 0.5, double noteSeconds = 2.0, double silenceAfter = 0.5)
    {
        const int total = (int) (rate * (silenceBefore + noteSeconds + silenceAfter));
        std::vector<float> out ((size_t) total, 0.0f);
        const int start = (int) (rate * silenceBefore), length = (int) (rate * noteSeconds);
        const int fade = (int) (rate * 0.03);
        double phase = 0.0;
        for (int i = 0; i < length; ++i)
        {
            const double t = i / rate;
            const double f = frequency * std::pow (2.0, vibratoCents * std::sin (2.0 * pi * 5.5 * t) / 1200.0);
            phase += 2.0 * pi * f / rate;
            double v = 0.0;
            for (int h = 1; h <= 12; ++h)
                v += std::sin (h * phase + 0.7 * h * h) / h;
            const double envelope = juce::jmin (1.0, juce::jmin ((double) i / fade, (double) (length - i) / fade));
            out[(size_t) (start + i)] = (float) (0.2 * v * envelope);
        }
        return out;
    }

    // The fundamental's frequency in a stretch of sound, to a hundredth of a Hz:
    // tries frequencies near the guess and keeps the one that's strongest.
    double measure (const std::vector<float>& x, double rate, double fromSeconds, double seconds, double guess)
    {
        const int start = (int) (fromSeconds * rate), length = (int) (seconds * rate);
        auto strength = [&] (double f)
        {
            double re = 0.0, im = 0.0;
            for (int i = 0; i < length; ++i)
            {
                const double w = 0.5 - 0.5 * std::cos (2.0 * pi * i / (length - 1));
                re += w * x[(size_t) (start + i)] * std::cos (2.0 * pi * f * i / rate);
                im += w * x[(size_t) (start + i)] * std::sin (2.0 * pi * f * i / rate);
            }
            return re * re + im * im;
        };
        double best = guess;
        for (double stepSize : { 0.5, 0.05, 0.005 })
        {
            const double centre = best, range = stepSize * 20.0;
            double bestStrength = -1.0;
            for (double f = (stepSize == 0.5 ? guess * 0.9 : centre - range); f <= (stepSize == 0.5 ? guess * 1.1 : centre + range); f += stepSize)
            {
                const double s = strength (f);
                if (s > bestStrength) { bestStrength = s; best = f; }
            }
        }
        return best;
    }

    double rms (const std::vector<float>& x, double rate, double fromSeconds, double seconds)
    {
        double total = 0.0;
        const int start = (int) (fromSeconds * rate), length = (int) (seconds * rate);
        for (int i = 0; i < length; ++i)
            total += (double) x[(size_t) (start + i)] * x[(size_t) (start + i)];
        return std::sqrt (total / length);
    }

    // When the sound first gets louder than a tenth of its loudest (in seconds).
    double onset (const std::vector<float>& x, double rate)
    {
        float loudest = 0.0f;
        for (float v : x) loudest = juce::jmax (loudest, std::abs (v));
        for (size_t i = 0; i < x.size(); ++i)
            if (std::abs (x[i]) > 0.1f * loudest)
                return i / rate;
        return -1.0;
    }

    double ending (const std::vector<float>& x, double rate)
    {
        float loudest = 0.0f;
        for (float v : x) loudest = juce::jmax (loudest, std::abs (v));
        for (size_t i = x.size(); i-- > 0;)
            if (std::abs (x[i]) > 0.1f * loudest)
                return i / rate;
        return -1.0;
    }

    // The pitch every 10 ms over a stretch (by the tuner's detector), in cents from `reference`.
    std::vector<double> pitchCurve (const std::vector<float>& x, double rate, double fromSeconds, double toSeconds, double reference)
    {
        std::vector<double> curve;
        const int window = (int) (rate * 0.03);
        for (double t = fromSeconds; t < toSeconds; t += 0.01)
        {
            const auto reading = PitchDetector::detect (x.data() + (int) (t * rate), window, rate);
            if (reading.found)
                curve.push_back (cents (reading.frequency, reference));
        }
        return curve;
    }

    void meanAndWobble (const std::vector<double>& curve, double& mean, double& wobble)
    {
        mean = 0.0;
        for (double c : curve) mean += c;
        mean /= juce::jmax ((size_t) 1, curve.size());
        double spread = 0.0;
        for (double c : curve) spread += (c - mean) * (c - mean);
        wobble = std::sqrt (spread / juce::jmax ((size_t) 1, curve.size())) * std::sqrt (2.0); // = the vibrato's depth for a smooth wobble
    }

    std::vector<float> correct (const std::vector<float>& x, double rate, float amount, int keyRoot = -1, bool minor = false)
    {
        PitchCorrector::Settings settings;
        settings.amount = amount;
        settings.keyRoot = keyRoot;
        settings.minorKey = minor;
        return PitchCorrector::correct (x.data(), (int) x.size(), rate, settings);
    }

    // A sung note off by some cents, corrected fully: does it land on the right note,
    // at the same time, as loud as before?
    void checkSnaps (double sung, double expected, double rate, const juce::String& label)
    {
        const auto in = voice (sung, rate);
        const auto out = correct (in, rate, 1.0f);
        const double heard = measure (out, rate, 0.9, 1.0, expected);
        check (out.size() == in.size(), label + ": same length");
        check (std::abs (cents (heard, expected)) < 3.0,
               label + ": sung " + juce::String (cents (sung, expected), 0) + " cents off, now " + juce::String (cents (heard, expected), 1)
                   + " cents (" + juce::String (heard, 2) + " Hz)");
        // The pitch is moved in pieces one wave long, so a note's edges can shift by
        // up to half a wave (4.5 ms on a deep 110 Hz note): far too little to hear.
        const double allowed = juce::jmax (0.003, 0.5 / expected);
        check (std::abs (onset (out, rate) - onset (in, rate)) < allowed && std::abs (ending (out, rate) - ending (in, rate)) < allowed,
               label + ": starts and ends at the same moment (" + juce::String ((onset (out, rate) - onset (in, rate)) * 1000.0, 2) + " ms, "
                   + juce::String ((ending (out, rate) - ending (in, rate)) * 1000.0, 2) + " ms)");
        const double levelChange = 20.0 * std::log10 (rms (out, rate, 0.7, 1.6) / rms (in, rate, 0.7, 1.6));
        check (std::abs (levelChange) < 0.5, label + ": as loud as before (" + juce::String (levelChange, 2) + " dB)");
    }

    int runChecks()
    {
        const double rate = 48000.0;

        std::cout << "Off: the sound is untouched\n";
        {
            const auto in = voice (452.0, rate);
            const auto out = correct (in, rate, 0.0f);
            check (out == in, "amount 0 gives back exactly the same samples");
        }

        std::cout << "Full amount: notes land on the nearest note\n";
        checkSnaps (452.0, 440.0, rate, "A4 sung sharp");
        checkSnaps (430.0, 440.0, rate, "A4 sung flat");
        checkSnaps (440.0, 440.0, rate, "A4 sung in tune");
        checkSnaps (200.0, 196.0, rate, "G3 (a man's low note)");
        checkSnaps (110.8, 110.0, rate, "A2 (a deep bass note)");
        checkSnaps (603.0, 587.33, rate, "D5 (a high note)");
        checkSnaps (452.0, 440.0, 44100.0, "A4 at 44.1 kHz");

        std::cout << "A little: gentle, and the vibrato stays\n";
        {
            // Centre 20 cents sharp, wobbling +/-30 cents.
            const auto in = voice (440.0 * std::pow (2.0, 20.0 / 1200.0), rate, 30.0);
            double inMean, inWobble, lowMean, lowWobble, fullMean, fullWobble;
            meanAndWobble (pitchCurve (in, rate, 0.9, 2.1, 440.0), inMean, inWobble);
            meanAndWobble (pitchCurve (correct (in, rate, 0.3f), rate, 0.9, 2.1, 440.0), lowMean, lowWobble);
            meanAndWobble (pitchCurve (correct (in, rate, 1.0f), rate, 0.9, 2.1, 440.0), fullMean, fullWobble);
            std::cout << "        sung: " << juce::String (inMean, 1) << " cents, vibrato " << juce::String (inWobble, 1)
                      << "  |  30%: " << juce::String (lowMean, 1) << ", vibrato " << juce::String (lowWobble, 1)
                      << "  |  100%: " << juce::String (fullMean, 1) << ", vibrato " << juce::String (fullWobble, 1) << "\n";
            check (std::abs (lowMean) < std::abs (inMean) * 0.6, "30% moves the note towards in tune");
            check (std::abs (lowMean) > 3.0, "30% doesn't snap it all the way");
            check (lowWobble > inWobble * 0.7, "30% keeps most of the vibrato");
            check (std::abs (fullMean) < 3.0, "100% puts it right in tune");
            check (fullWobble < inWobble * 0.35, "100% flattens the vibrato (the robotic sound)");
        }

        std::cout << "Only notes in the key\n";
        {
            const auto in = voice (460.0, rate); // closest to A# (466 Hz), which isn't in C major
            const double anyNote = measure (correct (in, rate, 1.0f), rate, 0.9, 1.0, 466.16);
            const double cMajor = measure (correct (in, rate, 1.0f, 0, false), rate, 0.9, 1.0, 440.0);
            const double fMajor = measure (correct (in, rate, 1.0f, 5, false), rate, 0.9, 1.0, 466.16);
            check (std::abs (cents (anyNote, 466.16)) < 3.0, "any note: goes to A# (" + juce::String (anyNote, 2) + " Hz)");
            check (std::abs (cents (cMajor, 440.0)) < 3.0, "C major: goes to A instead (" + juce::String (cMajor, 2) + " Hz)");
            check (std::abs (cents (fMajor, 466.16)) < 3.0, "F major (has A#/Bb): goes to A# (" + juce::String (fMajor, 2) + " Hz)");
        }

        std::cout << "Not notes: breaths and \"s\" sounds pass through\n";
        {
            std::mt19937 random (7);
            std::normal_distribution<float> noise (0.0f, 0.05f);
            std::vector<float> in ((size_t) (rate * 2.0), 0.0f);
            for (size_t i = (size_t) (rate * 0.5); i < (size_t) (rate * 1.5); ++i)
                in[i] = noise (random);
            const auto out = correct (in, rate, 1.0f);
            double biggestChange = 0.0;
            for (size_t i = 0; i < in.size(); ++i)
                biggestChange = juce::jmax (biggestChange, (double) std::abs (out[i] - in[i]));
            check (biggestChange < 1.0e-5, "noise comes out the same (biggest change " + juce::String (biggestChange, 8) + ")");
        }

        std::cout << "A melody: each note lands, at the same time\n";
        {
            // Four notes, each a bit off, with short gaps (like words).
            const double sung[] = { 262.9, 290.0, 333.0, 388.0 };
            const double expected[] = { 261.63, 293.66, 329.63, 392.0 };
            std::vector<float> in;
            for (double f : sung)
            {
                const auto note = voice (f, rate, 0.0, 0.1, 0.5, 0.05);
                in.insert (in.end(), note.begin(), note.end());
            }
            const auto out = correct (in, rate, 1.0f);
            const double noteLength = 0.65;
            for (int i = 0; i < 4; ++i)
            {
                const double heard = measure (out, rate, i * noteLength + 0.25, 0.25, expected[i]);
                check (std::abs (cents (heard, expected[i])) < 4.0,
                       "note " + juce::String (i + 1) + ": " + juce::String (cents (sung[i], expected[i]), 0) + " -> "
                           + juce::String (cents (heard, expected[i]), 1) + " cents");
            }
            check (std::abs (onset (out, rate) - onset (in, rate)) < 0.002, "first note starts on time");
        }

        std::cout << "Stereo: both sides move together\n";
        {
            const auto left = voice (452.0, rate);
            std::vector<float> right (left.size());
            for (size_t i = 0; i < left.size(); ++i)
                right[i] = 0.5f * left[i]; // the same voice, quieter on the right
            const float* channels[] = { left.data(), right.data() };
            PitchCorrector::Settings settings;
            settings.amount = 1.0f;
            const auto out = PitchCorrector::correctChannels (channels, 2, (int) left.size(), rate, settings);
            double biggestDifference = 0.0;
            for (size_t i = 0; i < left.size(); ++i)
                biggestDifference = juce::jmax (biggestDifference, (double) std::abs (out[1][i] - 0.5f * out[0][i]));
            check (biggestDifference < 1.0e-5, "right side = left side, half as loud (biggest difference " + juce::String (biggestDifference, 8) + ")");
            check (std::abs (cents (measure (out[0], rate, 0.9, 1.0, 440.0), 440.0)) < 3.0, "and it's in tune");
        }

        std::cout << "Song key: names\n";
        {
            bool roundTrip = true;
            for (int key = 0; key < 24; ++key)
                roundTrip = roundTrip && SongKey::fromName (SongKey::name (key)) == key;
            check (roundTrip, "every key's name reads back as the same key");
            check (SongKey::name (13) == "C# minor" && SongKey::shortName (13) == "C#m" && SongKey::name (10) == "Bb major"
                       && SongKey::shortName (8) == "Ab" && SongKey::name (SongKey::notSet).isEmpty(),
                   "spelled the usual way: C# minor (C#m), Bb major, Ab");
            check (SongKey::fromName ("nonsense") == SongKey::notSet, "anything else reads as not set");
        }

        std::cout << "Song key: guessing from notes\n";
        {
            const auto guessFrom = [] (std::initializer_list<std::pair<int, double>> notes)
            {
                KeyFinder finder;
                for (auto [note, length] : notes)
                    finder.addNote (note, length);
                return finder.guess();
            };
            // "Twinkle Twinkle" in C: C C G G A A G, F F E E D D C.
            const auto twinkle = guessFrom ({ { 60, .5 }, { 60, .5 }, { 67, .5 }, { 67, .5 }, { 69, .5 }, { 69, .5 }, { 67, 1 },
                                              { 65, .5 }, { 65, .5 }, { 64, .5 }, { 64, .5 }, { 62, .5 }, { 62, .5 }, { 60, 1 } });
            check (twinkle.key == 0, "a tune in C major: " + SongKey::name (twinkle.key) + " (match " + juce::String (twinkle.match, 2) + ")");

            // A minor: leaning on A, C and E, with the G# that minor tunes use going home.
            const auto minorTune = guessFrom ({ { 57, 1 }, { 60, .5 }, { 64, 1 }, { 62, .5 }, { 60, .5 }, { 59, .5 }, { 56, .5 },
                                                { 57, 1.5 }, { 64, 1 }, { 65, .5 }, { 64, .5 }, { 62, .5 }, { 60, .5 }, { 59, .5 }, { 57, 2 } });
            check (minorTune.key == 21, "a tune in A minor: " + SongKey::name (minorTune.key) + " (match " + juce::String (minorTune.match, 2) + ")");

            // E major's scale and chords, from a "piano track".
            const auto eMajor = guessFrom ({ { 64, 2 }, { 68, 1 }, { 71, 1.5 }, { 66, .5 }, { 69, 1 }, { 73, .5 }, { 75, .5 },
                                             { 76, 2 }, { 71, 1 }, { 63, .5 }, { 64, 2 } });
            check (eMajor.key == 4, "chords in E major: " + SongKey::name (eMajor.key));

            check (guessFrom ({ { 60, 0.5 } }).key == SongKey::notSet, "half a second of one note: too little to say");
        }

        std::cout << "Song key: guessing from a sung recording\n";
        {
            // Sung notes of E minor: E G B A G F# E (a few seconds).
            std::vector<float> sung;
            for (double f : { 329.63, 392.0, 493.88, 440.0, 392.0, 369.99, 329.63, 246.94, 329.63 })
            {
                const auto note = voice (f, rate, 0.0, 0.05, 0.45, 0.05);
                sung.insert (sung.end(), note.begin(), note.end());
            }
            KeyFinder finder;
            finder.addRecording (sung.data(), (int) sung.size(), rate);
            const auto guess = finder.guess();
            check (guess.key == 16 || (guess.closeCall && guess.runnerUp == 16),
                   "an E minor tune: " + SongKey::name (guess.key) + (guess.closeCall ? " or " + SongKey::name (guess.runnerUp) : juce::String())
                       + " (" + juce::String (finder.getTotalSeconds(), 1) + " s of notes heard)");

            std::mt19937 random (3);
            std::normal_distribution<float> noise (0.0f, 0.1f);
            std::vector<float> drums ((size_t) (rate * 4.0));
            for (auto& v : drums) v = noise (random);
            KeyFinder noiseFinder;
            noiseFinder.addRecording (drums.data(), (int) drums.size(), rate);
            check (noiseFinder.guess().key == SongKey::notSet, "noise (like drums): no key");
        }

        std::cout << (failures == 0 ? "All checks passed.\n" : juce::String (failures) + " check(s) FAILED.\n");
        return failures == 0 ? 0 : 1;
    }

    int correctFile (const juce::File& inFile, const juce::File& outFile, float amount, const juce::String& key)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (inFile));
        if (reader == nullptr)
        {
            std::cout << "Can't read " << inFile.getFullPathName() << "\n";
            return 1;
        }

        const int length = (int) reader->lengthInSamples, channels = (int) reader->numChannels;
        juce::AudioBuffer<float> buffer (channels, length);
        reader->read (&buffer, 0, length, 0, true, true);

        PitchCorrector::Settings settings;
        settings.amount = amount;
        if (key.isNotEmpty())
        {
            static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            settings.minorKey = key.endsWithChar ('m');
            const auto root = settings.minorKey ? key.dropLastCharacters (1) : key;
            for (int i = 0; i < 12; ++i)
                if (root == names[i])
                    settings.keyRoot = i;
        }

        const auto started = juce::Time::getMillisecondCounterHiRes();
        std::vector<PitchCorrector::PitchPoint> points;
        for (int c = 0; c < channels; ++c)
        {
            auto out = PitchCorrector::correct (buffer.getReadPointer (c), length, reader->sampleRate, settings, c == 0 ? &points : nullptr);
            buffer.copyFrom (c, 0, out.data(), length);
        }
        const auto seconds = (juce::Time::getMillisecondCounterHiRes() - started) / 1000.0;

        int voiced = 0;
        double totalMove = 0.0;
        for (const auto& p : points)
            if (p.voiced) { ++voiced; totalMove += std::abs (p.shift); }
        std::cout << juce::String (length / reader->sampleRate, 1) << " s of sound corrected in " << juce::String (seconds, 2)
                  << " s. Singing found in " << juce::String (100.0 * voiced / juce::jmax ((size_t) 1, points.size()), 0)
                  << "% of it; average move " << juce::String (voiced > 0 ? 100.0 * totalMove / voiced : 0.0, 1) << " cents.\n";

        outFile.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream (outFile.createOutputStream());
        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                       .withSampleRate (reader->sampleRate)
                                                       .withNumChannels (channels)
                                                       .withBitsPerSample (24));
        if (writer == nullptr)
        {
            std::cout << "Can't write " << outFile.getFullPathName() << "\n";
            return 1;
        }
        writer->writeFromAudioSampleBuffer (buffer, 0, length);
        return 0;
    }
}

// PitchCheck.exe key a.wav b.wav ...: the key those recordings suggest.
int guessKey (int argc, char** argv)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    KeyFinder finder;
    for (int i = 2; i < argc; ++i)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (juce::File (juce::String::fromUTF8 (argv[i]))));
        if (reader == nullptr) { std::cout << "Can't read " << argv[i] << "\n"; return 1; }
        juce::AudioBuffer<float> buffer ((int) reader->numChannels, (int) reader->lengthInSamples);
        reader->read (&buffer, 0, buffer.getNumSamples(), 0, true, true);
        finder.addRecording (buffer.getReadPointer (0), buffer.getNumSamples(), reader->sampleRate);
    }
    const auto guess = finder.guess();
    std::cout << juce::String (finder.getTotalSeconds(), 1) << " s of notes. Sounds like " << SongKey::name (guess.key)
              << " (match " << juce::String (guess.match, 2) << "); next best " << SongKey::name (guess.runnerUp)
              << " (" << juce::String (guess.runnerUpMatch, 2) << ")" << (guess.closeCall ? ", a close call" : "") << "\n";
    return 0;
}

int main (int argc, char** argv)
{
    if (argc >= 3 && juce::String (argv[1]) == "key")
        return guessKey (argc, argv);
    if (argc >= 4)
        return correctFile (juce::File (juce::String::fromUTF8 (argv[1])), juce::File (juce::String::fromUTF8 (argv[2])),
                            (float) juce::String (argv[3]).getDoubleValue(), argc >= 5 ? juce::String (argv[4]) : juce::String());
    return runChecks();
}
