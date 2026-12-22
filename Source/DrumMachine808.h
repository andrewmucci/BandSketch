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
// Kits: the same drums with different settings ("dials"), so each kit has
// its own character with nothing to download:
//   808    - the classic: round boom, snappy snare, metallic hats
//   Dance  - a short punchy kick, a big bright clap, crisp hats
//   Lo-Fi  - a soft kick and snare, darker hats, through a "dusty" filter
//            (fewer bits and a lower sample rate, like an old sampler)
//   Trap   - a deep, long kick, a sharp snare, very tight hats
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
    // onlyDrum: play just that drum and ignore the others (-1 = all of them), at this level.
    void render (juce::AudioBuffer<float>& output, int startSample, int numSamples, const juce::MidiBuffer& midi,
                 int onlyDrum = -1, float level = 1.0f);
    void allNotesOff();

    enum Kit { kit808, kitDance, kitLoFi, kitTrap, numKits };
    void setKit (int newKit) { kit = newKit; } // (safe to call from the UI thread)
    struct KitSound; // each kit's settings (see DrumMachine808.cpp)

private:
    const KitSound& getKitSound() const;
public:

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
        double length = 1.0;               // how long it rings (seconds)
    };

    void hit (int drum, int velocity);
    float nextSample (int drum, Voice& voice);
    float noise() { return random.nextFloat() * 2.0f - 1.0f; }

    double sampleRate = 48000.0;
    std::array<Voice, numDrums> voices;
    juce::Random random;
    std::atomic<int> kit { kit808 };

    // Lo-Fi's "dusty" filter (audio thread).
    float lowPassState = 0.0f, heldSample = 0.0f;
    int holdCounter = 0;
};
