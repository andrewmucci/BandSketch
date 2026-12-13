#include "SfzInstrument.h"
#include <mutex>
#include <sfizz.hpp>

SfzInstrument::SfzInstrument() = default;

namespace
{
    // sfizz isn't safe to set up two instruments AT THE SAME TIME (on different
    // threads): it shares some internal tables between them. With several
    // instrument tracks loading at once (e.g. opening a song with a piano and
    // two samplers) that corrupted memory. So loads take turns: one at a time.
    std::mutex& sfizzLoadingLock()
    {
        static std::mutex lock;
        return lock;
    }
}

SfzInstrument::~SfzInstrument()
{
    loader.removeAllJobs (true, 30000); // wait for any load in progress
    delete pending.exchange (nullptr);
    delete retired.exchange (nullptr);
    delete current; // (the audio device is already closed by now)
}

//==============================================================================
// UI thread

void SfzInstrument::load (const juce::File& sfzFile)
{
    const int myLoadNumber = ++loadNumber;
    currentFile = sfzFile;
    state = State::loading;

    const double rate = sampleRate;
    const int blockSize = maxBlockSize;

    loader.addJob ([this, sfzFile, myLoadNumber, rate, blockSize]
    {
        // This runs on the background thread. Nobody else knows about this
        // sfizz object yet, so it's safe to take our time setting it up.
        // (One load at a time across ALL tracks: see sfizzLoadingLock.)
        const std::lock_guard<std::mutex> oneAtATime (sfizzLoadingLock());

        if (myLoadNumber != loadNumber)
            return; // you picked something else while we waited our turn

        auto instrument = std::make_unique<sfz::Sfizz>();
        instrument->setSampleRate ((float) rate);
        instrument->setSamplesPerBlock (blockSize);

        const bool loaded = instrument->loadSfzFile (sfzFile.getFullPathName().toStdString())
                             && instrument->getNumRegions() > 0;

        if (myLoadNumber != loadNumber)
            return; // you've picked something else since: throw this one away

        if (! loaded)
        {
            state = State::failed;
            return;
        }

        // Hand it to the audio thread. (If an earlier one was still waiting,
        // the audio thread never touched it, so we can delete it here.)
        delete pending.exchange (instrument.release());
        state = State::ready;
    });
}

void SfzInstrument::unload()
{
    ++loadNumber;                       // cancels any load in progress
    delete pending.exchange (nullptr);  // and anything loaded but not yet swapped in
    unloadRequested = true;
    currentFile = juce::File();
    state = State::none;
}

void SfzInstrument::collectGarbage()
{
    delete retired.exchange (nullptr);
}

void SfzInstrument::prepare (double newSampleRate, int maximumBlockSize)
{
    sampleRate = newSampleRate;
    maxBlockSize = juce::jmax (maximumBlockSize, 2048);
    renderBuffer.setSize (2, maxBlockSize);

    if (current != nullptr)
    {
        current->setSampleRate ((float) newSampleRate);
        current->setSamplesPerBlock (maxBlockSize);
    }
}

//==============================================================================
// Audio thread

bool SfzInstrument::render (juce::AudioBuffer<float>& output, int startSample, int numSamples, const juce::MidiBuffer& midi)
{
    // 1. Swap instruments if a new one is ready. We only do it when the
    //    "retired" slot is free (the UI empties it ~30 times a second).
    if (retired.load() == nullptr)
    {
        if (unloadRequested.exchange (false))
        {
            retired = current;
            current = nullptr;
        }
        else if (auto* next = pending.exchange (nullptr))
        {
            retired = current;
            current = next;
        }
    }

    if (current == nullptr)
        return false;

    // 2. Pass on this block's MIDI: keys, pedal, pitch bend. sfizz calls the
    //    position within the block the "delay".
    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage();
        const int delay = metadata.samplePosition;

        if (message.isNoteOn())
            current->noteOn (delay, message.getNoteNumber(), message.getVelocity());
        else if (message.isNoteOff())
            current->noteOff (delay, message.getNoteNumber(), message.getVelocity());
        else if (message.isController())
            current->cc (delay, message.getControllerNumber(), message.getControllerValue());
        else if (message.isPitchWheel())
            current->pitchWheel (delay, message.getPitchWheelValue() - 8192);
    }

    // 3. Render in pieces no bigger than we told sfizz to expect.
    const float gain = volume.load();

    for (int done = 0; done < numSamples;)
    {
        const int chunk = juce::jmin (numSamples - done, renderBuffer.getNumSamples());
        float* channels[] = { renderBuffer.getWritePointer (0), renderBuffer.getWritePointer (1) };
        current->renderBlock (channels, (size_t) chunk, 1);

        for (int channel = 0; channel < output.getNumChannels(); ++channel)
            output.addFrom (channel, startSample + done, renderBuffer, juce::jmin (channel, 1), 0, chunk, gain);

        done += chunk;
    }

    return true;
}
