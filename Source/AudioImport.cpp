#include "AudioImport.h"

namespace
{
    constexpr double maxMinutes = 20.0; // longer files are refused (they'd use a lot of memory)

    // Changes one channel's sample rate. A "windowed sinc" interpolator works out
    // the in-between values smoothly, so there's no harsh aliasing.
    juce::AudioBuffer<float> changeSampleRate (const juce::AudioBuffer<float>& input, double fromRate, double toRate)
    {
        const double ratio = fromRate / toRate; // input samples per output sample
        const int outLength = (int) std::ceil (input.getNumSamples() / ratio);
        juce::AudioBuffer<float> output (input.getNumChannels(), outLength);

        // The interpolator looks a little ahead, so give it some silence after the end.
        constexpr int padding = 1024;
        std::vector<float> padded ((size_t) (input.getNumSamples() + padding), 0.0f);

        for (int channel = 0; channel < input.getNumChannels(); ++channel)
        {
            std::copy_n (input.getReadPointer (channel), input.getNumSamples(), padded.begin());
            juce::WindowedSincInterpolator interpolator;

            // It also delays the sound by a few samples. Make that many extra and
            // drop them from the start, so imported files stay exactly in time.
            const int delay = (int) std::round (interpolator.getBaseLatency() / ratio);
            std::vector<float> converted ((size_t) (outLength + delay));
            interpolator.process (ratio, padded.data(), converted.data(), (int) converted.size());
            std::copy_n (converted.begin() + delay, outLength, output.getWritePointer (channel));
        }

        return output;
    }
}

bool AudioImport::canImport (const juce::File& file)
{
    return file.hasFileExtension ("wav;mp3;flac;aif;aiff;ogg");
}

AudioImport::Result AudioImport::importFile (const juce::File& source, double targetSampleRate,
                                             const juce::File& saveFolder,
                                             const std::function<bool (double)>& progress)
{
    Result result;

    // The format manager knows every file type JUCE can read (WAV, AIFF, FLAC, Ogg, MP3).
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (source));
    if (reader == nullptr)
    {
        result.error = source.getFileName() + ": not an audio file BandSketch can read.";
        return result;
    }

    if (reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
    {
        result.error = source.getFileName() + ": the file is empty.";
        return result;
    }

    if (reader->lengthInSamples > (juce::int64) (reader->sampleRate * 60.0 * maxMinutes))
    {
        result.error = source.getFileName() + ": longer than " + juce::String ((int) maxMinutes) + " minutes.";
        return result;
    }

    // Read the whole file, a chunk at a time so the progress bar moves.
    // Mono stays mono; stereo (or more) becomes stereo.
    const int length = (int) reader->lengthInSamples;
    const int numChannels = reader->numChannels > 1 ? 2 : 1;
    juce::AudioBuffer<float> audio (numChannels, length);

    constexpr int chunk = 65536;
    for (int position = 0; position < length; position += chunk)
    {
        const int numSamples = juce::jmin (chunk, length - position);
        reader->read (&audio, position, numSamples, position, true, numChannels > 1);

        if (progress != nullptr && ! progress (0.8 * position / length))
            return result; // cancelled (no error message needed)
    }

    // Match the song's sample rate.
    double sampleRate = reader->sampleRate;
    if (std::abs (sampleRate - targetSampleRate) > 0.5)
    {
        audio = changeSampleRate (audio, sampleRate, targetSampleRate);
        sampleRate = targetSampleRate;
    }

    if (progress != nullptr && ! progress (0.9))
        return result;

    // Save the WAV copy (named after the original), and we're done.
    auto clip = std::make_shared<AudioClip> (std::move (audio), sampleRate);
    if (! clip->saveToWavFile (saveFolder, source.getFileNameWithoutExtension()).existsAsFile())
    {
        result.error = source.getFileName() + ": couldn't save a copy into " + saveFolder.getFullPathName() + ".";
        return result;
    }

    result.clip = clip;
    return result;
}
