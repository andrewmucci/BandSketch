// ExportCheck - a small developer tool (not part of the app): checks the
// loudness meter, "Make it louder", "Silence before the song", and MP3 writing.
//
//   ExportCheck.exe <folder for a test MP3>     (exits 1 if any check fails)

#include "../Source/Loudness.h"
#include "../Source/LeadIn.h"
#include "../Source/Mp3Writer.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>

namespace
{
    int failures = 0;
    const double pi = juce::MathConstants<double>::pi;

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
        if (! ok) ++failures;
    }

    juce::AudioBuffer<float> sine (double rate, double seconds, double hz, float amplitude)
    {
        juce::AudioBuffer<float> b (2, (int) (rate * seconds));
        for (int i = 0; i < b.getNumSamples(); ++i)
            for (int ch = 0; ch < 2; ++ch)
                b.setSample (ch, i, amplitude * (float) std::sin (2.0 * pi * hz * i / rate));
        return b;
    }

    // A quiet "demo": a soft strummed-ish tone with loud plucks every second.
    juce::AudioBuffer<float> demo (double rate, double seconds)
    {
        juce::AudioBuffer<float> b (2, (int) (rate * seconds));
        juce::Random random (7);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double t = i / rate, sinceHit = std::fmod (t, 1.0);
            const double v = 0.05 * std::sin (2.0 * pi * 196.0 * t) + 0.03 * std::sin (2.0 * pi * 247.0 * t)
                           + 0.4 * std::exp (-sinceHit * 30.0) * std::sin (2.0 * pi * 110.0 * t)
                           + 0.01 * (random.nextFloat() - 0.5f);
            for (int ch = 0; ch < 2; ++ch)
                b.setSample (ch, i, (float) v);
        }
        return b;
    }
}

int main (int argc, char* argv[])
{
    std::cout << "The loudness meter (BS.1770):\n";
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        // The standard's own test: a 1 kHz tone at -20 dBFS in both channels reads -20 LUFS.
        const double lufs = Loudness::measureLufs (sine (rate, 5.0, 1000.0, 0.1f), rate);
        check (std::abs (lufs - (-20.0)) < 0.1, "1 kHz at -20 dBFS (" + juce::String (rate) + " Hz): " + juce::String (lufs, 2) + " LUFS");
    }
    {
        // With 3 s of silence in the middle: the gaps don't count.
        auto b = sine (48000.0, 10.0, 1000.0, 0.1f);
        b.clear (48000 * 3, 48000 * 3); // (both channels)
        const double lufs = Loudness::measureLufs (b, 48000.0);
        check (std::abs (lufs - (-20.0)) < 0.2, "the same with a silent gap: " + juce::String (lufs, 2) + " LUFS");
        juce::AudioBuffer<float> silent (2, 48000 * 3); silent.clear();
        check (Loudness::measureLufs (silent, 48000.0) < -69.0, "silence reads as silence");
    }

    std::cout << "Make it louder:\n";
    {
        auto b = demo (48000.0, 20.0);
        const auto r = Loudness::makeLouder (b, 48000.0);
        const float peakDb = juce::Decibels::gainToDecibels (b.getMagnitude (0, b.getNumSamples()));
        check (std::abs (r.lufsAfter - (-14.0)) < 0.5 && std::abs (Loudness::measureLufs (b, 48000.0) - r.lufsAfter) < 0.01,
               "a quiet demo (" + juce::String (r.lufsBefore, 1) + " LUFS) now reads " + juce::String (r.lufsAfter, 1)
                   + " LUFS (turned up " + juce::String (r.gainDb, 1) + " dB)");
        check (peakDb <= -0.99f, "no peak over -1 dB (loudest: " + juce::String (peakDb, 2) + " dB)");

        // No clicks: the limiter's gain never jumps. Compare against the
        // plain tone: the biggest sample-to-sample change stays small.
        float biggestJump = 0.0f;
        for (int i = 1; i < b.getNumSamples(); ++i)
            biggestJump = juce::jmax (biggestJump, std::abs (b.getSample (0, i) - b.getSample (0, i - 1)));
        check (biggestJump < 0.1f, "smooth (biggest step between samples: " + juce::String (biggestJump, 3) + ")");
    }
    {
        // Already loud, and clipping: left at its level, but the peaks are caught.
        auto b = sine (48000.0, 5.0, 220.0, 1.4f);
        const auto r = Loudness::makeLouder (b, 48000.0);
        check (r.gainDb == 0.0 && b.getMagnitude (0, b.getNumSamples()) <= juce::Decibels::decibelsToGain (-1.0f) + 1.0e-6f,
               "an already-loud song isn't turned up, and no longer clips");
    }

    std::cout << "Silence before the song:\n";
    for (double rate : { 44100.0, 48000.0 })
    {
        const auto original = demo (rate, 4.0);
        auto b = original;
        LeadIn::add (b, rate, 3);
        const int silence = (int) rate * 3, length = original.getNumSamples();
        bool same = b.getNumSamples() == silence + length;
        for (int ch = 0; same && ch < 2; ++ch)
            for (int i = 0; same && i < length; ++i)
                same = b.getSample (ch, silence + i) == original.getSample (ch, i);
        check (same, "3 seconds longer, and the song itself is untouched (" + juce::String (rate) + " Hz)");
        check (b.getMagnitude (0, silence) == 0.0f, "...completely silent before it");
        LeadIn::add (b, rate, 0);
        check (b.getNumSamples() == silence + length, "...and None adds nothing");
    }

    std::cout << "MP3:\n";
    const bool available = Mp3Writer::isAvailable();
    check (available, "Windows' MP3 encoder is on this PC");
    if (available && argc > 1)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();

        for (double rate : { 48000.0, 44100.0, 96000.0 })
        {
            const auto file = juce::File (juce::String (argv[1])).getChildFile ("check-" + juce::String ((int) rate) + ".mp3");
            const auto tone = sine (rate, 4.0, 440.0, 0.5f);
            const auto error = Mp3Writer::write (tone, rate, file);
            check (error.isEmpty() && file.getSize() > 0, "wrote a 4 s MP3 from " + juce::String (rate) + " Hz audio ("
                       + juce::String (file.getSize() / 1024) + " KB) " + error);

            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
            if (reader == nullptr) { check (false, "read it back"); continue; }
            juce::AudioBuffer<float> back ((int) reader->numChannels, (int) reader->lengthInSamples);
            reader->read (&back, 0, (int) reader->lengthInSamples, 0, true, true);
            const double seconds = reader->lengthInSamples / reader->sampleRate;

            // Count zero crossings in the middle second to check it's still 440 Hz.
            const int mid = (int) reader->sampleRate;
            int crossings = 0;
            for (int i = mid + 1; i < mid * 2; ++i)
                if ((back.getSample (0, i - 1) < 0.0f) != (back.getSample (0, i) < 0.0f)) ++crossings;
            const float level = back.getRMSLevel (0, mid, mid) * std::sqrt (2.0f);
            check (reader->numChannels == 2 && std::abs (seconds - 4.0) < 0.1 && std::abs (crossings / 2 - 440) <= 2 && std::abs (level - 0.5f) < 0.03f,
                   "reads back as " + juce::String (reader->numChannels) + " channels, " + juce::String (reader->sampleRate) + " Hz, "
                       + juce::String (seconds, 2) + " s, " + juce::String (crossings / 2) + " Hz tone, level " + juce::String (level, 3));
        }
    }

    std::cout << (failures == 0 ? "All checks passed.\n" : "Some checks FAILED.\n");
    return failures == 0 ? 0 : 1;
}
