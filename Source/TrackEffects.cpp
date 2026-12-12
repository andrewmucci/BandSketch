#include "TrackEffects.h"

juce::String TrackEffects::getKnobName (int knob)
{
    switch (knob)
    {
        case warmth:     return "Warmth";
        case brightness: return "Brightness";
        case punch:      return "Punch";
        case drive:      return "Drive";
        case echo:       return "Echo";
        case space:      return "Space";
        default:         return {};
    }
}

TrackEffects::KnobValues TrackEffects::getDefaults()
{
    return { 0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f };
}

TrackEffects::KnobValues TrackEffects::getAllKnobs() const
{
    KnobValues values;
    for (size_t i = 0; i < values.size(); ++i)
        values[i] = knobs[i];
    return values;
}

void TrackEffects::setAllKnobs (const KnobValues& values)
{
    for (size_t i = 0; i < values.size(); ++i)
        knobs[i] = values[i];
}

//==============================================================================

void TrackEffects::prepare (double newSampleRate, int maximumBlockSize)
{
    // Everything that allocates memory happens here, while the audio is stopped.
    sampleRate = newSampleRate;
    const juce::dsp::ProcessSpec stereo { newSampleRate, (juce::uint32) maximumBlockSize, 2 };

    for (auto* filters : { &lowShelf, &highShelf })
        for (auto& filter : *filters)
        {
            // Make it a 2nd-order ("biquad") filter now, so later updates don't allocate.
            *filter.coefficients = juce::dsp::IIR::ArrayCoefficients<float>::makeLowShelf (newSampleRate, 200.0f, 0.7f, 1.0f);
            filter.reset();
            filter.processSample (0.0f);
            filter.reset();
        }

    compressor.prepare (stereo);
    compressor.setAttack (10.0f);
    compressor.setRelease (120.0f);

    echoLine.setMaximumDelayInSamples ((int) (newSampleRate * 2.5)); // enough for a dotted 8th at 40 BPM
    echoLine.prepare (stereo);

    reverb.setSampleRate (newSampleRate);
    reverb.reset();

    settingsNeedUpdate = true;
}

void TrackEffects::reset()
{
    for (auto* filters : { &lowShelf, &highShelf })
        for (auto& filter : *filters)
            filter.reset();
    compressor.reset();
    echoLine.reset();
    reverb.reset();
}

void TrackEffects::updateSettings()
{
    KnobValues now = getAllKnobs();
    if (now == appliedKnobs && ! settingsNeedUpdate)
        return; // nothing moved
    appliedKnobs = now;
    settingsNeedUpdate = false;

    // Warmth / Brightness: centre = 0 dB, either end = -9 or +9 dB.
    const auto lowGain  = juce::Decibels::decibelsToGain ((now[warmth] - 0.5f) * 18.0f);
    const auto highGain = juce::Decibels::decibelsToGain ((now[brightness] - 0.5f) * 18.0f);
    for (auto& filter : lowShelf)
        *filter.coefficients = juce::dsp::IIR::ArrayCoefficients<float>::makeLowShelf (sampleRate, 200.0f, 0.7f, lowGain);
    for (auto& filter : highShelf)
        *filter.coefficients = juce::dsp::IIR::ArrayCoefficients<float>::makeHighShelf (sampleRate, 6000.0f, 0.7f, highGain);

    // Punch: lower threshold and higher ratio as you turn it up, then make up the lost volume.
    compressor.setThreshold (-now[punch] * 30.0f);
    compressor.setRatio (1.0f + now[punch] * 5.0f);
    punchMakeUpGain = juce::Decibels::decibelsToGain (now[punch] * 10.0f);

    // Drive: how hard we push into the saturation curve.
    driveAmount = 1.0f + now[drive] * 15.0f;

    // Space: more reverb, and a little less of the dry sound, as you turn it up.
    juce::Reverb::Parameters reverbSettings;
    reverbSettings.roomSize = 0.75f;
    reverbSettings.damping = 0.5f;
    reverbSettings.width = 1.0f;
    reverbSettings.wetLevel = now[space] * 0.6f;
    reverbSettings.dryLevel = 1.0f - now[space] * 0.3f;
    reverb.setParameters (reverbSettings);
}

void TrackEffects::process (juce::AudioBuffer<float>& buffer, int numSamples, double samplesPerBeat)
{
    updateSettings();
    const auto& k = appliedKnobs;
    auto* left = buffer.getWritePointer (0);
    auto* right = buffer.getWritePointer (1);

    // 1 + 2. Warmth and Brightness (skipped when both knobs are in the middle).
    if (k[warmth] != 0.5f || k[brightness] != 0.5f)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            left[i]  = highShelf[0].processSample (lowShelf[0].processSample (left[i]));
            right[i] = highShelf[1].processSample (lowShelf[1].processSample (right[i]));
        }
    }

    // 3. Punch.
    if (k[punch] > 0.0f)
    {
        auto block = juce::dsp::AudioBlock<float> (buffer).getSubBlock (0, (size_t) numSamples);
        juce::dsp::ProcessContextReplacing<float> context (block);
        compressor.process (context);
        buffer.applyGain (0, numSamples, punchMakeUpGain);
    }

    // 4. Drive: tanh is a smooth "soft clipping" curve. Dividing by tanh(drive)
    //    keeps a full-volume signal at about the same level.
    if (k[drive] > 0.0f)
    {
        const float normalise = 1.0f / std::tanh (driveAmount);
        for (int i = 0; i < numSamples; ++i)
        {
            left[i]  = std::tanh (left[i] * driveAmount) * normalise;
            right[i] = std::tanh (right[i] * driveAmount) * normalise;
        }
    }

    // 5. Echo: each repeat is fed back in, a bit quieter each time.
    if (k[echo] > 0.0f)
    {
        const float delaySamples = juce::jmin ((float) (samplesPerBeat * 0.75), (float) echoLine.getMaximumDelayInSamples() - 1.0f);
        const float feedback = 0.2f + k[echo] * 0.4f;
        const float mix = k[echo] * 0.5f;

        for (int i = 0; i < numSamples; ++i)
        {
            const float echoLeft = echoLine.popSample (0, delaySamples);
            const float echoRight = echoLine.popSample (1, delaySamples);
            echoLine.pushSample (0, left[i] + echoLeft * feedback);
            echoLine.pushSample (1, right[i] + echoRight * feedback);
            left[i] += echoLeft * mix;
            right[i] += echoRight * mix;
        }
    }

    // 6. Space.
    if (k[space] > 0.0f)
        reverb.processStereo (left, right, numSamples);
}
