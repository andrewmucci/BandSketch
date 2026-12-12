#pragma once
// Bass808.h - the built-in 808: a deep sine bass, like the famous drum machine's
// long "boom", the way it's used in hip-hop and trap.
//
// What makes it sound like an 808:
//   - A sine wave, gently rounded off (saturated) so it has a few harmonics and
//     you can still hear it on small speakers.
//   - A quick PITCH DROP when a note starts (from about an octave up, down to the
//     note in a few hundredths of a second). That's the "punch".
//   - A long tail that slowly fades while you hold the key.
//   - GLIDE: play a new key while still holding the last one, and the pitch
//     slides to it instead of starting a new note. (The classic 808 slide.)
//
// It plays one note at a time ("monophonic"), like a real 808 bass line.
// Everything here runs on the audio thread, so it never allocates memory.

#include <array>
#include <juce_audio_basics/juce_audio_basics.h>

class Bass808
{
public:
    void prepare (double newSampleRate);

    // Adds the 808 to the first numSamples of `output` (from startSample), playing the MIDI in `midi`.
    void render (juce::AudioBuffer<float>& output, int startSample, int numSamples, const juce::MidiBuffer& midi);

    void allNotesOff(); // silence at once (e.g. switching instruments)

private:
    void handleMessage (const juce::MidiMessage& message);
    void renderSamples (juce::AudioBuffer<float>& output, int start, int end);
    void startNote (int note, int velocity);
    void release();

    double sampleRate = 48000.0;

    // The keys held down, oldest first (letting go of the newest glides back to the one before).
    std::array<int, 16> heldKeys {};
    int numHeld = 0;
    bool pedalDown = false;

    enum class Stage { idle, playing, releasing };
    Stage stage = Stage::idle;

    double phase = 0.0;         // where we are in the sine wave (radians)
    double currentNote = 36.0;  // the pitch right now, in MIDI note numbers (fractions = in between)
    double targetNote = 36.0;   // the pitch we're gliding towards
    double pitchDrop = 0.0;     // extra semitones at the start of a note, falling to 0
    double bendSemitones = 0.0; // the pitch wheel (+/- 2 semitones)
    float envelope = 0.0f;      // the volume shape: 0 = silent, 1 = full
    float level = 0.0f;         // how hard you played the key
    int attackSamplesLeft = 0;

    // How fast things change, per sample (worked out in prepare()).
    double glideCoefficient = 0.0, pitchDropDecay = 0.0;
    float sustainDecay = 0.0f, releaseDecay = 0.0f, attackStep = 0.0f;
};
