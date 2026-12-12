#include "DrumMachine808.h"

namespace
{
    constexpr double twoPi = juce::MathConstants<double>::twoPi;

    // The six "metal" pitches the real 808 uses for its hats and cymbal.
    constexpr std::array<double, 6> metalFrequencies { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };

    // How long each drum rings before we stop working it out (seconds).
    constexpr std::array<double, DrumMachine808::numDrums> drumLengths
        { 1.8, 0.6, 0.8, 0.3, 1.5, 1.2, 1.2, 1.2, 0.12, 1.0, 4.0 };

    // A fade: 1 at the start, about a third after `seconds`.
    float decay (double time, double seconds) { return (float) std::exp (-time / seconds); }

    // Moves an oscillator on by one sample; returns its new position (0 to 1).
    double advance (double& phase, double frequency, double sampleRate)
    {
        phase += frequency / sampleRate;
        phase -= std::floor (phase);
        return phase;
    }

    float sine (double phase)   { return (float) std::sin (twoPi * phase); }
    float square (double phase) { return phase < 0.5 ? 1.0f : -1.0f; }
}

int DrumMachine808::drumForNote (int note)
{
    switch (note)
    {
        case 35: case 36:          return kick;
        case 37:                   return rimShot;
        case 38: case 40:          return snare;
        case 39:                   return clap;
        case 42: case 44:          return closedHat;
        case 46:                   return openHat;
        case 41: case 43:          return lowTom;
        case 45: case 47:          return midTom;
        case 48: case 50:          return highTom;
        case 56:                   return cowbell;
        case 49: case 51: case 52:
        case 55: case 57: case 59: return cymbal;
        default:                   return -1;
    }
}

void DrumMachine808::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    allNotesOff();
}

void DrumMachine808::allNotesOff()
{
    for (auto& voice : voices)
        voice.active = false;
}

void DrumMachine808::render (juce::AudioBuffer<float>& output, int startSample, int numSamples, const juce::MidiBuffer& midi)
{
    // Each drum starts on the exact sample its key was hit.
    auto nextEvent = midi.begin();
    const int numChannels = output.getNumChannels();

    for (int i = 0; i < numSamples; ++i)
    {
        while (nextEvent != midi.end() && (*nextEvent).samplePosition <= i)
        {
            const auto message = (*nextEvent).getMessage();
            if (message.isNoteOn())
                if (const int drum = drumForNote (message.getNoteNumber()); drum >= 0)
                    hit (drum, message.getVelocity());
            ++nextEvent;
        }

        float sample = 0.0f;
        for (int drum = 0; drum < numDrums; ++drum)
            if (voices[(size_t) drum].active)
                sample += nextSample (drum, voices[(size_t) drum]);

        sample *= 0.8f;
        for (int channel = 0; channel < numChannels; ++channel)
            output.addSample (channel, startSample + i, sample);
    }
    // (Drums are "one-shots": letting go of a key doesn't stop them.)
}

void DrumMachine808::hit (int drum, int velocity)
{
    auto& voice = voices[(size_t) drum];
    voice.active = true;
    voice.time = 0.0;
    voice.level = 0.25f + 0.75f * (float) velocity / 127.0f;
    voice.choke = 1.0f;
    voice.choking = false;
    voice.phases.fill (0.0);

    // Set up the filters that shape each drum's noise or metal.
    const auto highPass = [this] (double frequency) { return juce::IIRCoefficients::makeHighPass (sampleRate, frequency); };
    const auto bandPass = [this] (double frequency, double q) { return juce::IIRCoefficients::makeBandPass (sampleRate, frequency, q); };

    switch (drum)
    {
        case snare:     voice.filterA.setCoefficients (highPass (1500.0));     break;
        case clap:      voice.filterA.setCoefficients (bandPass (1100.0, 1.2)); break;
        case rimShot:   voice.filterA.setCoefficients (highPass (3000.0));     break;
        case cowbell:   voice.filterA.setCoefficients (bandPass (800.0, 2.0));  break;
        case closedHat:
        case openHat:
        case cymbal:
            voice.filterA.setCoefficients (highPass (drum == cymbal ? 5000.0 : 7000.0));
            voice.filterB.setCoefficients (highPass (drum == cymbal ? 5000.0 : 7000.0)); // twice = steeper
            break;
        default: break;
    }
    voice.filterA.reset();
    voice.filterB.reset();

    // A closed hat cuts off a ringing open hat (like closing the real hi-hat pedal).
    if (drum == closedHat && voices[openHat].active)
        voices[openHat].choking = true;
}

float DrumMachine808::nextSample (int drum, Voice& voice)
{
    const double t = voice.time;
    voice.time += 1.0 / sampleRate;
    auto& p = voice.phases;
    float s = 0.0f;

    // The metal: six square waves at clashing pitches.
    const auto metal = [&]
    {
        float sum = 0.0f;
        for (size_t i = 0; i < metalFrequencies.size(); ++i)
            sum += square (advance (p[i], metalFrequencies[i], sampleRate));
        return sum / 6.0f;
    };

    switch (drum)
    {
        case kick:
        {
            const double frequency = 48.0 + 110.0 * std::exp (-t / 0.035); // the fast pitch drop
            const float body = sine (advance (p[0], frequency, sampleRate)) * decay (t, 0.45);
            s = std::tanh (1.6f * body) + noise() * 0.25f * decay (t, 0.003);
            break;
        }
        case snare:
        {
            const float tone = (sine (advance (p[0], 185.0, sampleRate)) * 0.6f
                              + sine (advance (p[1], 330.0, sampleRate)) * 0.4f) * decay (t, 0.06);
            const float snares = voice.filterA.processSingleSampleRaw (noise()) * decay (t, 0.13);
            s = tone * 0.55f + snares * 0.8f;
            break;
        }
        case clap:
        {
            // Three quick bursts 10 ms apart, then the tail.
            const float envelope = t < 0.03 ? decay (std::fmod (t, 0.01), 0.002) : decay (t - 0.03, 0.12);
            s = voice.filterA.processSingleSampleRaw (noise()) * envelope * 1.6f;
            break;
        }
        case closedHat:
        case openHat:
        {
            const float sound = metal() * 0.7f + noise() * 0.3f;
            s = voice.filterB.processSingleSampleRaw (voice.filterA.processSingleSampleRaw (sound))
                * decay (t, drum == closedHat ? 0.035 : 0.3) * 0.9f;
            break;
        }
        case lowTom:
        case midTom:
        case highTom:
        {
            const double base = drum == lowTom ? 80.0 : drum == midTom ? 120.0 : 170.0;
            const double frequency = base * (1.0 + 0.6 * std::exp (-t / 0.03));
            s = sine (advance (p[0], frequency, sampleRate)) * decay (t, 0.22);
            break;
        }
        case rimShot:
        {
            s = sine (advance (p[0], 1700.0, sampleRate)) * decay (t, 0.012) * 0.6f
              + voice.filterA.processSingleSampleRaw (noise()) * decay (t, 0.006) * 0.5f;
            break;
        }
        case cowbell:
        {
            const float tone = (square (advance (p[0], 540.0, sampleRate)) + square (advance (p[1], 800.0, sampleRate))) * 0.5f;
            s = voice.filterA.processSingleSampleRaw (tone) * (0.6f * decay (t, 0.02) + 0.4f * decay (t, 0.25));
            break;
        }
        case cymbal:
        {
            const float sound = metal() * 0.6f + noise() * 0.4f;
            s = voice.filterB.processSingleSampleRaw (voice.filterA.processSingleSampleRaw (sound)) * decay (t, 0.9) * 0.7f;
            break;
        }
        default: break;
    }

    // Choked (an open hat cut off by a closed one): fade out in a few milliseconds.
    if (voice.choking)
    {
        voice.choke *= (float) std::exp (-1.0 / (0.005 * sampleRate));
        if (voice.choke < 0.001f)
            voice.active = false;
    }

    if (t > drumLengths[(size_t) drum])
        voice.active = false; // it's faded away

    return s * voice.level * voice.choke;
}
