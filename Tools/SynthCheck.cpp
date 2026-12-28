// SynthCheck - are the built-in synths in tune, clean, silent when they should be, and
// about as loud as each other? It measures them; whether they sound GOOD needs ears, so:
//
//   SynthCheck [folder]     (with a folder, it also writes a short clip of each as a WAV)
#include "../Source/ChordPads.h"
#include "../Source/InstrumentTrack.h"
#include <iostream>

namespace
{
    constexpr double rate = 44100.0;
    constexpr int blockSize = 441;
    int failures = 0;

    void check (bool ok, const juce::String& what)
    {
        if (! ok) ++failures;
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
    }
    juce::String db (float gain) { return juce::String (juce::Decibels::gainToDecibels (gain), 1) + " dB"; }

    struct Note { double start, length; int note, velocity = 100; }; // in seconds

    // Plays notes the way MainComponent does.
    juce::AudioBuffer<float> play (const juce::String& choice, const std::vector<Note>& notes, double seconds)
    {
        const auto track = std::make_unique<InstrumentTrack>();
        track->prepareBuiltIns (rate);
        juce::MidiMessageSequence sequence;
        for (const auto& n : notes)
        {
            sequence.addEvent (juce::MidiMessage::noteOn (1, n.note, (juce::uint8) n.velocity), n.start * rate);
            sequence.addEvent (juce::MidiMessage::noteOff (1, n.note), (n.start + n.length) * rate - 1.0);
        }
        juce::AudioBuffer<float> output (2, (int) (seconds * rate)), block (2, blockSize);
        output.clear();
        int next = 0;
        for (int start = 0; start < output.getNumSamples(); start += blockSize)
        {
            const int count = juce::jmin (blockSize, output.getNumSamples() - start);
            juce::MidiBuffer midi;
            for (; next < sequence.getNumEvents() && sequence.getEventTime (next) < start + count; ++next)
                midi.addEvent (sequence.getEventPointer (next)->message, juce::jmax (0, (int) sequence.getEventTime (next) - start));
            block.clear();
            track->renderBuiltIn (InstrumentTrack::builtInOf (choice), block, count, midi);
            for (int ch = 0; ch < 2; ++ch)
                output.copyFrom (ch, start, block, ch, 0, count);
        }
        return output;
    }

    float rms (const juce::AudioBuffer<float>& a, double from, double to)
    {
        const int start = (int) (from * rate), count = juce::jmin (a.getNumSamples(), (int) (to * rate)) - start;
        return std::sqrt (0.5f * (juce::square (a.getRMSLevel (0, start, count)) + juce::square (a.getRMSLevel (1, start, count))));
    }

    constexpr int fftOrder = 15, fftSize = 1 << fftOrder;
    std::vector<float> spectrum (const juce::AudioBuffer<float>& a, double from)
    {
        std::vector<float> data (fftSize * 2, 0.0f);
        for (int i = 0; i < fftSize; ++i)
            data[(size_t) i] = 0.5f * (a.getSample (0, (int) (from * rate) + i) + a.getSample (1, (int) (from * rate) + i));
        juce::dsp::WindowingFunction<float> window (fftSize, juce::dsp::WindowingFunction<float>::blackmanHarris);
        window.multiplyWithWindowingTable (data.data(), fftSize);
        juce::dsp::FFT (fftOrder).performFrequencyOnlyForwardTransform (data.data());
        data.resize (fftSize / 2);
        return data;
    }

    double hzOf (int note) { return 440.0 * std::pow (2.0, (note - 69) / 12.0); }

    // How far from its note it is (in cents: 100 = a semitone): the balance point of the energy around it.
    double centsOff (const std::vector<float>& s, int note)
    {
        const double bin = hzOf (note) * fftSize / rate;
        const int reach = juce::jmax (6, (int) (bin * 0.02));
        double sum = 0.0, weighted = 0.0;
        for (int i = juce::jmax (1, (int) bin - reach); i <= (int) bin + reach + 1; ++i)
        {
            const double e = (double) s[(size_t) i] * s[(size_t) i];
            sum += e; weighted += e * i;
        }
        return sum > 0.0 ? 1200.0 * std::log2 (weighted / sum / bin) : 999.0;
    }

    // The energy that's nowhere near the note or its overtones (hiss, buzz, false tones), against all of it.
    float unwanted (const std::vector<float>& s, int note)
    {
        const double bin = hzOf (note) * fftSize / rate;
        double all = 0.0, bad = 0.0;
        for (int i = 6; i < (int) s.size(); ++i)
        {
            const double e = (double) s[(size_t) i] * s[(size_t) i], k = std::round (i / bin);
            all += e;
            if (k < 1.0 || std::abs (i - k * bin) > 6.0 + 0.008 * k * bin)
                bad += e;
        }
        return (float) std::sqrt (bad / all);
    }

    struct Synth { const char* name; juce::String choice; int lowest, highest; bool bass; };

    std::vector<Note> chords (double bar, int bars, double held, bool bass, std::vector<double> hits = { 0.0 })
    {
        const auto inC = ChordPads::getChords (0);
        std::vector<Note> notes;
        for (int b = 0; b < bars; ++b)
        {
            const auto& chord = inC[(size_t) std::array { 0, 4, 5, 3 }[(size_t) (b % 4)]]; // C G Am F
            for (size_t h = 0; h < hits.size(); ++h)
                for (const int n : bass ? ChordPads::getBassNote (chord, 36) : ChordPads::getNotes (chord, 60))
                    notes.push_back ({ (b + hits[h]) * bar, held * bar, n, h == 0 ? 100 : 80 });
        }
        return notes;
    }

    void add (juce::AudioBuffer<float>& mix, const juce::AudioBuffer<float>& part, float gain)
    {
        for (int ch = 0; ch < 2; ++ch)
            mix.addFrom (ch, 0, part, ch, 0, juce::jmin (mix.getNumSamples(), part.getNumSamples()), gain);
    }

    void write (juce::AudioBuffer<float> audio, const juce::File& file)
    {
        audio.applyGain (0.7f / audio.getMagnitude (0, audio.getNumSamples()));
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> stream (file.createOutputStream());
        if (auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (2).withBitsPerSample (16)))
            writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
    }
}

int main (int argc, char** argv)
{
    using T = InstrumentTrack;
    const Synth synths[] = { { "Electric Piano", T::builtInElectricPiano, 36, 96, false },
                             { "Soft Pad", T::builtInSoftPad, 36, 96, false },
                             { "Synth Bass", T::builtInSynthBass, 24, 60, true } };

    const auto loudness = [] (const juce::String& choice, bool bass) { return rms (play (choice, chords (2.0, 4, 0.95, bass), 8.0), 0.0, 8.0); };
    const float keysLevel = loudness ({}, false), bassLevel = loudness (T::builtIn808, true);
    std::cout << "For comparison: Simple Keys " << db (keysLevel) << ", 808 Bass " << db (bassLevel) << "\n";

    for (const auto& s : synths)
    {
        std::cout << s.name << "\n";
        double worstTuning = 0.0;
        float worstNoise = 0.0f;
        int noisiest = 0;
        bool heard = true, soft = true;
        for (int note = s.lowest; note <= s.highest; note += 3)
        {
            const auto audio = play (s.choice, { { 0.0, 5.0, note } }, 5.0);
            const auto spec = spectrum (audio, 0.3);
            // (The pad's waves drift in and out of step on purpose, so it's the average over a few seconds that counts.)
            double cents = 0.0;
            for (int i = 0; i < 8; ++i)
                cents += centsOff (spectrum (audio, 0.3 + 0.5 * i), note) / 8.0;
            worstTuning = juce::jmax (worstTuning, std::abs (cents));
            if (const float noise = unwanted (spec, note); noise > worstNoise) { worstNoise = noise; noisiest = note; }
            heard &= rms (audio, 0.0, 1.0) > 0.01f;
            soft &= rms (play (s.choice, { { 0.0, 1.0, note, 30 } }, 1.0), 0.0, 1.0) < 0.8f * rms (audio, 0.0, 1.0);
        }
        check (worstTuning < 6.0, "in tune on every note (worst " + juce::String (worstTuning, 1) + " cents)");
        check (worstNoise < 0.02f, "no buzz or false tones (worst " + db (worstNoise) + ", note " + juce::String (noisiest) + ")");
        check (heard, "every note can be heard");
        check (soft, "playing softly is quieter");

        const float level = loudness (s.choice, s.bass), reference = s.bass ? bassLevel : keysLevel;
        const float difference = juce::Decibels::gainToDecibels (level / reference);
        check (std::abs (difference) < 3.0f, "about as loud as " + juce::String (s.bass ? "the 808" : "Simple Keys") + " (" + db (level) + ", " + juce::String (difference, 1) + " dB apart)");

        const auto hard = [&] { auto n = chords (2.0, 4, 1.0, s.bass); for (auto& x : n) x.velocity = 127; return play (s.choice, n, 12.0); }();
        const float peak = hard.getMagnitude (0, hard.getNumSamples()) * 0.8f; // (0.8: a new track's volume)
        check (peak < 0.95f, "the hardest chords don't distort (peak " + db (peak) + ")");
        check (rms (hard, 11.0, 12.0) < 0.0005f, "silent 3 seconds after the last note (exports end there): " + db (rms (hard, 11.0, 12.0)));

        // A jump from one sample to the next, far bigger than the sound itself makes, is a click.
        const auto biggestStep = [] (const juce::AudioBuffer<float>& a, double from, double to)
        {
            float most = 0.0f;
            for (int i = (int) (from * rate) + 1; i < (int) (to * rate); ++i)
                most = juce::jmax (most, std::abs (a.getSample (0, i) - a.getSample (0, i - 1)));
            return most;
        };
        const auto one = play (s.choice, { { 0.1, 1.0, 48 } }, 2.0);
        check (biggestStep (one, 1.095, 1.3) <= 1.1f * biggestStep (one, 0.6, 1.09) && biggestStep (one, 0.0, 0.103) < 0.1f, "no click when a note starts or stops");

        // Mashing the keys for a while: still fine, and nothing left hanging.
        std::vector<Note> mash;
        juce::Random random (7);
        for (int i = 0; i < 400; ++i)
            mash.push_back ({ random.nextDouble() * 8.0, 0.02 + random.nextDouble(), s.lowest + random.nextInt (s.highest - s.lowest), 1 + random.nextInt (127) });
        const auto before = juce::Time::getMillisecondCounterHiRes();
        const auto mashed = play (s.choice, mash, 13.0);
        const double took = (juce::Time::getMillisecondCounterHiRes() - before) / 1000.0;
        bool finite = true;
        for (int i = 0; i < mashed.getNumSamples(); ++i)
            finite &= std::isfinite (mashed.getSample (0, i)) && std::isfinite (mashed.getSample (1, i));
        check (finite && rms (mashed, 12.0, 13.0) < 0.0005f, "400 random notes: nothing breaks or hangs");
        check (took < 13.0 / 10.0, "light on the computer (" + juce::String (100.0 * took / 13.0, 1) + "% of one core, all keys mashed)");
    }

    if (argc > 1)
    {
        const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[1]));
        folder.createDirectory();
        constexpr double bar = 2.4; // 100 bpm
        constexpr double end = bar * 8 + 2.0;
        // Four bars held, then four bars with a rhythm.
        const auto both = [&] (bool bass, std::vector<double> hits, double held)
        {
            auto notes = chords (bar, 4, 0.97, bass);
            for (auto n : chords (bar, 4, held, bass, hits)) { n.start += 4 * bar; notes.push_back (n); }
            return notes;
        };
        const auto piano = play (T::builtInElectricPiano, both (false, { 0.0, 0.375, 0.75 }, 0.24), end);
        const auto pad = play (T::builtInSoftPad, chords (bar, 8, 0.98, false), end);
        const auto bass = play (T::builtInSynthBass, both (true, { 0.0, 0.1875, 0.375, 0.625, 0.75, 0.875 }, 0.1), end);
        write (piano, folder.getChildFile ("1 Electric Piano.wav"));
        write (pad, folder.getChildFile ("2 Soft Pad.wav"));
        write (bass, folder.getChildFile ("3 Synth Bass.wav"));

        std::vector<Note> beat;
        for (int eighth = 0; eighth < 64; ++eighth)
        {
            const double t = eighth * bar / 8.0;
            beat.push_back ({ t, 0.1, 42, eighth % 2 == 0 ? 90 : 60 });
            if (eighth % 8 == 0 || eighth % 8 == 3) beat.push_back ({ t, 0.1, 36, 110 });
            if (eighth % 4 == 2)                    beat.push_back ({ t, 0.1, 38, 100 });
        }
        juce::AudioBuffer<float> mix (2, (int) (end * rate));
        mix.clear();
        add (mix, piano, 0.8f); add (mix, pad, 0.4f); add (mix, bass, 0.7f);
        add (mix, play (T::builtInDrums, beat, end), 0.7f);
        write (mix, folder.getChildFile ("4 All together with drums.wav"));
    }
    std::cout << (failures == 0 ? "All checks passed.\n" : "Some checks FAILED.\n");
    return failures == 0 ? 0 : 1;
}
