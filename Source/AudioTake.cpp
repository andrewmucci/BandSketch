#include "AudioTake.h"

void AudioTake::prepare (double newSampleRate, int maxSeconds)
{
    // Keep the existing take if nothing changed (e.g. you reopened the same device).
    const auto capacity = (size_t) (newSampleRate * maxSeconds);
    if (newSampleRate == sampleRate && samples.size() == capacity)
        return;

    sampleRate = newSampleRate;
    samples.assign (capacity, 0.0f);                  // 5 minutes at 48 kHz = about 58 MB
    peaks.assign (capacity / samplesPerPeak + 1, 0.0f);
    recordedSamples = 0;
}

//==============================================================================
// Audio thread

void AudioTake::startRecording (int latencySamples)
{
    latencyOffset = latencySamples;
    recordedSamples = 0;
    runningPeak = 0.0f;
    recording = true;
}

void AudioTake::recordSamples (const float* input, int numSamples, juce::int64 songSamplePosition)
{
    if (! recording || samples.empty())
        return;

    juce::int64 position = songSamplePosition;

    for (int i = 0; i < numSamples; ++i, ++position)
    {
        if (position >= (juce::int64) samples.size())
            break; // memory full (5 minutes): stop adding

        samples[(size_t) position] = input[i];

        // Keep track of the loudest sample in each chunk, for the waveform picture.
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

void AudioTake::finishRecording()
{
    if (recording)
    {
        recording = false;
        needsSaving = true; // tell the UI thread it can now save the file
    }
}

void AudioTake::addPlayback (juce::AudioBuffer<float>& output, int startSample, int numSamples,
                             juce::int64 songSamplePosition, float gain) const
{
    const auto length = recordedSamples.load();
    const auto offset = latencyOffset.load();

    for (int i = 0; i < numSamples; ++i)
    {
        // Read "ahead" by the latency amount, so the take lines up with the click.
        const auto index = songSamplePosition + i + offset;
        if (index >= length)
            break;

        const float sample = samples[(size_t) index] * gain;
        for (int channel = 0; channel < output.getNumChannels(); ++channel)
            output.addSample (channel, startSample + i, sample);
    }
}

//==============================================================================
// UI thread

juce::int64 AudioTake::getLengthInSamples() const
{
    return juce::jmax ((juce::int64) 0, recordedSamples.load() - latencyOffset.load());
}

float AudioTake::getPeakBetween (juce::int64 startSample, juce::int64 endSample) const
{
    const auto offset = latencyOffset.load();
    const auto firstPeak = (startSample + offset) / samplesPerPeak;
    const auto lastPeak = juce::jmin ((endSample + offset) / samplesPerPeak,
                                      recordedSamples.load() / samplesPerPeak); // only finished chunks

    float loudest = 0.0f;
    for (auto p = juce::jmax ((juce::int64) 0, firstPeak); p < lastPeak; ++p)
        loudest = juce::jmax (loudest, peaks[(size_t) p]);

    return loudest;
}

juce::File AudioTake::saveToWavFile (const juce::File& folder) const
{
    const auto length = getLengthInSamples();
    if (length <= 0)
        return {};

    folder.createDirectory();
    const auto file = folder.getNonexistentChildFile (
        "Take " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S"), ".wav");

    // Write a mono 24-bit WAV file, starting after the latency we skip on playback.
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                   .withSampleRate (sampleRate)
                                                   .withNumChannels (1)
                                                   .withBitsPerSample (24));
    if (writer == nullptr)
        return {};

    const float* channels[] = { samples.data() + latencyOffset.load() };
    writer->writeFromFloatArrays (channels, 1, (int) length);
    return file;
}
