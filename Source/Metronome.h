#pragma once
// Metronome.h - generates the click sound.
//
// It doesn't keep time itself. Each audio block, MainComponent tells it
// "this block starts at beat X and each sample moves forward Y beats", and the
// metronome starts a click whenever a whole beat (0, 1, 2, 3...) falls inside
// the block. Because the position is measured in beats, not seconds, changing
// the BPM while playing just works.

#include <juce_audio_basics/juce_audio_basics.h>

class Metronome
{
public:
    void prepare (double newSampleRate); // call before audio starts
    void reset();                        // silence any click that's still ringing

    // ADDS clicks into the buffer (it doesn't erase what's already there).
    // Positions are in quarter notes. The time signature decides how often it
    // clicks (every quarter for x/4, every eighth for x/8) and where the accent goes.
    void render (juce::AudioBuffer<float>& buffer, int startSample, int numSamples,
                 double startBeat, double beatsPerSample,
                 int timeSigNumerator, int timeSigDenominator,
                 double silentFromBeat); // no new clicks from here on (infinity = never stop)

    void setVolume (float newVolume) { volume = newVolume; }

private:
    void startClick (bool isFirstBeatOfBar);

    double sampleRate = 48000.0;
    float volume = 0.5f;

    // The click currently ringing: a short sine "blip" that fades out quickly.
    double phase = 0.0;          // where we are in the sine wave
    double phaseIncrement = 0.0; // how far the wave moves per sample (sets the pitch)
    float envelope = 0.0f;       // current loudness, 0 = silent
    float decay = 0.0f;          // envelope is multiplied by this each sample
};
