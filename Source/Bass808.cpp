#include "Bass808.h"

namespace
{
    // The sound's character. Change these to taste.
    constexpr double glideSeconds      = 0.06;  // how long a slide takes (roughly)
    constexpr double pitchDropSemis    = 14.0;  // the punch: start this far above the note...
    constexpr double pitchDropSeconds  = 0.03;  // ...and fall back down this fast
    constexpr double sustainSeconds    = 2.5;   // the tail fades this slowly while you hold the key
    constexpr double releaseSeconds    = 0.12;  // and this fast once you let go
    constexpr double attackSeconds     = 0.002; // a tiny fade-in, so notes don't click
    constexpr float saturation         = 1.6f;  // how rounded-off the sine is (adds harmonics)
    constexpr float outputGain         = 0.7f;

    // "Multiply by this every sample" so something shrinks to about a third in `seconds`.
    double decayPerSample (double seconds, double rate) { return std::exp (-1.0 / (seconds * rate)); }
}

void Bass808::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    glideCoefficient = 1.0 - decayPerSample (glideSeconds / 3.0, sampleRate);
    pitchDropDecay = decayPerSample (pitchDropSeconds, sampleRate);
    sustainDecay = (float) decayPerSample (sustainSeconds, sampleRate);
    releaseDecay = (float) decayPerSample (releaseSeconds, sampleRate);
    attackStep = (float) (1.0 / juce::jmax (1.0, attackSeconds * sampleRate));
    allNotesOff();
}

void Bass808::allNotesOff()
{
    numHeld = 0;
    pedalDown = false;
    stage = Stage::idle;
    envelope = 0.0f;
}

void Bass808::render (juce::AudioBuffer<float>& output, int startSample, int numSamples, const juce::MidiBuffer& midi)
{
    // Play up to each MIDI message, handle it, carry on: so every note starts on its exact sample.
    int position = startSample;
    const int end = startSample + numSamples;

    for (const auto metadata : midi)
    {
        const int messagePosition = juce::jlimit (startSample, end, startSample + metadata.samplePosition);
        renderSamples (output, position, messagePosition);
        handleMessage (metadata.getMessage());
        position = messagePosition;
    }

    renderSamples (output, position, end);
}

void Bass808::handleMessage (const juce::MidiMessage& message)
{
    if (message.isNoteOn())
    {
        const int note = message.getNoteNumber();
        const bool glide = numHeld > 0 && stage == Stage::playing; // already holding a key = slide to the new one

        if (numHeld < (int) heldKeys.size())
            heldKeys[(size_t) numHeld++] = note;

        if (glide)
            targetNote = note;
        else
            startNote (note, message.getVelocity());
    }
    else if (message.isNoteOff())
    {
        // Forget this key...
        const int note = message.getNoteNumber();
        for (int i = 0; i < numHeld; ++i)
            if (heldKeys[(size_t) i] == note)
            {
                for (int j = i; j < numHeld - 1; ++j)
                    heldKeys[(size_t) j] = heldKeys[(size_t) j + 1];
                --numHeld;
                break;
            }

        // ...then glide back to the newest key still held, or let the note go.
        if (numHeld > 0)
            targetNote = heldKeys[(size_t) numHeld - 1];
        else if (! pedalDown)
            release();
    }
    else if (message.isSustainPedalOn())
    {
        pedalDown = true;
    }
    else if (message.isSustainPedalOff())
    {
        pedalDown = false;
        if (numHeld == 0)
            release();
    }
    else if (message.isPitchWheel())
    {
        bendSemitones = (message.getPitchWheelValue() - 8192) / 8192.0 * 2.0;
    }
    else if (message.isAllNotesOff() || message.isAllSoundOff())
    {
        numHeld = 0;
        release();
    }
}

void Bass808::startNote (int note, int velocity)
{
    if (stage == Stage::idle)
        phase = 0.0; // start the wave from zero (no click); if it's still ringing, carry on smoothly

    currentNote = targetNote = note;
    pitchDrop = pitchDropSemis;
    level = 0.35f + 0.65f * (float) velocity / 127.0f; // harder = louder (but soft notes are still heard)
    attackSamplesLeft = (int) std::ceil (1.0f / attackStep);
    stage = Stage::playing;
}

void Bass808::release()
{
    if (stage == Stage::playing)
        stage = Stage::releasing;
}

void Bass808::renderSamples (juce::AudioBuffer<float>& output, int start, int end)
{
    if (stage == Stage::idle || end <= start)
        return;

    const float normalise = 1.0f / std::tanh (saturation);
    const int numChannels = output.getNumChannels();

    for (int i = start; i < end; ++i)
    {
        // Pitch: glide towards the target, plus the falling punch, plus the pitch wheel.
        currentNote += (targetNote - currentNote) * glideCoefficient;
        pitchDrop *= pitchDropDecay;
        const double frequency = 440.0 * std::pow (2.0, (currentNote + pitchDrop + bendSemitones - 69.0) / 12.0);

        // Volume shape: a tiny fade-in, a slow fade while held, a quicker one after you let go.
        if (attackSamplesLeft > 0)
        {
            envelope = juce::jmin (1.0f, envelope + attackStep);
            --attackSamplesLeft;
        }
        else
        {
            envelope *= stage == Stage::playing ? sustainDecay : releaseDecay;
        }

        const float sample = std::tanh (saturation * (float) std::sin (phase)) * normalise * envelope * level * outputGain;
        for (int channel = 0; channel < numChannels; ++channel)
            output.addSample (channel, i, sample);

        phase += juce::MathConstants<double>::twoPi * frequency / sampleRate;
        if (phase >= juce::MathConstants<double>::twoPi)
            phase -= juce::MathConstants<double>::twoPi;

        if (stage == Stage::releasing && envelope < 0.0001f)
        {
            stage = Stage::idle; // faded out completely
            envelope = 0.0f;
            return;
        }
    }
}
