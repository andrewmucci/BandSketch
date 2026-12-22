#include "AudioRecorder.h"

void AudioRecorder::prepare (double newSampleRate, int maxSeconds)
{
    const auto capacity = (size_t) (newSampleRate * maxSeconds);
    if (newSampleRate == sampleRate && samples.size() == capacity)
        return; // already prepared

    sampleRate = newSampleRate;
    samples.assign (capacity, 0.0f);                    // 5 minutes at 48 kHz = about 58 MB
    peaks.assign (capacity / samplesPerPeak + 1, 0.0f);
    recordedSamples = 0;
}

//==============================================================================
// Audio thread

void AudioRecorder::startRecording (int latencySamples)
{
    latencyOffset = latencySamples;
    recordedSamples = 0;
    leadIn = 0;
    runningPeak = 0.0f;
    recording = true;
}

void AudioRecorder::recordSamples (const float* input, int numSamples, int leadInSamples)
{
    if (! recording || samples.empty())
        return;

    leadIn = leadIn + leadInSamples; // (before the new length, so the take never looks too long)
    auto position = recordedSamples.load();

    for (int i = 0; i < numSamples; ++i, ++position)
    {
        if (position >= (juce::int64) samples.size())
            break; // memory full (over 5 minutes)

        samples[(size_t) position] = input[i];

        // Track the loudest sample in each chunk, for the live waveform.
        runningPeak = juce::jmax (runningPeak, std::abs (input[i]));
        if ((position + 1) % samplesPerPeak == 0)
        {
            peaks[(size_t) (position / samplesPerPeak)] = runningPeak;
            runningPeak = 0.0f;
        }
    }

    // Publish the new length LAST, so the UI never reads samples we haven't written yet.
    recordedSamples = position;
}

void AudioRecorder::finishRecording()
{
    if (recording)
    {
        recording = false;
        needsSaving = true; // tell the UI thread the take is ready
    }
}

//==============================================================================
// UI thread

juce::int64 AudioRecorder::getLengthInSamples() const
{
    return juce::jmax ((juce::int64) 0, recordedSamples.load() - latencyOffset.load() - leadIn.load());
}

float AudioRecorder::getPeakBetween (juce::int64 startSample, juce::int64 endSample) const
{
    const auto offset = latencyOffset.load() + leadIn.load();
    const auto firstPeak = juce::jmax ((juce::int64) 0, (startSample + offset) / samplesPerPeak);
    const auto lastPeak = juce::jmin (juce::jmax (firstPeak + 1, (endSample + offset) / samplesPerPeak),
                                      recordedSamples.load() / samplesPerPeak); // only finished chunks

    float loudest = 0.0f;
    for (auto p = firstPeak; p < lastPeak; ++p)
        loudest = juce::jmax (loudest, peaks[(size_t) p]);

    return loudest;
}

std::shared_ptr<const AudioClip> AudioRecorder::createClip (juce::int64 padToLength) const
{
    const auto length = getLengthInSamples();
    if (length <= 0)
        return {};

    // Copy the lead-in and the take, skipping the latency at the start (and add any padding as silence).
    const auto before = leadIn.load();
    juce::AudioBuffer<float> audio (1, (int) (before + juce::jmax (length, padToLength)));
    audio.clear();
    audio.copyFrom (0, 0, samples.data() + latencyOffset.load(), (int) (before + length));

    return std::make_shared<AudioClip> (std::move (audio), sampleRate);
}
