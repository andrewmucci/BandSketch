// LatencyCheck - a small developer tool (not part of the app): runs the recording-
// delay measurement through a pretend audio device with a delay we know, and
// checks it finds that delay. The device runs block by block, like the real one.
// Also checks that we notice when a device stops working (SoundWatch.h).
//
//   LatencyCheck.exe     (prints each check; exits 1 if any fails)

#include "../Source/LatencyMeasurer.h"
#include "../Source/SoundWatch.h"
#include <cmath>
#include <deque>
#include <iostream>

namespace
{
    int failures = 0;

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
        if (! ok) ++failures;
    }

    struct Path
    {
        const char* name;
        float gain;          // how loud the clicks come back
        bool acoustic;       // headphones held against a mic: muffled, with an echo
        float noise;         // room noise
        float hum;           // 60 Hz hum
        bool connected = true; // false: nothing comes back at all, just the room
    };

    // Returns the measured result for a device that delays the sound by `delay` samples.
    LatencyMeasurer::Result run (double rate, int blockSize, int delay, const Path& path)
    {
        LatencyMeasurer measurer;
        measurer.start (rate);

        juce::AudioBuffer<float> buffer (2, blockSize);
        std::deque<float> line ((size_t) delay, 0.0f); // the sound on its way round
        juce::Random random (7);
        float lowpass = 0.0f;
        std::deque<float> echo ((size_t) std::round (0.005 * rate), 0.0f);
        double t = 0.0;

        for (int guard = 0; measurer.isActive() && guard < 100000; ++guard)
        {
            // The input: what was played `delay` samples ago, changed by the path.
            for (int i = 0; i < blockSize; ++i)
            {
                float sound = line.front();
                line.pop_front();

                if (path.acoustic)
                {
                    lowpass += 0.35f * (sound - lowpass);          // muffled (~3-4 kHz)
                    sound = lowpass;
                    const float reflection = echo.front();          // the room
                    echo.pop_front();
                    echo.push_back (sound);
                    sound += 0.5f * reflection;
                }

                float in = path.connected ? path.gain * sound : 0.0f;
                in += path.noise * (random.nextFloat() * 2.0f - 1.0f);
                in += path.hum * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 60.0 * t);
                t += 1.0 / rate;

                buffer.setSample (0, i, in);
                buffer.setSample (1, i, in);
            }

            measurer.process (buffer, 0, blockSize);

            // What we just played starts its trip round.
            for (int i = 0; i < blockSize; ++i)
                line.push_back (buffer.getSample (0, i));
        }

        return measurer.analyse();
    }
}

int main()
{
    std::cout << "Recording delay measurement\n";

    const Path cable    { "cable",                 1.0f,  false, 0.0005f, 0.0f };
    const Path quietMic { "headphones on the mic", 0.05f, true,  0.002f,  0.01f };
    const Path noisyMic { "headphones, noisy room", 0.04f, true, 0.004f,  0.05f };

    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        for (int delayMs : { 12, 52, 140 })
        {
            const int delay = (int) std::round (delayMs * rate / 1000.0);
            for (const auto* path : { &cable, &quietMic, &noisyMic })
            {
                const auto r = run (rate, 441, delay, *path);
                const double errorMs = 1000.0 * (r.roundTripSamples - delay) / rate;
                const double allowedMs = path->acoustic ? 0.5 : 0.05;
                check (r.ok && std::abs (errorMs) <= allowedMs,
                       juce::String (rate / 1000.0, 1) + " kHz, " + juce::String (delayMs) + " ms, " + path->name
                         + ": measured " + juce::String (r.roundTripMs, 2) + " ms (" + juce::String (r.clicksHeard)
                         + "/8 clicks)" + (r.ok ? "" : " - " + r.problem));
            }
        }
    }

    // A block size that doesn't divide evenly, and a tiny one.
    for (int block : { 480, 64, 1024 })
    {
        const auto r = run (48000.0, block, 2496, quietMic);
        check (r.ok && std::abs (r.roundTripSamples - 2496) <= 24,
               "48 kHz, blocks of " + juce::String (block) + ": measured " + juce::String (r.roundTripSamples) + " samples (want 2496)");
    }

    // Nothing connected: it must say so, not invent a number.
    {
        const Path nothing { "nothing", 0.0f, false, 0.003f, 0.02f, false };
        const auto r = run (48000.0, 480, 2400, nothing);
        check (! r.ok, "Nothing comes back: no answer (" + (r.ok ? juce::String ("said ") + juce::String (r.roundTripMs, 1) + " ms" : r.problem) + ")");
    }

    // --- A device that stops working ---
    std::cout << "\nNoticing that the sound stopped\n";
    {
        using Action = SoundWatch::Action;
        SoundWatch watch;
        juce::int64 now = 1000000;
        juce::uint32 blocks = 0;
        int stopped = 0, tries = 0, back = 0;
        juce::int64 stoppedAt = 0;
        const auto runFor = [&] (int ms, bool working, bool open)
        {
            stopped = tries = back = 0;
            for (const auto end = now + ms; now < end; now += 33)
            {
                if (working)
                    blocks += 3;
                const auto action = watch.update (now, blocks, open);
                if (action == Action::stopped) { ++stopped; stoppedAt = now; }
                if (action == Action::tryAgain) ++tries;
                if (action == Action::back) ++back;
            }
        };
        runFor (60000, true, true);
        check (stopped + tries + back == 0, "Working: left alone");
        runFor (1500, false, true); runFor (1000, true, true);
        check (stopped + tries + back == 0, "A short hiccup: left alone");
        runFor (60000, false, false);
        check (stopped + tries + back == 0, "No device: left alone");
        runFor (1000, true, true);
        const auto from = now;
        runFor (32000, false, true);
        check (stopped == 1 && stoppedAt - from >= 1900 && stoppedAt - from <= 2100, "It stopped: noticed once, after 2 seconds");
        check (tries >= 9 && tries <= 10, "Then a try every 3 seconds (" + juce::String (tries) + ")");
        runFor (9000, false, false);
        check (watch.isLost() && tries == 3, "It couldn't be opened: keeps trying");
        runFor (10000, true, true);
        check (back == 1 && stopped + tries == 0 && ! watch.isLost(), "It's back: noticed once");
        now += 60000; watch.leaveAloneUntil (now + 15000);
        runFor (14000, false, true);
        check (stopped == 0, "Just woke up: given time");
        runFor (5000, false, true);
        check (stopped == 1, "Still nothing after that: noticed");
    }

    std::cout << (failures == 0 ? "\nAll checks passed.\n" : "\nSome checks FAILED.\n");
    return failures == 0 ? 0 : 1;
}
