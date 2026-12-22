#include "AudioTrack.h"
#include "PitchCorrector.h"

//==============================================================================
// AudioClip

AudioClip::AudioClip (juce::AudioBuffer<float>&& clipAudio, double rate)
    : audio (std::move (clipAudio)), sampleRate (rate)
{
    // Build the waveform overview once, up front (the louder channel wins).
    const int numSamples = audio.getNumSamples();
    peaks.assign ((size_t) (numSamples / samplesPerPeak + 1), 0.0f);

    for (int channel = 0; channel < audio.getNumChannels(); ++channel)
    {
        const auto* data = audio.getReadPointer (channel);
        for (int i = 0; i < numSamples; ++i)
        {
            auto& peak = peaks[(size_t) (i / samplesPerPeak)];
            peak = juce::jmax (peak, std::abs (data[i]));
        }
    }
}

float AudioClip::getPeakBetween (juce::int64 startSample, juce::int64 endSample) const
{
    const auto firstPeak = juce::jmax ((juce::int64) 0, startSample / samplesPerPeak);
    const auto lastPeak = juce::jmin ((juce::int64) peaks.size(),
                                      juce::jmax (firstPeak + 1, endSample / samplesPerPeak));

    float loudest = 0.0f;
    for (auto p = firstPeak; p < lastPeak; ++p)
        loudest = juce::jmax (loudest, peaks[(size_t) p]);

    return loudest;
}

juce::File AudioClip::saveToWavFile (const juce::File& folder, const juce::String& fileName) const
{
    if (getLength() <= 0)
        return {};

    folder.createDirectory();
    const auto newFile = folder.getNonexistentChildFile (fileName, ".wav"); // adds " (2)" etc. if the name is taken

    // 24-bit WAV, mono or stereo like the clip.
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (newFile);
        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                       .withSampleRate (sampleRate)
                                                       .withNumChannels (audio.getNumChannels())
                                                       .withBitsPerSample (24));
        if (writer == nullptr)
            return {};

        writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
    } // the writer is destroyed here, which finishes and closes the file

    file = newFile;
    return newFile;
}

std::shared_ptr<const AudioClip> AudioClip::loadFromWavFile (const juce::File& wavFile)
{
    auto stream = wavFile.createInputStream();
    if (stream == nullptr)
        return nullptr; // the file doesn't exist (or can't be opened)

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (stream.release(), true));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return nullptr;

    const auto numChannels = (int) reader->numChannels;
    const auto length = (int) reader->lengthInSamples;

    // Mono and stereo files are kept as they are (more channels: just the first two).
    juce::AudioBuffer<float> fileAudio (juce::jmin (numChannels, 2), length);
    reader->read (&fileAudio, 0, length, 0, true, numChannels > 1);

    auto clip = std::make_shared<AudioClip> (std::move (fileAudio), reader->sampleRate);
    clip->file = wavFile;
    return clip;
}

//==============================================================================
// AudioTrack

void AudioTrack::addConvertedPlayback (const AudioRegion& region, const AudioClip& clip, juce::AudioBuffer<float>& output,
                                       int startSample, int numSamples, double blockStartBeat,
                                       double samplesPerBeat, double outputSampleRate, float gain)
{
    // Each output sample reads the clip at a fractional position, `step` clip
    // samples apart (e.g. 44100 / 48000 = 0.919), so the clip keeps its speed.
    const double step = clip.sampleRate / outputSampleRate;
    const double clipSamplesPerBeat = samplesPerBeat * step;

    // Where in the region (in clip samples) the first sample of this block is.
    const double firstPosition = (blockStartBeat - region.startBeat) * clipSamplesPerBeat;

    // The part of this block the region covers. (The tiny 1e-6 stops rounding
    // errors from skipping the region's very first sample.)
    const int begin = (int) juce::jlimit (0.0, (double) numSamples, std::ceil (-firstPosition / step - 1.0e-6));
    const int end = (int) juce::jlimit (0.0, (double) numSamples, std::ceil (((double) region.length - firstPosition) / step - 1.0e-6));
    if (end <= begin)
        return;

    const auto& audio = clip.audio;
    const int clipLength = audio.getNumSamples();

    for (int channel = 0; channel < output.getNumChannels(); ++channel)
    {
        const float* source = audio.getReadPointer (juce::jmin (channel, audio.getNumChannels() - 1));
        float* destination = output.getWritePointer (channel, startSample);
        const auto at = [source, clipLength] (juce::int64 index)
        {
            return source[juce::jlimit ((juce::int64) 0, (juce::int64) clipLength - 1, index)];
        };

        for (int i = begin; i < end; ++i)
        {
            const double position = firstPosition + i * step; // within the region
            const double inClip = (double) region.clipOffset + position;
            const auto index = (juce::int64) std::floor (inClip);
            const float t = (float) (inClip - (double) index);

            // Smooth (Catmull-Rom) curve through the 4 nearest clip samples.
            const float y0 = at (index - 1), y1 = at (index), y2 = at (index + 1), y3 = at (index + 2);
            const float value = y1 + 0.5f * t * (y2 - y0 + t * (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3
                                                                + t * (3.0f * (y1 - y2) + y3 - y0)));

            destination[i] += value * gain * region.getFadeGain ((juce::int64) position);
        }
    }
}

void AudioTrack::addPlayback (juce::AudioBuffer<float>& output, int startSample, int numSamples,
                              double blockStartBeat, double samplesPerBeat, double outputSampleRate,
                              double muteFromBeat) const
{
    const juce::SpinLock::ScopedTryLockType tryLock (lock);
    if (! tryLock.isLocked())
        return; // the UI is changing the regions right this instant: skip this block

    const float gain = volume.load();

    // How many samples of this block come before the mute point?
    if (muteFromBeat < blockStartBeat + numSamples / samplesPerBeat)
        numSamples = juce::jlimit (0, numSamples, (int) std::ceil ((muteFromBeat - blockStartBeat) * samplesPerBeat - 1.0e-6));

    for (const auto& region : regions)
    {
        // Recorded at a different rate from the output (e.g. a 44.1 kHz take played
        // on 48 kHz laptop speakers)? Then convert it as it plays (see below).
        if (std::abs (region.clip->sampleRate - outputSampleRate) > 0.5)
        {
            addConvertedPlayback (region, getClipToPlay (region), output, startSample, numSamples, blockStartBeat,
                                  samplesPerBeat, outputSampleRate, gain);
            continue;
        }

        // Which sample of the region lines up with the first sample of this block?
        // (Negative = the region hasn't started yet.)
        const auto firstIndex = (juce::int64) std::llround ((blockStartBeat - region.startBeat) * samplesPerBeat);

        // The part of this block the region covers: from `begin` up to `end`.
        const int begin = (int) juce::jlimit ((juce::int64) 0, (juce::int64) numSamples, -firstIndex);
        const int end = (int) juce::jlimit ((juce::int64) 0, (juce::int64) numSamples, region.length - firstIndex);
        if (end <= begin)
            continue;

        // A mono clip goes to both speakers; a stereo clip's left and right stay apart.
        const auto& audio = getClipToPlay (region).audio;
        const auto copy = [&] (int from, int to) // samples from..to of this block, with fades
        {
            if (to <= from)
                return;
            const float startGain = gain * region.getFadeGain (firstIndex + from);
            const float endGain   = gain * region.getFadeGain (firstIndex + to);
            for (int channel = 0; channel < output.getNumChannels(); ++channel)
                output.addFromWithRamp (channel, startSample + from,
                                        audio.getReadPointer (juce::jmin (channel, audio.getNumChannels() - 1),
                                                              (int) (region.clipOffset + firstIndex + from)),
                                        to - from, startGain, endGain);
        };

        // Split the block where the fades start and end, so each piece is one
        // straight ramp (or a steady volume between the fades).
        const auto toBlock = [&] (juce::int64 regionPosition)
        {
            return (int) juce::jlimit ((juce::int64) begin, (juce::int64) end, regionPosition - firstIndex);
        };
        const int fadeInEnd = toBlock (region.getFadeIn());
        const int fadeOutStart = toBlock (region.length - region.getFadeOut());

        copy (begin, fadeInEnd);
        copy (fadeInEnd, fadeOutStart);
        copy (fadeOutStart, end);
    }
}

void AudioTrack::addRegionOnTop (const AudioRegion& newRegion, double bpm)
{
    setRegions (placeOnTop (getRegions(), newRegion, bpm));
}

std::vector<AudioRegion> AudioTrack::placeOnTop (const std::vector<AudioRegion>& existing,
                                                 const AudioRegion& newRegion, double bpm)
{
    const auto samplesPerBeatFor = [bpm] (const AudioRegion& region) { return region.clip->sampleRate * 60.0 / bpm; };

    const double newStart = newRegion.startBeat;
    const double newEnd = newRegion.getEndBeat (samplesPerBeatFor (newRegion));

    std::vector<AudioRegion> result;

    for (const auto& old : existing)
    {
        if (old.id == newRegion.id)
            continue; // (if the region is already in the list, e.g. it was just moved, skip its old copy)

        const double samplesPerBeat = samplesPerBeatFor (old);
        const double oldStart = old.startBeat;
        const double oldEnd = old.getEndBeat (samplesPerBeat);

        // Not overlapping at all: keep it as it is.
        if (oldEnd <= newStart || oldStart >= newEnd)
        {
            result.push_back (old);
            continue;
        }

        // The part of the old region BEFORE the new one (if any): keep it, shortened.
        if (oldStart < newStart)
        {
            AudioRegion leftPiece = old;
            leftPiece.length = (juce::int64) std::llround ((newStart - oldStart) * samplesPerBeat);
            leftPiece.fadeOut = 0; // (its end was cut off)
            if (leftPiece.length > 0)
                result.push_back (leftPiece);
        }

        // The part of the old region AFTER the new one (if any): keep it as a new region.
        if (oldEnd > newEnd)
        {
            const auto cut = (juce::int64) std::llround ((newEnd - oldStart) * samplesPerBeat);

            AudioRegion rightPiece = old;
            rightPiece.id = AudioRegion::makeNewId();
            rightPiece.startBeat = oldStart + cut / samplesPerBeat;
            rightPiece.clipOffset = old.clipOffset + cut;
            rightPiece.length = old.length - cut;
            rightPiece.fadeIn = 0; // (its start was cut off)
            if (rightPiece.length > 0)
                result.push_back (rightPiece);
        }

        // (The part underneath the new region is simply left out.)
    }

    result.push_back (newRegion);
    return result;
}

AudioRegion AudioTrack::keepOverlapsAsTakes (const std::vector<AudioRegion>& existing, AudioRegion recording, double bpm)
{
    const auto samplesPerBeatFor = [bpm] (const AudioRegion& region) { return region.clip->sampleRate * 60.0 / bpm; };
    const double newStart = recording.startBeat;
    const double newEnd = recording.getEndBeat (samplesPerBeatFor (recording));

    // Where a take with shift 0 plays from (see AudioRegion::Take).
    const auto base = recording.takes.empty() ? recording.clipOffset
                                              : recording.clipOffset - recording.takes[(size_t) recording.currentTake].shift;

    // The recording may have a lead-in (its count-in) before that. The older takes get
    // the same room, so they stay lined up if you drag the left edge out over it.
    const auto room = juce::jmax ((juce::int64) 0, base);

    std::vector<AudioRegion::Take> earlier;
    for (const auto& old : existing)
    {
        const double samplesPerBeat = samplesPerBeatFor (old);
        const double overlapStart = juce::jmax (newStart, old.startBeat);
        const double overlapEnd = juce::jmin (newEnd, old.getEndBeat (samplesPerBeat));
        if (overlapEnd - overlapStart < 1.0)
            continue; // (less than a beat: you just started a moment early or stopped late)

        for (int t = 0; t < old.getNumTakes(); ++t)
        {
            const auto& clip = old.takes.empty() ? old.clip : old.takes[(size_t) t].clip;
            // The sample of this take's clip that plays at the recording's first sample.
            const auto offset = old.getTakeOffset (t) + (juce::int64) std::llround ((newStart - old.startBeat) * samplesPerBeat);

            // Old regions only play from their start to their end: outside that, it was silent.
            const auto playsFrom = juce::jmax (-room, (juce::int64) std::llround ((old.startBeat - newStart) * samplesPerBeat));
            const auto playsTo   = juce::jmin (recording.length, (juce::int64) std::llround ((overlapEnd - newStart) * samplesPerBeat));
            const bool fullyCovered = overlapStart == newStart && playsTo >= recording.length
                                   && offset >= room && offset + recording.length <= clip->getLength();

            if (fullyCovered)
            {
                earlier.push_back ({ clip, offset - base });
                continue;
            }

            // Only partly underneath: a new clip just as long as the recording (and its
            // lead-in), with the old audio where it was and silence around it.
            juce::AudioBuffer<float> audio (clip->audio.getNumChannels(), (int) (room + recording.length));
            audio.clear();
            for (auto i = playsFrom; i < playsTo; )
            {
                const auto source = offset + i;
                if (source < 0) { i += -source; continue; }
                const auto count = (int) juce::jmin (playsTo - i, clip->getLength() - source);
                if (count <= 0)
                    break;
                for (int ch = 0; ch < audio.getNumChannels(); ++ch)
                    audio.copyFrom (ch, (int) (room + i), clip->audio, ch, (int) source, count);
                i += count;
            }
            earlier.push_back ({ std::make_shared<const AudioClip> (std::move (audio), clip->sampleRate), room - base });
        }
    }

    if (earlier.empty())
        return recording; // nothing underneath (and an ordinary recording stays ordinary)

    // The recording's own takes (one, or a pass per loop) go after them.
    if (recording.takes.empty())
        recording.takes.push_back ({ recording.clip, 0 });
    const int ownTake = recording.currentTake;
    recording.takes.insert (recording.takes.begin(), earlier.begin(), earlier.end());
    recording.currentTake = (int) earlier.size() + ownTake;
    return recording;
}

std::vector<AudioRegion> AudioTrack::getRegions() const
{
    const juce::SpinLock::ScopedLockType scopedLock (lock);
    return regions;
}

void AudioTrack::setRegions (std::vector<AudioRegion> newRegions)
{
    {
        const juce::SpinLock::ScopedLockType scopedLock (lock);
        std::swap (regions, newRegions); // a quick swap while locked...
    }
    numRegions = (int) regions.size();
    // ...and the OLD regions are freed here, after unlocking, on the UI thread.
}

//==============================================================================
// Pitch correction

const AudioClip& AudioTrack::getClipToPlay (const AudioRegion& region) const
{
    // (While the knob is being turned, the copy made at the previous amount keeps
    // playing until the new one is ready: closer than the uncorrected recording.)
    if (pitchCorrection.load() > 0.0f)
        for (const auto& correction : corrections)
            if (correction.original == region.clip)
                return *correction.corrected;
    return *region.clip;
}

std::shared_ptr<const AudioClip> AudioTrack::findClipNeedingCorrection() const
{
    const float amount = pitchCorrection.load();
    const int key = pitchKey.load();
    if (amount <= 0.0f)
        return nullptr;

    const juce::SpinLock::ScopedLockType scopedLock (lock);
    for (const auto& region : regions)
    {
        const bool ready = std::any_of (corrections.begin(), corrections.end(), [&] (const Correction& correction)
                                        { return correction.original == region.clip && correction.amount == amount && correction.key == key; });
        if (! ready)
            return region.clip;
    }
    return nullptr;
}

std::shared_ptr<const AudioClip> AudioTrack::makeCorrectedClip (const AudioClip& clip, float amount, int key)
{
    PitchCorrector::Settings settings;
    settings.amount = amount;
    if (key >= 0 && key < 24)
    {
        settings.keyRoot = key % 12;
        settings.minorKey = key >= 12;
    }

    const int numChannels = clip.audio.getNumChannels(), length = clip.audio.getNumSamples();
    std::vector<const float*> channels;
    for (int c = 0; c < numChannels; ++c)
        channels.push_back (clip.audio.getReadPointer (c));

    const auto corrected = PitchCorrector::correctChannels (channels.data(), numChannels, length, clip.sampleRate, settings);
    juce::AudioBuffer<float> audio (numChannels, length);
    for (int c = 0; c < numChannels; ++c)
        audio.copyFrom (c, 0, corrected[(size_t) c].data(), length);
    return std::make_shared<const AudioClip> (std::move (audio), clip.sampleRate);
}

void AudioTrack::setCorrectedClip (std::shared_ptr<const AudioClip> original, std::shared_ptr<const AudioClip> corrected,
                                   float amount, int key)
{
    if (original == nullptr || corrected == nullptr)
        return;

    {
        const juce::SpinLock::ScopedLockType scopedLock (lock);
        for (auto& correction : corrections)
        {
            if (correction.original == original)
            {
                std::swap (correction.corrected, corrected); // (the old copy is freed after unlocking)
                correction.amount = amount;
                correction.key = key;
                return;
            }
        }
        corrections.push_back ({ std::move (original), std::move (corrected), amount, key });
    }
}

void AudioTrack::forgetUnusedCorrections()
{
    std::vector<Correction> unused; // freed after unlocking
    {
        const juce::SpinLock::ScopedLockType scopedLock (lock);
        if (corrections.empty())
            return;
        const bool off = pitchCorrection.load() <= 0.0f;
        for (size_t i = corrections.size(); i-- > 0;)
        {
            const bool used = ! off && std::any_of (regions.begin(), regions.end(), [&] (const AudioRegion& region)
                                                    { return region.clip == corrections[i].original; });
            if (! used)
            {
                unused.push_back (std::move (corrections[i]));
                corrections.erase (corrections.begin() + (long) i);
            }
        }
    }
}

void AudioTrack::correctEverythingNow()
{
    for (int attempts = 0; attempts <= AudioTrackList::maxTracks * 64; ++attempts) // (a limit, just in case)
    {
        const float amount = pitchCorrection.load();
        const int key = pitchKey.load();
        auto clip = findClipNeedingCorrection();
        if (clip == nullptr)
            return;
        setCorrectedClip (clip, makeCorrectedClip (*clip, amount, key), amount, key);
    }
}
