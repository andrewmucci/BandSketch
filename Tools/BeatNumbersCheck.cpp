// BeatNumbersCheck: a developer tool (not shipped). Checks when the big beat numbers
// show, which number is lit, and that the click really stops after the count-in.
// Also that the top bar fits in a window of any width.

#include "../Source/BeatNumbers.h"
#include "../Source/Metronome.h"
#include "../Source/SpeakerCheck.h"
#include "../Source/TopBarLayout.h"
#include <iostream>
#include <limits>
#include <objbase.h>

static int problems = 0;
static void check (bool ok, const juce::String& what)
{
    if (! ok) { ++problems; std::cout << "PROBLEM: " << what << std::endl; }
}

int main (int argc, char* argv[])
{
    // With two device names: is that recording without headphones, on this PC?
    if (argc == 3)
    {
        CoInitialize (nullptr);
        std::cout << (SpeakerCheck::isRecordingWithoutHeadphones (argv[1], argv[2]) ? "yes" : "no") << std::endl;
        return 0;
    }

    using namespace BeatNumbers;

    // --- When they show ---
    const Situation laptop { true, true, true }, withHeadphones { true, true, false }, keyboard { true, false, true }, stopped { false, false, true };
    check (shouldShow (Mode::automatic, laptop) && shouldQuietClick (Mode::automatic, laptop), "automatic: laptop mic shows the numbers and quiets the click");
    for (const auto& other : { withHeadphones, keyboard, stopped })
        check (! shouldShow (Mode::automatic, other) && ! shouldQuietClick (Mode::automatic, other), "automatic: nobody else sees them");
    check (shouldShow (Mode::always, withHeadphones) && ! shouldQuietClick (Mode::always, withHeadphones), "always: with headphones the click keeps going");
    check (shouldQuietClick (Mode::always, laptop), "always: the laptop mic still gets a quiet click");
    check (! shouldShow (Mode::always, stopped), "always: not while stopped");
    for (const auto& any : { laptop, withHeadphones, keyboard, stopped })
        check (! shouldShow (Mode::off, any) && ! shouldQuietClick (Mode::off, any), "off: never, and the click is never touched");
    check (modeFrom (0) == Mode::automatic && modeFrom (1) == Mode::always && modeFrom (2) == Mode::off && modeFrom (99) == Mode::automatic, "saved setting");

    // --- Just the computer? ---
    using SpeakerCheck::isJustTheComputer;
    check (isJustTheComputer ({ 4, "HDAUDIO" }, { 1, "HDAUDIO" }), "laptop mic and speakers");
    check (! isJustTheComputer ({ 4, "HDAUDIO" }, { 3, "HDAUDIO" }), "headphones in the laptop's socket");
    check (! isJustTheComputer ({ 4, "HDAUDIO" }, { 3, "BTHENUM" }) && ! isJustTheComputer ({ 4, "HDAUDIO" }, { 1, "BTHENUM" }), "Bluetooth headphones");
    check (! isJustTheComputer ({ 4, "USB" }, { 1, "HDAUDIO" }), "USB mic");
    check (! isJustTheComputer ({ 2, "USB" }, { 1, "USB" }), "audio interface");
    check (! isJustTheComputer ({}, {}), "a device Windows doesn't know (ASIO)");

    // --- Which number is lit ---
    for (const auto& [top, bottom] : { std::pair { 4, 4 }, { 3, 4 }, { 6, 8 }, { 7, 8 } })
    {
        const double perBeat = 4.0 / bottom;
        const double start = 2 * top * perBeat; // recording from bar 3, with a bar of count-in
        for (int i = -top; i < 3 * top; ++i)
            for (const double within : { 0.0, 0.5, 0.99 })
            {
                const auto beat = beatAt (start + (i + within) * perBeat, top, perBeat, true, start);
                const auto where = juce::String (top) + "/" + juce::String (bottom) + " beat " + juce::String (i) + " + " + juce::String (within);
                check (beat.number == ((i % top) + top) % top + 1, where + ": number " + juce::String (beat.number));
                check (std::abs (beat.phase - within) < 1.0e-6, where + ": phase");
                check (beat.countingIn == (i < 0), where + ": counting in");
                check (i >= 0 || beat.beatsLeft == -i || within > 0.0, where + ": beats left");
                check (i < 0 || beat.bar == 3 + i / top, where + ": bar " + juce::String (beat.bar));
            }
    }
    check (beatAt (-4.0, 4, 1.0, true, 0.0).number == 1 && beatAt (-1.0, 4, 1.0, true, 0.0).number == 4, "counting in before bar 1");

    // --- The click: a bar of count-in, then nothing (or everything, when it isn't quieted) ---
    for (const double tempo : { 60.0, 141.0, 240.0 })
        for (const int blockSize : { 441, 480, 1056 })
            for (const bool quiet : { false, true })
            {
                constexpr double rate = 48000.0, start = 8.0;
                const double beatsPerSample = tempo / 60.0 / rate;
                Metronome metronome;
                metronome.prepare (rate);

                std::vector<float> sound;
                double position = start - 4.0;
                while (position < start + 8.0)
                {
                    juce::AudioBuffer<float> block (1, blockSize);
                    block.clear();
                    metronome.render (block, 0, blockSize, position, beatsPerSample, 4, 4, quiet ? start : std::numeric_limits<double>::infinity());
                    sound.insert (sound.end(), block.getReadPointer (0), block.getReadPointer (0) + blockSize);
                    position += beatsPerSample * blockSize;
                }

                // Listen for a click in the 30 ms after every beat.
                for (int beat = 0; beat < 12; ++beat)
                {
                    float loudest = 0.0f;
                    const auto from = (size_t) (beat / beatsPerSample);
                    for (size_t i = from; i < juce::jmin (sound.size(), from + (size_t) (0.03 * rate)); ++i)
                        loudest = juce::jmax (loudest, std::abs (sound[i]));
                    const bool expected = beat < 4 || ! quiet;
                    check (expected ? loudest > 0.2f : loudest < 0.001f, "click at " + juce::String (tempo) + " BPM, blocks of "
                            + juce::String (blockSize) + (quiet ? ", quiet" : "") + ", beat " + juce::String (beat) + ": " + juce::String (loudest, 4));
                }
            }

    // --- The top bar never runs over the edge, and grows smoothly with the window ---
    for (int width = 620; width <= 2000; ++width)
    {
        const auto bar = TopBarLayout::forWidth (width);
        check (bar.total() <= width, "top bar in " + juce::String (width) + ": " + juce::String (bar.total()));
        check (bar.showTuner == (width >= 696), "Tuner button in " + juce::String (width));
        check (bar.display >= 340 && bar.display <= TopBarLayout::forWidth (width + 1).display, "display in " + juce::String (width));
    }
    check (TopBarLayout::forWidth (816).total() == 816 && TopBarLayout::forWidth (2000).total() == 816, "full size when there's room");

    std::cout << (problems == 0 ? "All checks passed." : juce::String (problems) + " problems") << std::endl;
    return problems == 0 ? 0 : 1;
}
