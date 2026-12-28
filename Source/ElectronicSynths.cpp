#include "ElectronicSynths.h"

namespace
{
    constexpr double twoPi = juce::MathConstants<double>::twoPi;

    // "Multiply by this every sample" so something shrinks to about a third in `seconds`.
    float decayPerSample (double seconds, double rate) { return (float) std::exp (-1.0 / (seconds * rate)); }

    double noteToHz (double note) { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }

    // The pitch wheel: up to 2 semitones either way.
    double wheelToSemitones (int wheel) { return (wheel - 8192) / 8192.0 * 2.0; }

    // A sawtooth wave with its sharp corner rounded off ("polyBLEP"), so high notes don't
    // make false low tones. phase and step: in turns (0 to 1).
    float saw (double phase, double step)
    {
        double value = 2.0 * phase - 1.0;
        if (phase < step)            { const double t = phase / step;         value -= t + t - t * t - 1.0; }
        else if (phase > 1.0 - step) { const double t = (phase - 1.0) / step; value -= t * t + t + t + 1.0; }
        return (float) value;
    }

    void advance (double& phase, double step) { phase += step; if (phase >= 1.0) phase -= 1.0; }

    // A low-pass filter that takes away what's above `cutoff`, steadily steeper (12 dB per octave).
    // ("Topology-preserving": it stays stable while the cutoff moves.)
    struct LowPassSettings
    {
        float g = 0.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
        void set (double cutoff, double resonance, double rate)
        {
            g = (float) std::tan (juce::MathConstants<double>::pi * juce::jlimit (20.0, rate * 0.45, cutoff) / rate);
            a1 = 1.0f / (1.0f + g * (g + (float) (1.0 / resonance)));
            a2 = g * a1;
            a3 = g * a2;
        }
    };
    float lowPass (const LowPassSettings& s, float input, float& memory1, float& memory2)
    {
        const float v3 = input - memory2;
        const float v1 = s.a1 * memory1 + s.a2 * v3;
        const float v2 = memory2 + s.a2 * memory1 + s.a3 * v3;
        memory1 = 2.0f * v1 - memory1;
        memory2 = 2.0f * v2 - memory2;
        return v2;
    }

    struct AnyNote : juce::SynthesiserSound
    {
        bool appliesToNote (int) override    { return true; }
        bool appliesToChannel (int) override { return true; }
    };

    constexpr int numVoices = 16; // notes at once (chords overlap while they fade)

    //==============================================================================
    // Electric Piano. Change these to taste.
    constexpr float pianoGain       = 0.225f;
    constexpr double pianoRelease   = 0.10;  // how fast it stops once you let go (seconds)
    constexpr double bellRatio      = 14.0;  // the tine: this many times higher than the note
    constexpr double swayHz         = 4.2;   // the left-right sway...
    constexpr float swayDepth       = 0.16f; // ...and how much of it

    class ElectricPianoVoice : public juce::SynthesiserVoice
    {
    public:
        bool canPlaySound (juce::SynthesiserSound*) override { return true; }

        void startNote (int noteNumber, float velocity, juce::SynthesiserSound*, int wheel) override
        {
            note = noteNumber;
            phase = std::fmod (noteNumber * 0.382, 1.0); // (so the notes of a chord don't all peak together)
            pitchWheelMoved (wheel);

            // High notes are shorter, plainer and a little quieter; hard hits growl.
            const double rate = getSampleRate();
            const float height = juce::jlimit (0.0f, 1.0f, (float) (noteNumber - 36) / 60.0f);
            level = pianoGain * std::pow (velocity, 1.2f) * (1.0f - 0.35f * height);
            ringDecay = decayPerSample (juce::jmap ((double) height, 4.2, 1.1), rate);
            growl = (0.25f + 1.0f * velocity * velocity) * (1.0f - 0.6f * height);
            growlDecay = decayPerSample (juce::jmap ((double) height, 0.9, 0.3), rate);
            // (The bell fades out for notes so high that it would be out of hearing.)
            const double bellHz = noteToHz (noteNumber) * (bellRatio + 1.0);
            bell = 0.24f * (0.35f + 0.65f * velocity) * (float) juce::jlimit (0.0, 1.0, 2.0 - bellHz / 7000.0);
            bellDecay = decayPerSample (0.22, rate);
            attack = 0.0f;
            attackStep = (float) (1.0 / (0.002 * rate));
            release = 1.0f;
            releasing = false;
        }

        void stopNote (float, bool allowTailOff) override
        {
            if (! allowTailOff) { clearCurrentNote(); return; }
            releasing = true;
            releaseDecay = decayPerSample (pianoRelease, getSampleRate());
        }

        void pitchWheelMoved (int wheel) override { step = noteToHz (note + wheelToSemitones (wheel)) / getSampleRate(); }
        void controllerMoved (int, int) override {}

        void renderNextBlock (juce::AudioBuffer<float>& output, int start, int numSamples) override
        {
            if (! isVoiceActive())
                return;
            for (int i = start; i < start + numSamples; ++i)
            {
                // Two sines, each shaken by a faster one ("FM"): the bar that hums, and the tine that rings.
                const double angle = twoPi * phase;
                const float hum  = (float) std::sin (angle + growl * std::sin (angle));
                const float ring = bell * (float) std::sin (angle * bellRatio);
                const float sample = (hum + ring) * level * attack * release;
                for (int channel = 0; channel < output.getNumChannels(); ++channel)
                    output.addSample (channel, i, sample);

                advance (phase, step);
                attack = juce::jmin (1.0f, attack + attackStep);
                level *= ringDecay;
                growl *= growlDecay;
                bell *= bellDecay;
                if (releasing)
                    release *= releaseDecay;
                if (level * release < 0.00002f)
                {
                    clearCurrentNote();
                    break;
                }
            }
        }

    private:
        int note = 60;
        double phase = 0.0, step = 0.0;
        float level = 0.0f, ringDecay = 1.0f, growl = 0.0f, growlDecay = 1.0f, bell = 0.0f, bellDecay = 1.0f;
        float attack = 0.0f, attackStep = 0.0f, release = 1.0f, releaseDecay = 1.0f;
        bool releasing = false;
    };

    //==============================================================================
    // Soft Pad
    constexpr float padGain        = 0.15f;
    constexpr double padFadeIn     = 0.28;  // seconds
    constexpr double padFadeOut    = 0.45;
    constexpr double padDetune     = 0.08;  // semitones: how far the outer two waves are from the middle one

    class SoftPadVoice : public juce::SynthesiserVoice
    {
    public:
        explicit SoftPadVoice (int seed) : random (seed) {}
        bool canPlaySound (juce::SynthesiserSound*) override { return true; }

        void startNote (int noteNumber, float velocity, juce::SynthesiserSound*, int wheel) override
        {
            note = noteNumber;
            pitchWheelMoved (wheel);
            for (auto& p : phases)
                p = random.nextDouble(); // (so the waves of a chord don't all peak together)
            memory = {};
            level = padGain * (0.35f + 0.65f * velocity);
            brightness = 0.6 + 0.6 * velocity;
            fade = 0.0f;
            opening = 0.0f;
            fadeInStep = 1.0f - decayPerSample (padFadeIn, getSampleRate());
            openStep = 1.0f - decayPerSample (0.9, getSampleRate());
            releasing = false;
            untilUpdate = 0;
        }

        void stopNote (float, bool allowTailOff) override
        {
            if (! allowTailOff) { clearCurrentNote(); return; }
            releasing = true;
            releaseDecay = decayPerSample (padFadeOut, getSampleRate());
        }

        void pitchWheelMoved (int wheel) override
        {
            for (int w = 0; w < 3; ++w)
                steps[(size_t) w] = noteToHz (note + wheelToSemitones (wheel) + (w - 1) * padDetune) / getSampleRate();
        }
        void controllerMoved (int, int) override {}

        void renderNextBlock (juce::AudioBuffer<float>& output, int start, int numSamples) override
        {
            if (! isVoiceActive())
                return;
            for (int i = start; i < start + numSamples; ++i)
            {
                if (--untilUpdate < 0) // the filter opens slowly (worked out every 16 samples: plenty)
                {
                    untilUpdate = 15;
                    const double hz = noteToHz (note);
                    filter.set ((350.0 + 1.6 * hz) * brightness * (0.45 + 0.55 * opening), 0.6, getSampleRate());
                }

                // Three waves: one to the left, one in the middle, one to the right.
                float waves[3];
                for (size_t w = 0; w < 3; ++w)
                {
                    waves[w] = saw (phases[w], steps[w]);
                    advance (phases[w], steps[w]);
                }
                const float gain = level * fade;
                const float left  = lowPass (filter, waves[0] + 0.7f * waves[1] + 0.25f * waves[2], memory[0], memory[1]) * gain;
                const float right = lowPass (filter, waves[2] + 0.7f * waves[1] + 0.25f * waves[0], memory[2], memory[3]) * gain;
                if (output.getNumChannels() > 1)
                {
                    output.addSample (0, i, left);
                    output.addSample (1, i, right);
                }
                else
                    output.addSample (0, i, 0.5f * (left + right));

                opening += (1.0f - opening) * openStep;
                if (! releasing)
                    fade += (1.0f - fade) * fadeInStep;
                else if ((fade *= releaseDecay) < 0.0002f)
                {
                    clearCurrentNote();
                    break;
                }
            }
        }

    private:
        juce::Random random;
        int note = 60, untilUpdate = 0;
        std::array<double, 3> phases {}, steps {};
        std::array<float, 4> memory {};
        LowPassSettings filter;
        double brightness = 1.0;
        float level = 0.0f, fade = 0.0f, fadeInStep = 0.0f, opening = 0.0f, openStep = 0.0f, releaseDecay = 1.0f;
        bool releasing = false;
    };

    //==============================================================================
    // Synth Bass
    constexpr float bassGain       = 0.75f;
    constexpr double bassAttack    = 0.003;
    constexpr double bassSettle    = 0.35;  // the start is louder; this fast it settles...
    constexpr float bassHeldLevel  = 0.62f; // ...to this, for as long as you hold the key
    constexpr double bassRelease   = 0.045;
    constexpr double bassPluck     = 0.13;  // how fast the bright start closes down
    constexpr double bassSlide     = 0.006;
}

//==============================================================================
ElectricPiano::ElectricPiano()
{
    for (int i = 0; i < numVoices; ++i)
        synth.addVoice (new ElectricPianoVoice()); // (the Synthesiser owns them)
    synth.addSound (new AnyNote());
}

void ElectricPiano::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    synth.setCurrentPlaybackSampleRate (newSampleRate);
}

void ElectricPiano::render (juce::AudioBuffer<float>& output, int startSample, int numSamples, const juce::MidiBuffer& midi)
{
    synth.renderNextBlock (output, midi, startSample, numSamples);
    if (output.getNumChannels() < 2)
        return;
    for (int i = startSample; i < startSample + numSamples; ++i)
    {
        const float sway = swayDepth * (float) std::sin (twoPi * swayPhase);
        output.setSample (0, i, output.getSample (0, i) * (1.0f + sway));
        output.setSample (1, i, output.getSample (1, i) * (1.0f - sway));
        advance (swayPhase, swayHz / sampleRate);
    }
}

//==============================================================================
SoftPad::SoftPad()
{
    for (int i = 0; i < numVoices; ++i)
        synth.addVoice (new SoftPadVoice (i + 1));
    synth.addSound (new AnyNote());
}

//==============================================================================
void SynthBass::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    allNotesOff();
}

void SynthBass::allNotesOff()
{
    numHeld = 0;
    pedalDown = keyDown = attacking = false;
    volume = pluck = low1 = low2 = 0.0f;
}

void SynthBass::render (juce::AudioBuffer<float>& output, int startSample, int numSamples, const juce::MidiBuffer& midi)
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

void SynthBass::handleMessage (const juce::MidiMessage& message)
{
    if (message.isNoteOn())
    {
        if (numHeld < (int) heldKeys.size())
            heldKeys[(size_t) numHeld++] = message.getNoteNumber();
        startNote (message.getNoteNumber(), message.getVelocity());
    }
    else if (message.isNoteOff())
    {
        const auto end = heldKeys.begin() + numHeld;
        const auto key = std::find (heldKeys.begin(), end, message.getNoteNumber());
        if (key == end)
            return;
        std::copy (key + 1, end, key);
        --numHeld;
        if (numHeld > 0)
            targetNote = heldKeys[(size_t) numHeld - 1]; // back to the key you're still holding
        else if (! pedalDown)
            keyDown = false;
    }
    else if (message.isSustainPedalOn())
        pedalDown = true;
    else if (message.isSustainPedalOff())
    {
        pedalDown = false;
        keyDown = keyDown && numHeld > 0;
    }
    else if (message.isPitchWheel())
        bendSemitones = wheelToSemitones (message.getPitchWheelValue());
    else if (message.isAllNotesOff() || message.isAllSoundOff())
    {
        numHeld = 0;
        keyDown = false;
    }
}

void SynthBass::startNote (int note, int velocity)
{
    targetNote = note;
    targetLevel = 0.35f + 0.65f * (float) velocity / 127.0f;
    if (volume < 0.001f) // silent: start fresh (else carry on smoothly from the last note)
    {
        currentNote = note;
        level = targetLevel;
        phase = 0.5; // (where a sawtooth crosses zero)
        subPhase = low1 = low2 = 0.0f;
    }
    pluck = 0.4f + 0.6f * (float) velocity / 127.0f;
    body = 1.0f;
    keyDown = attacking = true;
}

void SynthBass::renderSamples (juce::AudioBuffer<float>& output, int start, int end)
{
    if (! keyDown && volume < 0.0001f)
    {
        volume = 0.0f;
        return;
    }

    const float attackStep = 1.0f - decayPerSample (bassAttack / 3.0, sampleRate);
    const float settle = decayPerSample (bassSettle, sampleRate), release = decayPerSample (bassRelease, sampleRate);
    const float close = decayPerSample (bassPluck, sampleRate);
    const float slide = 1.0f - decayPerSample (bassSlide / 3.0, sampleRate);
    LowPassSettings filter;

    for (int i = start; i < end; ++i)
    {
        currentNote += (targetNote - currentNote) * slide;
        level += (targetLevel - level) * attackStep;
        const double hz = noteToHz (currentNote + bendSemitones);
        const double step = juce::jmin (0.45, hz / sampleRate);

        if (! keyDown)
            volume *= release;
        else
        {
            body = bassHeldLevel + (body - bassHeldLevel) * settle;
            if (attacking)
            {
                volume += (body - volume) * attackStep;
                attacking = std::abs (volume - body) > 0.001f;
            }
            else
                volume = body;
        }
        pluck *= close;

        // A sawtooth for the edge, a sine at the same pitch for the weight, and a filter that closes after the start.
        filter.set (hz * 2.2 + 120.0 + 2200.0 * pluck * pluck, 0.9, sampleRate);
        const float edge = lowPass (filter, saw (phase, step), low1, low2);
        const float weight = (float) std::sin (twoPi * subPhase);
        const float sample = std::tanh (1.3f * (0.55f * edge + 0.6f * weight)) * volume * level * bassGain;
        for (int channel = 0; channel < output.getNumChannels(); ++channel)
            output.addSample (channel, i, sample);

        advance (phase, step);
        advance (subPhase, step);
    }
}
