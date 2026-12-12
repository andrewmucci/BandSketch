#pragma once
// SfzInstrument.h - plays a sampled instrument (an .sfz file) using sfizz.
//
// An SFZ instrument is a folder of recordings of a real instrument (every few
// keys, at several loudnesses) plus a small text file (.sfz) that says which
// recording to play for each key and velocity. sfizz reads that and plays it.
//
// The tricky part is THREADS. Loading takes a few seconds and must never happen
// while the audio thread is playing that same sfizz object. So:
//   1. load() creates a brand-new sfizz object on a background thread.
//   2. When it's ready, it's handed to the audio thread ("pending").
//   3. The audio thread swaps it in at the start of its next block, and hands
//      the old one back ("retired").
//   4. The UI thread deletes the retired one (freeing memory is too slow for
//      the audio thread).

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

namespace sfz { class Sfizz; }

class SfzInstrument
{
public:
    SfzInstrument();
    ~SfzInstrument();

    // --- UI thread ---
    void load (const juce::File& sfzFile);  // starts loading in the background
    void unload();                          // go back to no instrument (Simple Keys)
    void collectGarbage();                  // call regularly: frees instruments the audio thread is done with

    enum class State { none, loading, ready, failed };
    State getState() const          { return state; }
    juce::File getFile() const      { return currentFile; }

    std::atomic<float> volume { 0.8f };

    // --- Audio device set-up (called while audio is stopped) ---
    void prepare (double sampleRate, int maximumBlockSize);

    // --- Audio thread ---
    // Returns false if no instrument is loaded (then the caller uses Simple Keys).
    bool render (juce::AudioBuffer<float>& output, int startSample, int numSamples, const juce::MidiBuffer& midi);

private:
    sfz::Sfizz* current = nullptr;                // audio thread only
    std::atomic<sfz::Sfizz*> pending { nullptr }; // loaded, waiting to be swapped in
    std::atomic<sfz::Sfizz*> retired { nullptr }; // swapped out, waiting to be deleted
    std::atomic<bool> unloadRequested { false };

    std::atomic<State> state { State::none };
    std::atomic<int> loadNumber { 0 }; // so a slow old load can't replace a newer choice
    juce::File currentFile;

    std::atomic<double> sampleRate { 48000.0 };
    std::atomic<int> maxBlockSize { 1024 };
    juce::AudioBuffer<float> renderBuffer; // sfizz renders into this (stereo), then we mix it in

    juce::ThreadPool loader { 1 }; // one background thread for loading

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SfzInstrument)
};
