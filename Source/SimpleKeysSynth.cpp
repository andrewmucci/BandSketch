#include "SimpleKeysSynth.h"

namespace
{
    // A "sound" describes which notes an instrument can play. Ours plays all of them.
    struct SimpleKeysSound : public juce::SynthesiserSound
    {
        bool appliesToNote (int) override    { return true; }
        bool appliesToChannel (int) override { return true; }
    };

    // A "voice" plays ONE note. The Synthesiser owns several so you can play chords.
    class SimpleKeysVoice : public juce::SynthesiserVoice
    {
    public:
        explicit SimpleKeysVoice (const std::atomic<float>& volumeToUse) : volume (volumeToUse) {}

        bool canPlaySound (juce::SynthesiserSound* sound) override
        {
            return dynamic_cast<SimpleKeysSound*> (sound) != nullptr;
        }

        void startNote (int midiNoteNumber, float velocity, juce::SynthesiserSound*, int) override
        {
            const double sampleRate = getSampleRate();
            const double frequency = juce::MidiMessage::getMidiNoteInHertz (midiNoteNumber);

            // Low notes ring for about 4 seconds, high notes for about 0.6 seconds, like a real piano.
            const double ringTime = juce::jmap ((double) juce::jlimit (21, 108, midiNoteNumber),
                                                21.0, 108.0, 4.0, 0.6);

            // Harder hits bring out more of the upper overtones (a brighter tone).
            const float brightness = 0.4f + 0.6f * velocity;
            const float partialAmounts[numPartials] = { 1.0f, 0.45f * brightness, 0.2f * brightness, 0.1f * brightness };

            for (int k = 0; k < numPartials; ++k)
            {
                const double partialFrequency = frequency * (k + 1);
                phases[k] = 0.0;
                phaseIncrements[k] = juce::MathConstants<double>::twoPi * partialFrequency / sampleRate;

                // Skip overtones too high for the sample rate (they'd sound harsh and glitchy).
                levels[k] = partialFrequency < sampleRate * 0.45 ? partialAmounts[k] : 0.0f;

                // Overtone k fades (k + 1) times faster than the fundamental.
                decays[k] = (float) std::exp (-1.0 / (ringTime / (k + 1) * sampleRate));
            }

            noteGain = 0.25f * std::pow (velocity, 1.5f); // soft hits are noticeably quieter
            attack = 0.0f;
            attackStep = (float) (1.0 / (0.003 * sampleRate)); // 3 ms fade-in avoids a click
            release = 1.0f;
            isReleasing = false;
        }

        void stopNote (float, bool allowTailOff) override
        {
            if (allowTailOff)
            {
                // Key released (and no sustain pedal): fade out over roughly 120 ms.
                isReleasing = true;
                releaseDecay = (float) std::exp (-1.0 / (0.12 * getSampleRate()));
            }
            else
            {
                clearCurrentNote(); // stop immediately
            }
        }

        void pitchWheelMoved (int) override {}
        void controllerMoved (int, int) override {}

        void renderNextBlock (juce::AudioBuffer<float>& output, int startSample, int numSamples) override
        {
            if (! isVoiceActive())
                return;

            const float gain = noteGain * volume.load();

            for (int i = 0; i < numSamples; ++i)
            {
                float sample = 0.0f;

                for (int k = 0; k < numPartials; ++k)
                {
                    sample += (float) std::sin (phases[k]) * levels[k];
                    phases[k] += phaseIncrements[k];
                    if (phases[k] >= juce::MathConstants<double>::twoPi)
                        phases[k] -= juce::MathConstants<double>::twoPi;
                    levels[k] *= decays[k];
                }

                attack = juce::jmin (1.0f, attack + attackStep);
                if (isReleasing)
                    release *= releaseDecay;

                const float out = sample * gain * attack * release;

                for (int channel = 0; channel < output.getNumChannels(); ++channel)
                    output.addSample (channel, startSample + i, out);

                // Finished? (key released and faded out, or the note died away naturally)
                if ((isReleasing && release < 0.0005f) || levels[0] < 0.0005f)
                {
                    clearCurrentNote(); // frees this voice for the next key
                    break;
                }
            }
        }

    private:
        static constexpr int numPartials = 4;

        const std::atomic<float>& volume;

        double phases[numPartials] {};
        double phaseIncrements[numPartials] {};
        float levels[numPartials] {};
        float decays[numPartials] {};

        float noteGain = 0.0f;
        float attack = 0.0f, attackStep = 0.0f;
        float release = 1.0f, releaseDecay = 1.0f;
        bool isReleasing = false;
    };
}

SimpleKeysSynth::SimpleKeysSynth()
{
    for (int i = 0; i < 16; ++i)
        addVoice (new SimpleKeysVoice (volume)); // the Synthesiser takes ownership

    addSound (new SimpleKeysSound());
}
