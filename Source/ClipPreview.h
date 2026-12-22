#pragma once
// ClipPreview.h - plays a short stretch of one recording by itself: no fader, no
// effects, no other tracks. Check My Mix uses it so you can hear a distorted
// moment, even on a track that's turned all the way down.

#include <juce_audio_basics/juce_audio_basics.h>
#include "AudioTrack.h"

class ClipPreview
{
public:
    // --- UI thread ---
    // Plays samples `from` to `to` of the clip (its own samples).
    void play (std::shared_ptr<const AudioClip> newClip, juce::int64 from, juce::int64 to)
    {
        if (newClip == nullptr)
            return;
        from = juce::jlimit ((juce::int64) 0, newClip->getLength(), from);
        to = juce::jlimit (from, newClip->getLength(), to);
        const juce::SpinLock::ScopedLockType sl (lock);
        std::swap (clip, newClip); // (the old one is let go after the lock, on this thread)
        start = (double) from;
        end = (double) to;
        position = start;
        playing = true;
    }

    void stop() { playing = false; }
    bool isPlaying() const { return playing.load(); }

    // --- Audio thread ---
    void addTo (juce::AudioBuffer<float>& output, int startSample, int numSamples, double outputSampleRate)
    {
        if (! playing.load())
            return;
        const juce::SpinLock::ScopedTryLockType sl (lock);
        if (! sl.isLocked() || clip == nullptr || outputSampleRate <= 0.0)
            return;

        const auto& audio = clip->audio;
        const double step = clip->sampleRate / outputSampleRate; // (a clip at another rate keeps its speed)
        const double fade = clip->sampleRate * 0.01;             // 10 ms in and out, so it doesn't click
        const int last = audio.getNumSamples() - 1;
        for (int i = 0; i < numSamples; ++i)
        {
            if (position >= end || (int) position > last)
            {
                playing = false;
                return;
            }
            const int index = (int) position;
            const float part = (float) (position - index);
            const float gain = level * (float) juce::jlimit (0.0, 1.0, juce::jmin (position - start, end - position) / fade);
            for (int ch = 0; ch < output.getNumChannels(); ++ch)
            {
                const auto* in = audio.getReadPointer (juce::jmin (ch, audio.getNumChannels() - 1));
                output.addSample (ch, startSample + i, gain * (in[index] + part * (in[juce::jmin (index + 1, last)] - in[index])));
            }
            position += step;
        }
    }

    static constexpr float level = 0.5f; // these are the loudest moments there are, so play them at half level

private:
    juce::SpinLock lock;
    std::shared_ptr<const AudioClip> clip;
    double start = 0.0, end = 0.0, position = 0.0;
    std::atomic<bool> playing { false };
};
