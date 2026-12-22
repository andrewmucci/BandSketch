// KitCheck - does every drum make a sound? Plays each Step Sequencer row and each
// drum on the computer's keyboard, on every built-in kit, and measures how loud it is.
// The Acoustic Kit is only checked if it's installed (it isn't in the source code).
//
//   KitCheck [folder]     (with a folder, it also writes a short beat with the cowbell as a WAV)
#include "../Source/InstrumentTrack.h"
#include <iostream>
#include <sfizz.hpp>

namespace
{
    constexpr double kitSampleRate = 44100.0;
    constexpr int blockSize = 512;
    struct Drum { int note; const char* name; };
    const Drum rows[] = { { 49, "Cymbal" }, { 46, "Open Hat" }, { 42, "Closed Hat" }, { 56, "Cowbell" }, { 50, "High Tom" }, { 47, "Mid Tom" },
                          { 43, "Low Tom" }, { 37, "Rim Shot" }, { 39, "Clap / Snare 2" }, { 38, "Snare" }, { 36, "Kick" } };
    const Drum moreDrums[] = { { 35, "Kick 2" }, { 40, "Snare 2" }, { 45, "Low-Mid Tom" }, { 51, "Ride" }, { 52, "China" },
                               { 53, "Ride Bell" }, { 57, "Crash 2" }, { 59, "Ride 2" } };

    struct Hit { double seconds; int note, velocity; };

    // Plays hits the way MainComponent does. acoustic = the recorded kit (null = the drum machine).
    juce::AudioBuffer<float> play (const std::vector<Hit>& hits, double seconds, sfz::Sfizz* acoustic, int kit)
    {
        DrumMachine808 drums;
        drums.setKit (kit);
        drums.prepare (kitSampleRate);
        juce::AudioBuffer<float> output (2, (int) (seconds * kitSampleRate));
        output.clear();
        size_t next = 0;
        for (int start = 0; start < output.getNumSamples(); start += blockSize)
        {
            const int n = juce::jmin (blockSize, output.getNumSamples() - start);
            juce::MidiBuffer midi;
            for (; next < hits.size() && (int) (hits[next].seconds * kitSampleRate) < start + n; ++next)
            {
                const int at = juce::jmax (0, (int) (hits[next].seconds * kitSampleRate) - start);
                midi.addEvent (juce::MidiMessage::noteOn (1, hits[next].note, (juce::uint8) hits[next].velocity), at);
                if (acoustic != nullptr)
                    acoustic->noteOn (at, hits[next].note, hits[next].velocity);
            }
            if (acoustic == nullptr)
            {
                drums.render (output, start, n, midi);
                continue;
            }
            float* channels[] = { output.getWritePointer (0, start), output.getWritePointer (1, start) };
            acoustic->renderBlock (channels, (size_t) n, 1);
            drums.render (output, start, n, midi, DrumMachine808::cowbell, InstrumentTrack::borrowedCowbellLevel);
        }
        return output;
    }

    // The loudest 50 ms (closer to how loud a hit sounds than its single highest sample).
    float loudness (const juce::AudioBuffer<float>& audio)
    {
        const int window = (int) (0.05 * kitSampleRate);
        float loudest = 0.0f;
        for (int start = 0; start + window <= audio.getNumSamples(); start += window / 4)
            loudest = juce::jmax (loudest, std::sqrt (0.5f * (juce::square (audio.getRMSLevel (0, start, window)) + juce::square (audio.getRMSLevel (1, start, window)))));
        return juce::Decibels::gainToDecibels (loudest);
    }
}

int main (int argc, char** argv)
{
    int failures = 0;
    const auto test = [&] (const char* kitName, const Drum& drum, sfz::Sfizz* acoustic, int kit)
    {
        const auto audio = play ({ { 0.0, drum.note, 100 } }, 1.0, acoustic, kit);
        const float level = loudness (audio);
        if (level < -50.0f)
            ++failures;
        std::cout << (level < -50.0f ? "FAIL (silent) " : "ok   ") << kitName << ": " << drum.name << "  " << juce::String (level, 1)
                  << " dB, peak " << juce::String (juce::Decibels::gainToDecibels (audio.getMagnitude (0, audio.getNumSamples())), 1) << " dB\n";
    };

    const char* kitNames[] = { "808", "Dance", "Lo-Fi", "Trap" };
    for (int kit = 0; kit < DrumMachine808::numKits; ++kit)
        for (const auto& drum : rows)
            test (kitNames[kit], drum, nullptr, kit);

    const auto file = InstrumentTrack::getAcousticKitFile();
    if (! file.existsAsFile())
    {
        std::cout << "(The Acoustic Kit isn't installed: skipped.)\n";
        return failures == 0 ? 0 : 1;
    }

    sfz::Sfizz acoustic;
    acoustic.setSampleRate ((float) kitSampleRate);
    acoustic.setSamplesPerBlock (blockSize);
    acoustic.enableFreeWheeling(); // wait for the recordings to load instead of skipping them
    if (! acoustic.loadSfzFile (file.getFullPathName().toStdString()))
    {
        std::cout << "FAIL the Acoustic Kit didn't load\n";
        return 1;
    }
    const auto quiet = [&] { acoustic.allSoundOff(); };
    for (const auto& drum : rows)      { quiet(); test ("Acoustic", drum, &acoustic, DrumMachine808::kit808); }
    for (const auto& drum : moreDrums) { quiet(); test ("Acoustic", drum, &acoustic, DrumMachine808::kit808); }

    if (argc > 1)
    {
        // Two bars without the cowbell, then two bars with it on every beat (120 bpm).
        quiet();
        std::vector<Hit> hits;
        for (int eighth = 0; eighth < 32; ++eighth)
        {
            const double t = eighth * 0.25;
            hits.push_back ({ t, 42, 100 });
            if (eighth % 4 == 0) hits.push_back ({ t, 36, 100 });
            if (eighth % 4 == 2) hits.push_back ({ t, 38, 100 });
            if (eighth >= 16 && eighth % 2 == 0) hits.push_back ({ t, 56, 100 });
        }
        const auto audio = play (hits, 9.0, &acoustic, DrumMachine808::kit808);
        const auto out = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[1])).getChildFile ("Cowbell beat.wav");
        out.deleteFile();
        std::unique_ptr<juce::OutputStream> stream (out.createOutputStream());
        auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (kitSampleRate).withNumChannels (2).withBitsPerSample (16));
        if (writer != nullptr)
            writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
    }
    std::cout << (failures == 0 ? "All good.\n" : "Some drums are silent.\n");
    return failures == 0 ? 0 : 1;
}
