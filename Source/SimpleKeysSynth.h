#pragma once
// SimpleKeysSynth.h - a small built-in "electric piano" instrument.
//
// It's a stand-in until we add real sampled pianos (SFZ via sfizz) in a later
// milestone. It's built on juce::Synthesiser, which does the hard parts for us:
// it reads MIDI, picks a free "voice" for each key you press (16 voices = 16
// notes at once), and handles the sustain pedal.
//
// Each voice makes its sound from 4 sine waves (the note plus 3 overtones) that
// fade out like a struck string. Higher overtones fade faster, and harder hits
// are louder AND brighter, which is what makes it feel like a piano.

#include <juce_audio_basics/juce_audio_basics.h>

class SimpleKeysSynth : public juce::Synthesiser
{
public:
    SimpleKeysSynth();

    void setVolume (float newVolume) { volume = newVolume; } // 0.0 to 1.0, safe to call from the UI

private:
    std::atomic<float> volume { 0.8f }; // shared by all voices
};
