#pragma once
// TrackEffects.h - the built-in effects on every track, driven by 6 "Smart
// Control" knobs. Each knob is a MACRO: one friendly knob that sets several
// technical settings at once, so you never have to think about decibels or
// milliseconds.
//
//   Warmth     - low-shelf EQ around 200 Hz: thinner <- centre -> fuller
//   Brightness - high-shelf EQ around 6 kHz: darker  <- centre -> brighter
//   Punch      - a compressor: evens out the volume and makes things hit harder
//   Drive      - gentle saturation, like pushing an amp or tape
//   Echo       - a delay in time with the song (dotted 8th notes)
//   Space      - reverb: from dry to a big room
//
// The signal goes through them in that order.

#include <array>
#include <juce_dsp/juce_dsp.h>

class TrackEffects
{
public:
    enum Knob { warmth, brightness, punch, drive, echo, space, numKnobs };
    using KnobValues = std::array<float, numKnobs>; // each 0.0 to 1.0

    static juce::String getKnobName (int knob);
    static KnobValues getDefaults(); // Warmth/Brightness in the middle (no change), the rest off

    TrackEffects() { setAllKnobs (getDefaults()); }

    // --- UI thread ---
    void setKnob (int knob, float value) { knobs[(size_t) knob] = juce::jlimit (0.0f, 1.0f, value); }
    float getKnob (int knob) const       { return knobs[(size_t) knob]; }
    KnobValues getAllKnobs() const;
    void setAllKnobs (const KnobValues& values);

    // --- Audio device set-up (audio stopped) ---
    void prepare (double sampleRate, int maximumBlockSize);
    void reset(); // clears echoes and reverb tails (only when the audio thread isn't using it)

    // --- Audio thread ---
    // Processes the first numSamples of a stereo buffer in place.
    void process (juce::AudioBuffer<float>& buffer, int numSamples, double samplesPerBeat);

private:
    void updateSettings(); // turns knob positions into effect settings (audio thread)

    std::array<std::atomic<float>, numKnobs> knobs;
    KnobValues appliedKnobs {}; // what the effects are currently set to (audio thread only)
    bool settingsNeedUpdate = true;
    double sampleRate = 48000.0;

    std::array<juce::dsp::IIR::Filter<float>, 2> lowShelf, highShelf; // one per channel (left, right)
    juce::dsp::Compressor<float> compressor;
    float punchMakeUpGain = 1.0f;
    float driveAmount = 1.0f;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> echoLine;
    juce::Reverb reverb; // (JUCE's classic "Freeverb")
};
