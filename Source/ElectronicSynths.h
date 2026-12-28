#pragma once
// ElectronicSynths.h - three built-in instruments, worked out with math as you play
// (no recordings, so they add nothing to the download):
//
//   ElectricPiano - warm and bell-like, in the style of a Rhodes. A little metal "tine"
//                   rings when you hit a key; harder hits sound brighter and growl a bit.
//   SoftPad       - a slow, wide wash: three slightly out-of-tune waves per note, softened
//                   by a filter that opens slowly. Fades in and out.
//   SynthBass     - round and punchy, one note at a time, and shorter than the 808.
//
// The first two play chords, using juce::Synthesiser (see SimpleKeysSynth.h).
// Everything here runs on the audio thread, so playing never allocates memory.
// Tools/SynthCheck.cpp checks that they're in tune, clean and as loud as each other.

#include <array>
#include <juce_audio_basics/juce_audio_basics.h>

class ElectricPiano
{
public:
    ElectricPiano();
    void prepare (double newSampleRate);
    // Plays into `output`, which should be empty: the gentle left-right sway is put on all of it.
    void render (juce::AudioBuffer<float>& output, int startSample, int numSamples, const juce::MidiBuffer& midi);
    void allNotesOff() { synth.allNotesOff (0, false); } // silence at once

private:
    juce::Synthesiser synth;
    double sampleRate = 48000.0, swayPhase = 0.0;
};

class SoftPad
{
public:
    SoftPad();
    void prepare (double newSampleRate) { synth.setCurrentPlaybackSampleRate (newSampleRate); }
    void render (juce::AudioBuffer<float>& output, int startSample, int numSamples, const juce::MidiBuffer& midi)
    {
        synth.renderNextBlock (output, midi, startSample, numSamples);
    }
    void allNotesOff() { synth.allNotesOff (0, false); }

private:
    juce::Synthesiser synth;
};

class SynthBass
{
public:
    void prepare (double newSampleRate);
    void render (juce::AudioBuffer<float>& output, int startSample, int numSamples, const juce::MidiBuffer& midi);
    void allNotesOff();

private:
    void handleMessage (const juce::MidiMessage& message);
    void renderSamples (juce::AudioBuffer<float>& output, int start, int end);
    void startNote (int note, int velocity);

    double sampleRate = 48000.0;

    std::array<int, 16> heldKeys {}; // oldest first: letting go of the newest goes back to the one before
    int numHeld = 0;
    bool pedalDown = false, keyDown = false;

    double phase = 0.0, subPhase = 0.0;           // 0 to 1
    double currentNote = 36.0, targetNote = 36.0; // (a very quick slide, so changes don't click)
    double bendSemitones = 0.0;
    float volume = 0.0f, level = 0.0f, targetLevel = 0.0f; // the volume shape now; how hard you played
    float body = 0.0f, pluck = 0.0f;              // what it's heading for while held; how open the filter is
    bool attacking = false;
    float low1 = 0.0f, low2 = 0.0f;               // the filter's memory
};
