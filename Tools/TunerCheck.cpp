// TunerCheck - a small developer tool (not part of the app): feeds the tuner's
// pitch detector notes we know the exact pitch of, and checks what it hears.
//
//   TunerCheck.exe     (prints each check; exits 1 if any fails)

#include "../Source/PitchDetector.h"
#include <cmath>
#include <iostream>

namespace
{
    int failures = 0;
    const double pi = 3.14159265358979323846;

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
        if (! ok) ++failures;
    }

    // A plucked-string-like sound: lots of overtones, the 2nd louder than the
    // fundamental (like a guitar's low strings), all fading away.
    std::vector<float> pluck (double frequency, double rate, double seconds, double startAt = 0.0)
    {
        std::vector<float> out ((size_t) (rate * seconds));
        const double amps[] = { 0.5, 0.9, 0.45, 0.3, 0.25, 0.15, 0.1, 0.08 };
        for (size_t i = 0; i < out.size(); ++i)
        {
            const double t = startAt + i / rate;
            double v = 0.0;
            for (int h = 0; h < 8; ++h)
                v += amps[h] * std::sin (2.0 * pi * frequency * (h + 1) * t + h) * std::exp (-t * (1.0 + h));
            out[i] = (float) (0.25 * v);
        }
        return out;
    }

    double centsOff (double heard, double actual) { return 1200.0 * std::log2 (heard / actual); }
}

int main()
{
    struct String { const char* name; double hz; };
    const String strings[] = { { "low E", 82.41 }, { "A", 110.0 }, { "D", 146.83 }, { "G", 196.0 }, { "B", 246.94 }, { "high E", 329.63 } };

    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        std::cout << "At " << rate << " Hz, through the live path (pushSamples + analyse):\n";
        for (const auto& s : strings)
        {
            for (double detune : { 0.0, -12.0, 7.0 })
            {
                const double actual = s.hz * std::pow (2.0, detune / 1200.0);
                PitchDetector detector;
                detector.prepare (rate);
                const auto sound = pluck (actual, rate, 0.5, 0.2);
                for (size_t i = 0; i < sound.size(); i += 480)
                    detector.pushSamples (sound.data() + i, (int) std::min<size_t> (480, sound.size() - i));
                const auto r = detector.analyse();
                const double off = r.found ? centsOff (r.frequency, actual) : 999.0;
                const int nearest = (int) std::round (PitchDetector::frequencyToNote (r.frequency));
                check (r.found && std::abs (off) < 1.0 && PitchDetector::noteName (nearest) == juce::String (s.name).getLastCharacters (1).toUpperCase(),
                       juce::String (s.name) + (detune == 0.0 ? "" : " detuned " + juce::String (detune) + " cents")
                           + ": heard " + juce::String (r.frequency, 2) + " Hz (" + juce::String (off, 2) + " cents off)");
            }
        }
    }

    std::cout << "Higher up the neck, and a sine wave:\n";
    {
        const auto r = PitchDetector::detect (pluck (659.26, 48000.0, 0.085, 0.1).data(), 4080, 48000.0);
        check (r.found && std::abs (centsOff (r.frequency, 659.26)) < 1.0, "high E 12th fret (659 Hz): " + juce::String (r.frequency, 2));
        std::vector<float> sine (4080);
        for (size_t i = 0; i < sine.size(); ++i) sine[i] = 0.3f * (float) std::sin (2.0 * pi * 440.0 * i / 48000.0);
        const auto s = PitchDetector::detect (sine.data(), (int) sine.size(), 48000.0);
        check (s.found && std::abs (centsOff (s.frequency, 440.0)) < 0.5, "pure A 440: " + juce::String (s.frequency, 2));
    }

    std::cout << "Things that aren't one note:\n";
    {
        std::vector<float> quiet (4080, 0.0f);
        check (! PitchDetector::detect (quiet.data(), 4080, 48000.0).found, "silence: no note");
        juce::Random random (42);
        std::vector<float> noise (4080);
        for (auto& v : noise) v = 0.2f * (random.nextFloat() * 2.0f - 1.0f);
        check (! PitchDetector::detect (noise.data(), 4080, 48000.0).found, "hiss/noise: no note");
    }

    std::cout << "Note names:\n";
    check (PitchDetector::noteName (40) == "E" && PitchDetector::noteName (45) == "A" && PitchDetector::noteName (66) == "F#",
           "40 = E, 45 = A, 66 = F#");

    std::cout << (failures == 0 ? "All checks passed.\n" : "Some checks FAILED.\n");
    return failures == 0 ? 0 : 1;
}
