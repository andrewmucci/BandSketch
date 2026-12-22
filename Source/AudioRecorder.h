#pragma once
// AudioRecorder.h - captures the microphone while you record.
//
// It records into memory reserved up front (allocating memory on the audio
// thread can cause glitches). When you stop, the UI thread turns the take into
// an AudioClip (see AudioTrack.h), which becomes a region on the timeline.
//
// LATENCY: what you hear in the headphones is a little late (output latency),
// and your voice reaches us a little late (input latency). So a recording is
// late by both added together. createClip() skips that much from the start,
// so your take lines up with the click.
//
// THE COUNT-IN is recorded too (the "lead-in"), so a word sung a moment early is
// never lost. It's at the front of the clip, but the region starts after it: drag
// the region's left edge to the left to bring it back.

#include "AudioTrack.h"

class AudioRecorder
{
public:
    // Reserve memory. NOT on the audio thread.
    void prepare (double newSampleRate, int maxSeconds = 320); // (5 minutes, plus a count-in)

    // --- Audio thread ---
    void startRecording (int latencySamples);
    // Appends to the take. The first leadInSamples of these are still the count-in.
    void recordSamples (const float* input, int numSamples, int leadInSamples = 0);
    void finishRecording();

    // --- UI thread ---
    bool isRecording() const      { return recording; }
    double getSampleRate() const  { return sampleRate; }
    juce::int64 getLengthInSamples() const;                // after latency compensation, without the lead-in
    juce::int64 getLeadInSamples() const { return leadIn; } // where the take itself starts in the clip
    float getPeakBetween (juce::int64 startSample, juce::int64 endSample) const; // live waveform
    bool takeNeedsSaving()        { return needsSaving.exchange (false); }
    // Copy the finished take into a clip: the lead-in, then the take. padToLength: add
    // silence at the end until the take is this long (loop recording pads the last pass).
    std::shared_ptr<const AudioClip> createClip (juce::int64 padToLength = 0) const;

private:
    static constexpr int samplesPerPeak = 256;

    double sampleRate = 48000.0;
    std::vector<float> samples; // the take being recorded (mono)
    std::vector<float> peaks;   // loudest level in each 256-sample chunk

    std::atomic<juce::int64> recordedSamples { 0 };
    std::atomic<int> latencyOffset { 0 };
    std::atomic<juce::int64> leadIn { 0 }; // samples of count-in at the start
    std::atomic<bool> recording { false };
    std::atomic<bool> needsSaving { false };
    float runningPeak = 0.0f;
};
