// DrummerPreview - a small developer tool (not part of the app).
//
// Writes a drum part for every Drummer style through the built-in 808 kit into
// WAV files, so we can LISTEN to the groove engine before it has any buttons.
// It also prints each groove as a grid, and checks the engine's basic promises.
//
//   DrummerPreview.exe <output folder>

#include <juce_audio_formats/juce_audio_formats.h>
#include "../Source/DrumGroove.h"
#include "../Source/DrumMachine808.h"
#include <iostream>
#include <sfizz.hpp>

namespace
{
    using Style = DrumGrooveSettings::Style;

    // Renders hits to a WAV file with the 808 Drum Machine.
    bool renderToWav (const std::vector<DrumHit>& hits, double tempo, double lengthInBeats, const juce::File& file,
                      int kit = DrumMachine808::kit808)
    {
        constexpr double sampleRate = 44100.0;
        constexpr int blockSize = 512;
        const double samplesPerBeat = sampleRate * 60.0 / tempo;
        const int totalSamples = (int) (lengthInBeats * samplesPerBeat + sampleRate * 1.5); // + a tail

        DrumMachine808 drums;
        drums.prepare (sampleRate);
        drums.setKit (kit);
        juce::AudioBuffer<float> output (2, totalSamples), block (2, blockSize);
        output.clear();

        size_t next = 0;
        for (int start = 0; start < totalSamples; start += blockSize)
        {
            const int n = std::min (blockSize, totalSamples - start);
            juce::MidiBuffer midi;
            while (next < hits.size() && (int) std::lround (hits[next].startBeat * samplesPerBeat) < start + n)
            {
                const int position = juce::jlimit (0, n - 1, (int) std::lround (hits[next].startBeat * samplesPerBeat) - start);
                midi.addEvent (juce::MidiMessage::noteOn (10, hits[next].noteNumber, (juce::uint8) hits[next].velocity), position);
                ++next;
            }
            block.clear();
            drums.render (block, 0, n, midi);
            for (int ch = 0; ch < 2; ++ch)
                output.copyFrom (ch, start, block, ch, 0, n);
        }

        file.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream (file.createOutputStream());
        if (stream == nullptr)
            return false;
        auto options = juce::AudioFormatWriterOptions().withSampleRate (sampleRate).withNumChannels (2).withBitsPerSample (16);
        auto writer = wav.createWriterFor (stream, options);
        return writer != nullptr && writer->writeFromAudioSampleBuffer (output, 0, totalSamples);
    }

    // Renders hits with an SFZ drum kit (the Acoustic Kit) to a WAV file.
    bool renderSfzToWav (const std::vector<DrumHit>& hits, double tempo, double lengthInBeats,
                         const juce::File& sfzFile, const juce::File& file)
    {
        constexpr double sampleRate = 44100.0;
        constexpr int blockSize = 512;
        const double samplesPerBeat = sampleRate * 60.0 / tempo;
        const int totalSamples = (int) (lengthInBeats * samplesPerBeat + sampleRate * 2.5); // + a tail

        sfz::Sfizz kit;
        kit.setSampleRate ((float) sampleRate);
        kit.setSamplesPerBlock (blockSize);
        kit.enableFreeWheeling(); // offline: wait for samples to load instead of dropping them
        if (! kit.loadSfzFile (sfzFile.getFullPathName().toStdString()))
            return false;

        juce::AudioBuffer<float> output (2, totalSamples);
        output.clear();
        size_t next = 0;
        for (int start = 0; start < totalSamples; start += blockSize)
        {
            const int n = std::min (blockSize, totalSamples - start);
            while (next < hits.size() && (int) std::lround (hits[next].startBeat * samplesPerBeat) < start + n)
            {
                const int position = juce::jlimit (0, n - 1, (int) std::lround (hits[next].startBeat * samplesPerBeat) - start);
                kit.noteOn (position, hits[next].noteNumber, hits[next].velocity);
                ++next;
            }
            float* channels[] = { output.getWritePointer (0, start), output.getWritePointer (1, start) };
            kit.renderBlock (channels, (size_t) n, 1);
        }

        std::cout << "  Acoustic Kit peak: " << juce::Decibels::gainToDecibels (output.getMagnitude (0, totalSamples)) << " dB\n";
        file.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream (file.createOutputStream());
        if (stream == nullptr)
            return false;
        auto options = juce::AudioFormatWriterOptions().withSampleRate (sampleRate).withNumChannels (2).withBitsPerSample (16);
        auto writer = wav.createWriterFor (stream, options);
        return writer != nullptr && writer->writeFromAudioSampleBuffer (output, 0, totalSamples);
    }

    // One bar per line: K kick, S snare (g = ghost), R rim, C clap, h hat, o open hat, X crash, T tom.
    void printGrid (const std::vector<DrumHit>& hits, int bars, double beatsPerBar, int stepsPerBar)
    {
        struct Row { const char* name; std::vector<int> keys; };
        const Row rows[] = { { "Crash ", { 49 } }, { "Hats  ", { 42, 46 } }, { "Toms  ", { 41, 45, 48 } },
                             { "Snare ", { 37, 38, 39 } }, { "Kick  ", { 36 } } };
        for (const auto& row : rows)
        {
            std::string line = std::string ("  ") + row.name;
            for (int bar = 0; bar < bars; ++bar)
            {
                std::string cells ((size_t) stepsPerBar, '.');
                for (const auto& h : hits)
                {
                    if (std::find (row.keys.begin(), row.keys.end(), h.noteNumber) == row.keys.end())
                        continue;
                    const int step = (int) std::lround ((h.startBeat - bar * beatsPerBar) * 4.0);
                    if (step < 0 || step >= stepsPerBar)
                        continue;
                    char c = 'x';
                    if (h.noteNumber == 38 && h.velocity < 50) c = 'g';
                    if (h.noteNumber == 37) c = 'R';
                    if (h.noteNumber == 39) c = 'C';
                    if (h.noteNumber == 42) c = 'h';
                    if (h.noteNumber == 46) c = 'o';
                    if (h.noteNumber == 49) c = 'X';
                    if (h.noteNumber >= 41 && h.noteNumber <= 48 && h.noteNumber != 42 && h.noteNumber != 46) c = 'T';
                    cells[(size_t) step] = c;
                }
                line += "|" + cells;
            }
            std::cout << line << "|\n";
        }
    }

    int failures = 0;
    void check (bool ok, const std::string& what)
    {
        if (! ok)
        {
            ++failures;
            std::cout << "  CHECK FAILED: " << what << "\n";
        }
    }

    void checkPromises (const DrumGrooveSettings& s, int bars, const std::string& label)
    {
        const auto a = DrumGroove::generate (s, bars), b = DrumGroove::generate (s, bars);
        const double beatsPerBar = s.timeSigNumerator * 4.0 / s.timeSigDenominator;
        check (! a.empty(), label + ": it wrote something");
        check (a.size() == b.size(), label + ": same settings give the same part");
        for (size_t i = 0; i < a.size() && i < b.size(); ++i)
            if (a[i].noteNumber != b[i].noteNumber || a[i].velocity != b[i].velocity || a[i].startBeat != b[i].startBeat)
            {
                check (false, label + ": same settings give the same part");
                break;
            }
        for (size_t i = 0; i < a.size(); ++i)
        {
            check (a[i].velocity >= 1 && a[i].velocity <= 127, label + ": velocity in range");
            check (a[i].startBeat >= 0.0 && a[i].startBeat < bars * beatsPerBar, label + ": hit inside the part");
            if (i > 0)
                check (a[i - 1].startBeat <= a[i].startBeat, label + ": sorted");
        }
    }
}

int main (int argc, char** argv)
{
    const juce::File folder (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    folder.createDirectory();

    // Each style: 4 simple bars, then 4 busy bars, at its typical tempo, with fills.
    for (int i = 0; i < DrumGrooveSettings::numStyles; ++i)
    {
        DrumGrooveSettings s;
        s.style = (Style) i;
        s.tempo = DrumGroove::getTypicalTempo (s.style);
        s.loud = 0.6f;
        s.fillEvery = 4;

        s.busy = 0.15f;
        auto hits = DrumGroove::generate (s, 4);
        s.busy = 0.9f;
        auto busyHits = DrumGroove::generate (s, 4);
        for (auto h : busyHits)
        {
            h.startBeat += 16.0;
            hits.push_back (h);
        }

        std::cout << DrumGroove::getStyleName (s.style) << " (" << s.tempo << " BPM) - simple, then busy:\n";
        printGrid (DrumGroove::generate ({ s.style, 0.15f, 0.6f, 4, 0, s.tempo }, 4), 4, 4.0, 16);
        std::cout << "\n";
        printGrid (busyHits, 4, 4.0, 16);
        std::cout << "\n";

        const auto name = juce::String (i + 1) + " " + DrumGroove::getStyleName (s.style) + ".wav";
        if (! renderToWav (hits, s.tempo, 32.0, folder.getChildFile (name)))
            std::cout << "  could not write " << name << "\n";

        for (float busy : { 0.0f, 0.5f, 1.0f })
            for (int variation : { 0, 1, 2 })
                for (int tempo : { 70, 120, 170 })
                {
                    s.busy = busy; s.variation = variation; s.tempo = tempo;
                    checkPromises (s, 9, std::string (DrumGroove::getStyleName (s.style)) + " busy " + std::to_string (busy));
                }
    }

    // Other time signatures.
    for (auto [num, den] : { std::pair { 3, 4 }, std::pair { 6, 8 }, std::pair { 7, 8 }, std::pair { 5, 4 } })
    {
        DrumGrooveSettings s;
        s.style = Style::pop;
        s.tempo = 100.0;
        s.busy = 0.5f;
        s.timeSigNumerator = num;
        s.timeSigDenominator = den;
        const double beatsPerBar = num * 4.0 / den;
        const auto hits = DrumGroove::generate (s, 4);
        std::cout << "Pop in " << num << "/" << den << ":\n";
        printGrid (hits, 4, beatsPerBar, (int) std::lround (beatsPerBar * 4.0));
        std::cout << "\n";
        renderToWav (hits, s.tempo, 4 * beatsPerBar, folder.getChildFile ("8 Pop in " + juce::String (num) + "-" + juce::String (den) + ".wav"));
        checkPromises (s, 8, "Pop in " + std::to_string (num) + "/" + std::to_string (den));
    }

    // Following the song: a new section at bar 5 (index 4), the song ends after bar 8.
    {
        DrumGrooveSettings s;
        s.style = Style::rock;
        s.tempo = 112.0;
        s.busy = 0.5f;
        s.fillEvery = 8;            // (so the fill before bar 5 can only come from the section)
        s.sectionStartBars = { 4 };
        s.endingBar = 8;
        const auto hits = DrumGroove::generate (s, 9);
        std::cout << "Rock, new section at bar 5, ending after bar 8:\n";
        printGrid (hits, 9, 4.0, 16);
        std::cout << "\n";
        renderToWav (hits, s.tempo, 36.0, folder.getChildFile ("9 Rock with a section and an ending.wav"));

        auto has = [&hits] (int key, double from, double to)
        {
            return std::any_of (hits.begin(), hits.end(), [=] (const DrumHit& h) { return h.noteNumber == key && h.startBeat >= from && h.startBeat < to; });
        };
        auto countIn = [&hits] (double from, double to)
        {
            return std::count_if (hits.begin(), hits.end(), [=] (const DrumHit& h) { return h.startBeat >= from && h.startBeat < to; });
        };
        check (has (DrumGroove::crash, 15.9, 16.1), "crash on the first beat of the new section");
        check (has (DrumGroove::highTom, 14.0, 16.0) || has (DrumGroove::lowTom, 14.0, 16.0) || has (DrumGroove::midTom, 14.0, 16.0)
               || countIn (14.0, 16.0) > 0, "a fill just before the new section");
        check (! has (DrumGroove::closedHat, 14.0, 16.0), "the groove stops for the fill");
        check (has (DrumGroove::crash, 31.9, 32.1) && countIn (31.9, 36.0) == 3, "the ending: one big hit after bar 8, then nothing");
        check (! has (DrumGroove::closedHat, 30.0, 32.0), "a fill before the ending");
        checkPromises (s, 9, "Rock with sections");
    }

    // The kits: the same groove on each one.
    {
        const std::pair<int, const char*> kits[] = { { DrumMachine808::kit808, "808" }, { DrumMachine808::kitDance, "Dance" },
                                                     { DrumMachine808::kitLoFi, "Lo-Fi" }, { DrumMachine808::kitTrap, "Trap" } };
        const std::pair<Style, double> grooves[] = { { Style::pop, 100.0 }, { Style::dance, 124.0 }, { Style::hipHop, 84.0 }, { Style::hipHop, 70.0 } };
        for (size_t k = 0; k < std::size (kits); ++k)
        {
            DrumGrooveSettings s;
            s.style = grooves[k].first;
            s.tempo = grooves[k].second;
            s.busy = 0.8f;
            s.endingBar = 4;
            const auto hits = DrumGroove::generate (s, 5);
            renderToWav (hits, s.tempo, 20.0, folder.getChildFile (juce::String ("Kit ") + juce::String (k + 1) + " - " + kits[k].second + ".wav"), kits[k].first);
        }
    }

    // The Acoustic Kit (if it's installed): Rock, then Pop, Funk and Ballad, each with an ending.
    {
        const auto sfzFile = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                 .getChildFile ("BandSketch/Drum Kits/Acoustic Kit/Acoustic Kit.sfz");
        if (sfzFile.existsAsFile())
        {
            const std::pair<Style, double> grooves[] = { { Style::rock, 110.0 }, { Style::pop, 100.0 }, { Style::funk, 96.0 }, { Style::ballad, 72.0 } };
            int number = 5;
            for (auto [style, tempo] : grooves)
            {
                DrumGrooveSettings s;
                s.style = style;
                s.tempo = tempo;
                s.busy = 0.6f;
                s.endingBar = 4;
                const auto hits = DrumGroove::generate (s, 5);
                const auto name = juce::String ("Kit ") + juce::String (number++) + " - Acoustic " + DrumGroove::getStyleName (style) + ".wav";
                if (! renderSfzToWav (hits, tempo, 20.0, sfzFile, folder.getChildFile (name)))
                    std::cout << "Couldn't render " << name << "\n";
            }
        }
        else
            std::cout << "(The Acoustic Kit isn't installed: skipped.)\n";
    }

    // Variations really differ.
    {
        DrumGrooveSettings s;
        s.style = Style::funk;
        s.busy = 0.9f;
        s.tempo = 100.0;
        const auto a = DrumGroove::generate (s, 4);
        s.variation = 1;
        const auto b = DrumGroove::generate (s, 4);
        bool differ = a.size() != b.size();
        for (size_t i = 0; ! differ && i < a.size(); ++i)
            differ = a[i].noteNumber != b[i].noteNumber || a[i].startBeat != b[i].startBeat;
        check (differ, "a new variation gives a different part");
    }

    std::cout << (failures == 0 ? "All checks passed.\n" : "Some checks FAILED.\n");
    return failures == 0 ? 0 : 1;
}
