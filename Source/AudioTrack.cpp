#include "AudioTrack.h"

//==============================================================================
// AudioClip

AudioClip::AudioClip (juce::AudioBuffer<float>&& monoAudio, double rate)
    : audio (std::move (monoAudio)), sampleRate (rate)
{
    // Build the waveform overview once, up front.
    const auto* data = audio.getReadPointer (0);
    const int numSamples = audio.getNumSamples();
    peaks.assign ((size_t) (numSamples / samplesPerPeak + 1), 0.0f);

    for (int i = 0; i < numSamples; ++i)
    {
        auto& peak = peaks[(size_t) (i / samplesPerPeak)];
        peak = juce::jmax (peak, std::abs (data[i]));
    }
}

float AudioClip::getPeakBetween (juce::int64 startSample, juce::int64 endSample) const
{
    const auto firstPeak = juce::jmax ((juce::int64) 0, startSample / samplesPerPeak);
    const auto lastPeak = juce::jmin ((juce::int64) peaks.size(),
                                      juce::jmax (firstPeak + 1, endSample / samplesPerPeak));

    float loudest = 0.0f;
    for (auto p = firstPeak; p < lastPeak; ++p)
        loudest = juce::jmax (loudest, peaks[(size_t) p]);

    return loudest;
}

juce::File AudioClip::saveToWavFile (const juce::File& folder) const
{
    if (getLength() <= 0)
        return {};

    folder.createDirectory();
    const auto file = folder.getNonexistentChildFile (
        "Take " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S"), ".wav");

    // Mono, 24-bit WAV.
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                   .withSampleRate (sampleRate)
                                                   .withNumChannels (1)
                                                   .withBitsPerSample (24));
    if (writer == nullptr)
        return {};

    writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
    return file;
}

//==============================================================================
// AudioTrack

void AudioTrack::addPlayback (juce::AudioBuffer<float>& output, int startSample, int numSamples,
                              double blockStartBeat, double samplesPerBeat) const
{
    const juce::SpinLock::ScopedTryLockType tryLock (lock);
    if (! tryLock.isLocked())
        return; // the UI is changing the regions right this instant: skip this block

    const float gain = volume.load();

    for (const auto& region : regions)
    {
        const auto* samples = region.clip->audio.getReadPointer (0);

        // Which sample of the region lines up with the first sample of this block?
        // (Negative = the region hasn't started yet.)
        const auto firstIndex = (juce::int64) std::llround ((blockStartBeat - region.startBeat) * samplesPerBeat);

        for (int i = 0; i < numSamples; ++i)
        {
            const auto index = firstIndex + i;
            if (index < 0)
                continue;
            if (index >= region.length)
                break;

            const float sample = samples[region.clipOffset + index] * gain;
            for (int channel = 0; channel < output.getNumChannels(); ++channel)
                output.addSample (channel, startSample + i, sample);
        }
    }
}

std::vector<AudioRegion> AudioTrack::getRegions() const
{
    const juce::SpinLock::ScopedLockType scopedLock (lock);
    return regions;
}

void AudioTrack::setRegions (std::vector<AudioRegion> newRegions)
{
    {
        const juce::SpinLock::ScopedLockType scopedLock (lock);
        std::swap (regions, newRegions); // a quick swap while locked...
    }
    // ...and the OLD regions are freed here, after unlocking, on the UI thread.
}
