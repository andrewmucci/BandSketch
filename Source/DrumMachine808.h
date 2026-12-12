#pragma once
// DrumMachine808.h - the built-in drum machine: 808-style drums made from
// scratch (synthesized), so there's nothing to download.
//
// Each drum is built from simple ingredients:
//   Kick    - a sine wave whose pitch drops fast (the "boom"), plus a tiny click
//   Snare   - two tones (the drum's body) plus a burst of noise (the snares)
//   Clap    - noise in three quick bursts (several hands), then a short tail
//   Hi-hats - six square waves at odd, clashing pitches, filtered to just the
//             top end: that "metallic" sound is how the real 808 makes cymbals
//   Toms, rim shot, cowbell, cymbal - variations on the same ideas
//
// The keys follow the General MIDI drum layout, so your keyboard's drum pads
// play the right sounds: C1 (36) kick, D1 (38) snare, D#1 (39) clap,
// F#1 (42) closed hat, A#1 (46) open hat, and so on (see drumForNote).

#include <array>
#include <juce_audio_basics/juce_audio_basics.h>

class DrumMachine808
{
public:
    void prepare (double newSampleRate);
    void render (juce::AudioBuffer<float>& output, int startSample, int numSamples, const juce::MidiBuffer& midi);
    void allNotesOff();

    enum Drum { kick, snare, clap, closedHat, openHat, lowTom, midTom, highTom, rimShot, cowbell, cymbal, numDrums };
    static int drumForNote (int noteNumber); // -1 = no drum on that key

private:
    struct Voice
    {
        bool active = false;
        double time = 0.0;                 // seconds since it was hit
        float level = 0.0f;                // how hard it was hit
        float choke = 1.0f;                // fades out fast when a closed hat cuts off an open one
        bool choking = false;
        std::array<double, 6> phases {};   // oscillator positions (0 to 1)
        juce::IIRFilter filterA, filterB;  // shape the noise / metal
    };

    void hit (int drum, int velocity);
    float nextSample (int drum, Voice& voice);
    float noise() { return random.nextFloat() * 2.0f - 1.0f; }

    double sampleRate = 48000.0;
    std::array<Voice, numDrums> voices;
    juce::Random random;
};
