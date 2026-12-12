#pragma once
// AudioTake.h - one recording ("take") from the microphone.
//
// The audio is kept in memory while you record and play it back, and saved to
// a WAV file in Documents\BandSketch\Recordings when you stop recording.
//
// THREADS: the audio thread records and plays samples. The UI thread only
// reads the waveform overview and saves the file, and only once the audio
// thread has said "I'm finished with this take" (see takeNeedsSaving()).
//
// LATENCY: what you hear in the headphones is a little late (output latency),
// and your voice reaches us a little late (input latency). So a recording is
// late by both added together. We remember that amount and skip it on playback
// and when saving, so your take lines up with the click.

#include <juce_audio_formats/juce_audio_formats.h>

class AudioTake
{
public:
    // Allocate memory up front. NOT on the audio thread (allocating there can cause glitches).
    void prepare (double newSampleRate, int maxSeconds = 300);

    // --- Audio thread ---
    void startRecording (int latencySamples);
    void recordSamples (const float* input, int numSamples, juce::int64 songSamplePosition);
    void finishRecording();
    void addPlayback (juce::AudioBuffer<float>& output, int startSample, int numSamples,
                      juce::int64 songSamplePosition, float gain) const;

    // --- UI thread ---
    bool isRecording() const   { return recording; }
    juce::int64 getLengthInSamples() const;  // usable length, after latency compensation
    double getSampleRate() const { return sampleRate; }
    float getPeakBetween (juce::int64 startSample, juce::int64 endSample) const; // for drawing the waveform
    bool takeNeedsSaving()       { return needsSaving.exchange (false); }
    juce::File saveToWavFile (const juce::File& folder) const;

private:
    static constexpr int samplesPerPeak = 256; // waveform overview: one peak value per 256 samples

    double sampleRate = 48000.0;
    std::vector<float> samples; // the recorded audio (mono)
    std::vector<float> peaks;   // loudest level in each 256-sample chunk

    std::atomic<juce::int64> recordedSamples { 0 };
    std::atomic<int> latencyOffset { 0 };
    std::atomic<bool> recording { false };
    std::atomic<bool> needsSaving { false };
    float runningPeak = 0.0f;
};
