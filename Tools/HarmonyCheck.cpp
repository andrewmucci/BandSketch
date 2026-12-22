// HarmonyCheck - a small developer tool (not part of the app): checks that harmonies
// (see Harmony.h) sing the right notes, in tune and in time.
//
//   HarmonyCheck.exe     (prints each check; exits 1 if any fails)

#include "../Source/Harmony.h"
#include "../Source/PitchCorrector.h"
#include <iostream>

namespace
{
    constexpr double rate = 44100.0, spb = rate * 0.5; // 120 bpm
    int failures = 0;
    using Voice = Harmony::Voice;
    using Chords = std::vector<ChordFinder::Chord>;

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
        failures += ! ok;
    }

    struct Sung { int note; double beats; }; // note 0 = a rest, -1 = an "s"

    // A voice: a buzz with overtones, vibrato, and a pitch that's a bit off, as people sing.
    std::vector<float> voice (const std::vector<Sung>& tune, double centsOff = 15.0)
    {
        std::vector<float> out;
        juce::Random random (3);
        double phase = 0.0;
        for (const auto& s : tune)
        {
            const int length = (int) (s.beats * spb);
            for (int i = 0; i < length; ++i)
            {
                const double t = i / rate, edge = juce::jmin (1.0, i / 600.0, (length - i) / 600.0);
                if (s.note <= 0) { out.push_back (s.note < 0 ? (float) (0.1 * edge * (random.nextDouble() * 2.0 - 1.0)) : 0.0f); continue; }
                const double pitch = s.note + centsOff / 100.0 + 0.2 * std::sin (6.283185 * 5.5 * t);
                phase += 440.0 * std::pow (2.0, (pitch - 69.0) / 12.0) / rate;
                double x = 0.0;
                for (int h = 1; h <= 10; ++h)
                    x += std::sin (6.283185307 * h * phase) / h;
                out.push_back ((float) (0.15 * edge * x));
            }
        }
        return out;
    }

    Harmony::Settings settingsFor (int key, Chords chords = {})
    {
        Harmony::Settings s;
        s.key = key;
        s.chords = std::move (chords);
        s.samplesPerBeat = spb;
        return s;
    }

    std::vector<float> sing (const std::vector<float>& x, const Harmony::Settings& s, Voice v, std::vector<Harmony::Note>* notes = nullptr)
    {
        const float* channel = x.data();
        return Harmony::sing (&channel, 1, (int) x.size(), rate, s, v, notes).front();
    }

    // The note heard in the middle of each beat range (0 = none), measured from the sound itself.
    double heardAt (const std::vector<PitchCorrector::PitchPoint>& points, double beat)
    {
        std::vector<double> notes;
        for (const auto& p : points)
            if (p.voiced && std::abs (p.seconds * rate / spb - beat) < 0.2)
                notes.push_back (p.note);
        if (notes.empty())
            return 0.0;
        std::sort (notes.begin(), notes.end());
        return notes[notes.size() / 2];
    }

    void checkNotes (const char* what, const std::vector<Sung>& tune, const Harmony::Settings& s, Voice v, const std::vector<int>& wanted)
    {
        const auto out = sing (voice (tune), s, v);
        const auto points = PitchCorrector::followPitch (out.data(), (int) out.size(), rate);
        double beat = 0.0;
        juce::String heard;
        bool ok = true;
        for (size_t i = 0; i < tune.size(); beat += tune[i].beats, ++i)
        {
            const double note = heardAt (points, beat + tune[i].beats / 2);
            ok = ok && std::abs (note - wanted[i]) < 0.3;
            heard << " " << juce::String (note, 1);
        }
        check (ok, juce::String (what) + (ok ? juce::String() : "  heard:" + heard));
    }

    double loudness (const std::vector<float>& x, double fromBeat, double toBeat)
    {
        double sum = 0.0;
        for (size_t i = (size_t) (fromBeat * spb); i < (size_t) (toBeat * spb); ++i)
            sum += x[i] * x[i];
        return std::sqrt (sum / ((toBeat - fromBeat) * spb));
    }
}

int main()
{
    const Chords cfg { { 0.0, 0, false }, { 4.0, 5, false }, { 8.0, 7, false } };         // C, F, G
    const std::vector<Sung> tune { { 52, 2 }, { 55, 2 }, { 53, 2 }, { 57, 2 }, { 55, 2 }, { 50, 2 } }; // E G | F A | G D

    std::cout << "The right notes, heard in the sound itself:\n";
    checkNotes ("high, following the chords", tune, settingsFor (0, cfg), Voice::high, { 55, 60, 57, 60, 59, 55 });
    checkNotes ("low, following the chords", tune, settingsFor (0, cfg), Voice::low, { 48, 52, 48, 53, 50, 47 });
    checkNotes ("high, with no chords: thirds in the key", tune, settingsFor (0), Voice::high, { 55, 59, 57, 60, 59, 53 });
    checkNotes ("a woman's or child's voice, an octave up", { { 72, 2 }, { 76, 2 } }, settingsFor (0, { { 0.0, 0, false } }), Voice::high, { 76, 79 });
    checkNotes ("a minor key", { { 57, 2 }, { 60, 2 }, { 64, 2 } }, settingsFor (21), Voice::high, { 60, 64, 67 }); // A minor

    std::cout << "A long note while the chords change:\n";
    {
        std::vector<Harmony::Note> notes;
        const auto out = sing (voice ({ { 55, 8 } }), settingsFor (0, { { 0.0, 0, false }, { 4.0, 7, false } }), Voice::high, &notes); // G over C, then G
        const auto points = PitchCorrector::followPitch (out.data(), (int) out.size(), rate);
        check (std::abs (heardAt (points, 2.0) - 60.0) < 0.3 && std::abs (heardAt (points, 6.0) - 59.0) < 0.3, "the harmony moves with them (C, then B)");
        check (notes.size() == 2 && std::abs (notes[0].endSeconds - 2.0) < 0.05, "right when the chord changes");
    }

    std::cout << "Like a second person:\n";
    {
        const auto dry = voice ({ { 55, 2 }, { 0, 1 }, { -1, 1 }, { 55, 2 }, { 0, 2 } });
        std::vector<Harmony::Note> notes;
        const auto out = sing (dry, settingsFor (0), Voice::high, &notes);
        check (out.size() == dry.size(), "the same length");
        const double sung = loudness (out, 0.2, 1.8) / loudness (dry, 0.2, 1.8), hiss = loudness (out, 3.2, 3.8) / loudness (dry, 3.2, 3.8);
        check (sung > 0.7 && sung < 1.4, "as loud as the voice (" + juce::String (sung, 2) + ")");
        check (hiss < 0.4, "with quieter \"s\" sounds (" + juce::String (hiss, 2) + ")");
        check (loudness (out, 2.3, 2.9) < 1.0e-3 && loudness (out, 6.3, 7.9) < 1.0e-3, "and silent when nobody sings");
        const auto start = std::find_if (out.begin() + (long) (3.95 * spb), out.end(), [] (float x) { return std::abs (x) > 0.1f; }) - out.begin();
        check (std::abs ((double) start / rate - 2.0) < 0.05, "in time");
        float jump = 0.0f, dryJump = 0.0f;
        for (size_t i = 1; i < out.size(); ++i) { jump = juce::jmax (jump, std::abs (out[i] - out[i - 1])); dryJump = juce::jmax (dryJump, std::abs (dry[i] - dry[i - 1])); }
        check (jump < dryJump * 1.5f, "without clicks");
    }

    std::cout << "Odd cases:\n";
    {
        const auto x = voice (tune);
        const float* stereo[] { x.data(), x.data() };
        const auto both = Harmony::sing (stereo, 2, (int) x.size(), rate, settingsFor (0, cfg), Voice::high);
        check (both.size() == 2 && both[0] == both[1], "a stereo recording stays stereo");

        std::vector<Harmony::Note> notes;
        const auto quiet = sing (std::vector<float> (44100, 0.0f), settingsFor (0), Voice::low, &notes);
        check (notes.empty() && *std::max_element (quiet.begin(), quiet.end()) == 0.0f, "silence: no harmony, and it says so");
        const auto hiss = sing (voice ({ { -1, 4 } }), settingsFor (0), Voice::low, &notes);
        check (notes.empty(), "just noise: the same");
        check (Harmony::sing (nullptr, 0, 0, rate, settingsFor (0), Voice::low).empty(), "nothing at all doesn't crash");
    }

    std::cout << (failures == 0 ? "All checks passed.\n" : "Some checks FAILED.\n");
    return failures == 0 ? 0 : 1;
}
