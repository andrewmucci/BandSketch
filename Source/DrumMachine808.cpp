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

// Each kit's dials.
struct DrumMachine808::KitSound
{
    // Kick: a sine that drops from (base + sweep) to base Hz.
    double kickBase, kickSweep, kickSweepTime, kickDecay;
    float kickDrive, kickClick;
    // Snare: two tones plus filtered noise.
    double snareTone1, snareTone2, snareToneDecay, snareNoiseDecay, snareHighPass;
    float snareToneMix, snareNoiseMix;
    // Clap and hats.
    double clapFrequency, clapTail, hatHighPass, closedHatDecay, openHatDecay;
    float hatMetalMix;
    // Toms: pitch (1 = the 808's) and length.
    double tomPitch, tomDecay;
    // The "dusty" filter: 0 = off.
    double lowPass;
    int bits, holdSamples;
    float gain;
};

namespace
{
    using KitSound = DrumMachine808::KitSound;

    //                kick: base sweep  time   decay drive click | snare: tone1 tone2 toneDec noiseDec highPass toneMix noiseMix
    //                clap: freq tail | hats: highPass closed open metal | toms: pitch decay | lowPass bits hold | gain
    const KitSound kitSounds[DrumMachine808::numKits]
    {
        /* 808   */ { 48.0, 110.0, 0.035, 0.45, 1.6f, 0.25f,   185.0, 330.0, 0.060, 0.13, 1500.0, 0.55f, 0.80f,
                      1100.0, 0.12,   7000.0, 0.035, 0.30, 0.70f,   1.0, 0.22,   0.0, 0, 0,   1.0f },
        /* Dance */ { 52.0, 160.0, 0.020, 0.28, 2.6f, 0.45f,   200.0, 360.0, 0.045, 0.11, 2500.0, 0.40f, 0.95f,
                      1400.0, 0.18,   8500.0, 0.030, 0.22, 0.45f,   1.1, 0.18,   0.0, 0, 0,   0.95f },
        /* Lo-Fi */ { 55.0,  70.0, 0.040, 0.30, 1.2f, 0.10f,   170.0, 290.0, 0.070, 0.16,  900.0, 0.60f, 0.60f,
                       900.0, 0.10,   5000.0, 0.050, 0.25, 0.40f,   0.9, 0.25,   4200.0, 8, 3,   1.35f },
        /* Trap  */ { 42.0,  90.0, 0.050, 1.10, 2.0f, 0.30f,   220.0, 400.0, 0.040, 0.09, 3000.0, 0.45f, 1.00f,
                      1300.0, 0.14,   9500.0, 0.022, 0.35, 0.60f,   1.0, 0.30,   0.0, 0, 0,   0.9f },
    };
}

const DrumMachine808::KitSound& DrumMachine808::getKitSound() const
{
    return kitSounds[juce::jlimit (0, (int) numKits - 1, kit.load())];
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

void DrumMachine808::render (juce::AudioBuffer<float>& output, int startSample, int numSamples, const juce::MidiBuffer& midi,
                             int onlyDrum, float level)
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
                if (const int drum = drumForNote (message.getNoteNumber()); drum >= 0 && (onlyDrum < 0 || drum == onlyDrum))
                    hit (drum, message.getVelocity());
            ++nextEvent;
        }

        float sample = 0.0f;
        for (int drum = 0; drum < numDrums; ++drum)
            if (voices[(size_t) drum].active)
                sample += nextSample (drum, voices[(size_t) drum]);

        // Lo-Fi: darker (a gentle low-pass), then fewer bits and a lower sample
        // rate (each sample held for a few), like an old sampler.
        const auto& sound = getKitSound();
        if (sound.lowPass > 0.0)
        {
            const float amount = (float) (1.0 - std::exp (-twoPi * sound.lowPass / sampleRate));
            lowPassState += amount * (sample - lowPassState);
            sample = lowPassState;
        }
        if (sound.holdSamples > 1)
        {
            if (holdCounter <= 0)
            {
                const float steps = (float) (1 << (sound.bits - 1));
                heldSample = std::round (sample * steps) / steps;
                holdCounter = sound.holdSamples;
            }
            --holdCounter;
            sample = heldSample;
        }

        // A soft limit: quiet sounds pass unchanged, and the loudest moments (kick,
        // snare and crash together) are rounded off instead of clipping harshly.
        sample = std::tanh (sample * 0.8f * sound.gain);
        for (int channel = 0; channel < numChannels; ++channel)
            output.addSample (channel, startSample + i, sample * level);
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

    const auto& sound = getKitSound();
    voice.length = drum == kick ? juce::jmax (drumLengths[(size_t) kick], sound.kickDecay * 5.0)
                                : drumLengths[(size_t) drum];

    // Set up the filters that shape each drum's noise or metal.
    const auto highPass = [this] (double frequency) { return juce::IIRCoefficients::makeHighPass (sampleRate, frequency); };
    const auto bandPass = [this] (double frequency, double q) { return juce::IIRCoefficients::makeBandPass (sampleRate, frequency, q); };

    switch (drum)
    {
        case snare:     voice.filterA.setCoefficients (highPass (sound.snareHighPass));        break;
        case clap:      voice.filterA.setCoefficients (bandPass (sound.clapFrequency, 1.2));   break;
        case rimShot:   voice.filterA.setCoefficients (highPass (3000.0));     break;
        case cowbell:   voice.filterA.setCoefficients (bandPass (800.0, 2.0));  break;
        case closedHat:
        case openHat:
        case cymbal:
            voice.filterA.setCoefficients (highPass (drum == cymbal ? 5000.0 : sound.hatHighPass));
            voice.filterB.setCoefficients (highPass (drum == cymbal ? 5000.0 : sound.hatHighPass)); // twice = steeper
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
    const auto& k = getKitSound();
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
            const double frequency = k.kickBase + k.kickSweep * std::exp (-t / k.kickSweepTime); // the fast pitch drop
            const float body = sine (advance (p[0], frequency, sampleRate)) * decay (t, k.kickDecay);
            s = std::tanh (k.kickDrive * body) + noise() * k.kickClick * decay (t, 0.003);
            break;
        }
        case snare:
        {
            const float tone = (sine (advance (p[0], k.snareTone1, sampleRate)) * 0.6f
                              + sine (advance (p[1], k.snareTone2, sampleRate)) * 0.4f) * decay (t, k.snareToneDecay);
            const float snares = voice.filterA.processSingleSampleRaw (noise()) * decay (t, k.snareNoiseDecay);
            s = tone * k.snareToneMix + snares * k.snareNoiseMix;
            break;
        }
        case clap:
        {
            // Three quick bursts 10 ms apart, then the tail.
            const float envelope = t < 0.03 ? decay (std::fmod (t, 0.01), 0.002) : decay (t - 0.03, k.clapTail);
            s = voice.filterA.processSingleSampleRaw (noise()) * envelope * 1.6f;
            break;
        }
        case closedHat:
        case openHat:
        {
            const float sound = metal() * k.hatMetalMix + noise() * (1.0f - k.hatMetalMix);
            s = voice.filterB.processSingleSampleRaw (voice.filterA.processSingleSampleRaw (sound))
                * decay (t, drum == closedHat ? k.closedHatDecay : k.openHatDecay) * 0.9f;
            break;
        }
        case lowTom:
        case midTom:
        case highTom:
        {
            const double base = (drum == lowTom ? 80.0 : drum == midTom ? 120.0 : 170.0) * k.tomPitch;
            const double frequency = base * (1.0 + 0.6 * std::exp (-t / 0.03));
            s = sine (advance (p[0], frequency, sampleRate)) * decay (t, k.tomDecay);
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

    if (t > voice.length)
        voice.active = false; // it's faded away

    return s * voice.level * voice.choke;
}
