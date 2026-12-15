#pragma once
// RecordingDelayPanel.h - the "Recording timing" part of Audio Settings.
//
//   RECORDING TIMING
//   Line (Studio 24) -> Speakers (Studio 24)
//   Extra delay fix:  [-----o-------]  40 ms                 [Measure...]
//   Windows reports 12 ms for these devices; recordings are moved 52 ms earlier.
//
// Many USB interfaces add more delay than Windows reports, so recordings land a
// little late against the drums. The fix is remembered for each pair of devices.
// "Measure..." plays 8 clicks and listens for them (see LatencyMeasurer.h).

#include <juce_gui_basics/juce_gui_basics.h>
#include "LatencyMeasurer.h"

class RecordingDelayPanel : public juce::Component, private juce::Timer
{
public:
    // What the panel needs from the app.
    struct Hooks
    {
        std::function<juce::String()> deviceDescription; // "Line (Studio 24) -> Speakers (Studio 24)", or empty: no device
        std::function<double()> reportedMs;              // the delay Windows reports (input + output)
        std::function<double()> getFixMs;
        std::function<void (double)> setFixMs;
        std::function<bool()> startMeasuring;            // false: no audio device
        std::function<bool()> isMeasuring;
        std::function<LatencyMeasurer::Result()> finishMeasuring; // once isMeasuring() is false
        std::function<void()> cancelMeasuring;
        std::function<juce::String()> deviceDetails;     // driver type, sample rate, buffer, version: for sharing a result
    };

    explicit RecordingDelayPanel (Hooks hooks);
    ~RecordingDelayPanel() override;

    // Opens a pre-filled GitHub form to add an interface to KnownInterfaces.h.
    static void shareResult (const juce::String& devices, const juce::String& details,
                             double fixMs, double totalMs, double reportedMs);

    static constexpr int preferredHeight = 150;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refresh();
    void askToMeasure();
    void showResult (const LatencyMeasurer::Result& result, double reported);

    Hooks hooks;
    juce::Label title, devices, explanation;
    juce::Slider fixSlider;
    juce::Label fixLabel;
    juce::TextButton measureButton { "Measure..." };
    bool measuring = false;
    double reportedWhenStarted = 0.0;
    juce::String shownDevices;
};
