#include "Metronome.h"

void Metronome::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;

    // Make the click fade by about 63% every 20 milliseconds: short and snappy.
    decay = (float) std::exp (-1.0 / (0.02 * sampleRate));

    reset();
}

void Metronome::reset()
{
    envelope = 0.0f;
    phase = 0.0;
}

void Metronome::startClick (bool isFirstBeatOfBar)
{
    // Beat 1 of each bar is higher and louder, so you can hear where the bar starts.
    const double frequency = isFirstBeatOfBar ? 1600.0 : 1000.0;

    phaseIncrement = juce::MathConstants<double>::twoPi * frequency / sampleRate;
    phase = 0.0;
    envelope = isFirstBeatOfBar ? 1.0f : 0.6f;
}

void Metronome::render (juce::AudioBuffer<float>& buffer, int startSample, int numSamples,
                        double startBeat, double beatsPerSample,
                        int timeSigNumerator, int timeSigDenominator, double silentFromBeat)
{
    // Convert from quarter notes into "clicks". In x/4 a click is a quarter note (1.0).
    // In x/8 a click is an eighth note (0.5 quarter notes), so it clicks twice as often.
    const double quarterNotesPerClick = 4.0 / timeSigDenominator;
    const double startClickPos = startBeat / quarterNotesPerClick;
    const double clicksPerSample = beatsPerSample / quarterNotesPerClick;
    const double silentFromClick = silentFromBeat / quarterNotesPerClick - 1.0e-6;

    for (int i = 0; i < numSamples; ++i)
    {
        // Does a whole click land on this sample? (e.g. the position goes from 2.9997 to 3.0001)
        const double clickPosNow = startClickPos + i * clicksPerSample;
        const double nextWholeClick = std::ceil (clickPosNow);

        if (nextWholeClick < clickPosNow + clicksPerSample && nextWholeClick < silentFromClick)
            startClick ((juce::int64) nextWholeClick % timeSigNumerator == 0); // accent on the bar's first click

        // Generate one sample of the ringing click, if there is one.
        if (envelope > 0.0001f)
        {
            const auto sample = (float) std::sin (phase) * envelope * volume;
            phase += phaseIncrement;
            envelope *= decay;

            for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
                buffer.addSample (channel, startSample + i, sample);
        }
    }
}
