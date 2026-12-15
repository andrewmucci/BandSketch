#pragma once
// LatencyMeasurer.h - measures how late your recordings really arrive.
//
// Windows tells us how much delay the audio device adds, but many USB interfaces
// don't count everything (their converters, the USB trip), so recordings can land
// a few tens of milliseconds late. This plays 8 short clicks through the output
// and listens for them on the input (a cable from output to input, or the
// headphones held against the mic). The time between "sent" and "heard" is the
// real round trip, measured the same way the recorder lines up a take.
//
// Threads: start(), analyse() and cancel() on the UI thread; process() on the
// audio thread while isActive().

#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <vector>

class LatencyMeasurer
{
public:
    struct Result
    {
        bool ok = false;
        int roundTripSamples = 0;
        double roundTripMs = 0.0;
        int clicksHeard = 0;      // out of numClicks
        juce::String problem;     // why it failed, in plain words
        std::vector<double> clickMs; // when each click that was heard came back
    };

    static constexpr int numClicks = 8;

    // UI thread: build the test sound and start (the audio thread picks it up).
    void start (double sampleRate, int inputChannelToHear = 0);
    void cancel()                  { active = false; }
    bool isActive() const          { return active; }
    bool isFinished() const        { return finished; }
    double getProgress() const     { return signal.empty() ? 0.0 : position.load() / (double) signal.size(); }

    // Audio thread: reads the input (the chosen channel), then replaces the whole block
    // with the test sound on every output channel.
    void process (juce::AudioBuffer<float>& buffer, int startSample, int numSamples);

    // UI thread, once finished.
    Result analyse() const;

    // The analysis on its own (used by analyse(), and by the check tool):
    // where each click starts in `emitted`, and what came back.
    static Result findRoundTrip (const std::vector<int>& clickStarts, const std::vector<float>& clickSound,
                                 const std::vector<float>& captured, double sampleRate);

    // The test sound (also for the check tool).
    static void makeTestSignal (double sampleRate, std::vector<float>& signal,
                                std::vector<int>& clickStarts, std::vector<float>& clickSound);

private:
    double rate = 48000.0;
    int inputChannel = 0;
    std::vector<float> signal, capture, click;
    std::vector<int> starts;
    std::atomic<int> position { 0 };
    std::atomic<bool> active { false }, finished { false };
};
