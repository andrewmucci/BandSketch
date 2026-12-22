#pragma once
// AudioTrack.h - the building blocks of the timeline:
//
//   AudioClip   = a finished recording or imported file (the actual audio, mono or
//                 stereo). Never changes once made.
//   AudioRegion = a box on the timeline that plays (part of) a clip, starting at a bar/beat.
//                 Several regions can share one clip, which will make splitting easy later.
//   AudioTrack  = one row of the timeline: a list of regions plus a volume.

#include <array>
#include <limits>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_graphics/juce_graphics.h> // (juce::Colour: each track has a colour)
#include "TrackEffects.h"
#include "Automation.h"

struct AudioClip
{
    AudioClip (juce::AudioBuffer<float>&& audio, double sampleRate); // 1 (mono) or 2 (stereo) channels

    juce::int64 getLength() const { return audio.getNumSamples(); }
    float getPeakBetween (juce::int64 startSample, juce::int64 endSample) const; // for drawing the waveform

    // Writes a new WAV file in `folder`, remembers it in `file`, and returns it ({} if it failed).
    juce::File saveToWavFile (const juce::File& folder, const juce::String& fileName) const;

    // Reads a WAV file back in (mono or stereo). nullptr if it can't be read.
    static std::shared_ptr<const AudioClip> loadFromWavFile (const juce::File& wavFile);

    const juce::AudioBuffer<float> audio; // 1 or 2 channels
    const double sampleRate;

    // Where this clip's audio is saved on disk. The audio itself never changes,
    // but the file can (e.g. "Save As" copies it into a new song folder), which
    // is why it's `mutable`: changeable even on a const clip. UI thread only.
    mutable juce::File file;

private:
    static constexpr int samplesPerPeak = 256; // waveform overview: loudest level per 256 samples
    std::vector<float> peaks;
};

struct AudioRegion
{
    // Every region gets its own ID number, so we can remember which one is selected
    // even when the list is copied or reordered.
    static int makeNewId() { static std::atomic<int> nextId { 1 }; return nextId++; }

    int id = makeNewId();
    juce::String name;                     // shown on the box, e.g. "Take 2"
    std::shared_ptr<const AudioClip> clip; // shared_ptr: the clip lives as long as any region uses it
    double startBeat = 0.0;                // where the box starts on the timeline
    juce::int64 clipOffset = 0;            // first sample of the clip to play (for trimming, later)
    juce::int64 length = 0;                // how many samples to play

    // Takes: other versions of this stretch of the song, one of which plays.
    //  - Loop recording: every pass is a take (all in one clip, a cycle apart).
    //  - Recording over a region: what was there becomes the earlier takes.
    // Each take is a clip plus a `shift`: the region plays its current take from
    //   clipOffset, and take t from clipOffset - takes[current].shift + takes[t].shift.
    // (So trimming the region, which moves clipOffset, moves every take along with it.)
    // No takes (an empty list) = an ordinary region.
    struct Take
    {
        std::shared_ptr<const AudioClip> clip;
        juce::int64 shift = 0;
    };
    std::vector<Take> takes;
    int currentTake = 0;

    int getNumTakes() const { return juce::jmax (1, (int) takes.size()); }

    void chooseTake (int take)
    {
        if (takes.empty())
            return;
        take = juce::jlimit (0, (int) takes.size() - 1, take);
        const auto& chosen = takes[(size_t) take];
        clipOffset += chosen.shift - takes[(size_t) currentTake].shift;
        clip = chosen.clip;
        currentTake = take;

        // Never play past either end of the chosen take's recording.
        clipOffset = juce::jlimit ((juce::int64) 0, juce::jmax ((juce::int64) 0, clip->getLength() - 1), clipOffset);
        length = juce::jlimit ((juce::int64) 1, juce::jmax ((juce::int64) 1, clip->getLength() - clipOffset), length);
    }

    // Where take t's audio for the region's first sample is (in its own clip).
    juce::int64 getTakeOffset (int take) const
    {
        if (takes.empty())
            return clipOffset;
        return clipOffset - takes[(size_t) currentTake].shift + takes[(size_t) take].shift;
    }

    double getEndBeat (double samplesPerBeat) const { return startBeat + (double) length / samplesPerBeat; }

    // Fades, in samples: the volume rises from silent over the first fadeIn
    // samples, and falls to silent over the last fadeOut. (0 = no fade.)
    juce::int64 fadeIn = 0, fadeOut = 0;

    // The fades as they actually play: never longer than the region (if it's
    // trimmed shorter than its fades, they shrink to fit, fade-in first).
    juce::int64 getFadeIn() const  { return juce::jlimit ((juce::int64) 0, length, fadeIn); }
    juce::int64 getFadeOut() const { return juce::jlimit ((juce::int64) 0, length - getFadeIn(), fadeOut); }

    // How loud (0 to 1) the fades make sample `position` of the region.
    float getFadeGain (juce::int64 position) const
    {
        float gain = 1.0f;
        if (const auto in = getFadeIn(); in > 0 && position < in)
            gain *= (float) position / (float) in;
        if (const auto out = getFadeOut(); out > 0 && position > length - out)
            gain *= (float) (length - position) / (float) out;
        return juce::jlimit (0.0f, 1.0f, gain);
    }
};

class AudioTrack
{
public:
    // --- Audio thread ---
    // Plays the regions into the buffer. Anything from muteFromBeat onwards stays
    // silent (used while recording: you hear earlier takes during the count-in,
    // but not the part you're recording over).
    // samplesPerBeat and outputSampleRate are the OUTPUT's (the audio device's or
    // the export's). A clip recorded at another rate (e.g. 44.1 kHz on 48 kHz
    // speakers) is converted as it plays, so it keeps its speed and pitch.
    void addPlayback (juce::AudioBuffer<float>& output, int startSample, int numSamples,
                      double blockStartBeat, double samplesPerBeat, double outputSampleRate,
                      double muteFromBeat = std::numeric_limits<double>::max()) const;

    // --- UI thread ---
    std::vector<AudioRegion> getRegions() const;           // a copy, safe to look at
    void setRegions (std::vector<AudioRegion> newRegions); // replace them all
    bool hasRegions() const { return numRegions.load() > 0; } // (no lock: cheap enough to ask constantly)

    // Adds a region "on top": any older regions underneath it are trimmed or
    // split so they don't play at the same time. (Their clips are untouched, so
    // you can trim them back out later.)
    void addRegionOnTop (const AudioRegion& newRegion, double bpm);

    // The same idea as a plain function on a list: returns `existing` with
    // `topRegion` added on top and anything underneath it trimmed or split away.
    static std::vector<AudioRegion> placeOnTop (const std::vector<AudioRegion>& existing,
                                                const AudioRegion& topRegion, double bpm);

    // Recording over a region keeps what was there: returns `recording` with the
    // audio of every region it covers (by at least a beat), lined up in time, added
    // as earlier takes. The recording itself stays the current (last) take.
    static AudioRegion keepOverlapsAsTakes (const std::vector<AudioRegion>& existing,
                                            AudioRegion recording, double bpm);

    std::atomic<float> volume { 1.0f };
    std::atomic<float> pan { 0.0f }; // -1 = left, 0 = centre, +1 = right
    TrackAutomation volumeAutomation; // the volume curve (see Automation.h)
    bool showAutomation = false;      // UI: is the curve shown on the timeline (the A button)?
    bool folded = false;              // UI: shown at half height (the arrow next to its name)
    std::atomic<bool> muted { false }, soloed { false };
    std::atomic<int> inputChannel { 0 }; // which input it records from: 0 = Input 1, 1 = Input 2
    std::atomic<float> outputLevel { 0.0f }; // the loudest sample in the latest block (for the meter)
    TrackEffects effects; // this track's Smart Controls

    // --- Pitch correction (the Pitch Correction knob; see PitchCorrector.h) ---
    // 0 = off. Recordings are corrected in the background, not while playing:
    // MainComponent asks which recording is next, corrects it on another thread
    // and hands the copy back. Playback then plays the corrected copy instead.
    std::atomic<float> pitchCorrection { 0.0f };
    std::atomic<bool> pitchLimitToKey { true }; // the "Limit to key" switch: only notes in the song's key
    std::atomic<int> pitchKey { -1 };           // the key it actually uses (-1 = any note); MainComponent
                                                // sets it from the song's key and the switch

    // A recording that still needs correcting at the current amount and key (nullptr = all ready).
    std::shared_ptr<const AudioClip> findClipNeedingCorrection() const;

    // Makes a corrected copy. Slow (about a second per 2 minutes of recording):
    // never on the audio thread.
    static std::shared_ptr<const AudioClip> makeCorrectedClip (const AudioClip& clip, float amount, int key);

    // Hands back a finished copy (it plays from now on).
    void setCorrectedClip (std::shared_ptr<const AudioClip> original, std::shared_ptr<const AudioClip> corrected,
                           float amount, int key);

    // Lets go of copies of recordings no longer on the track (or all of them, when it's off).
    void forgetUnusedCorrections();

    // For exporting: corrects anything still waiting, right now, on this thread.
    void correctEverythingNow();

    juce::String name; // e.g. "Audio 2" (used by the UI thread only)
    juce::Colour colour { 0xffe0a030 }; // the header stripe and regions (UI thread only)
    int id = 0;        // tells tracks apart, even after one is deleted and the rest move up (UI thread only)

private:
    // The UI edits the region list while the audio thread plays it. The lock makes
    // sure they never do both at the same moment. The audio thread only ever TRIES
    // to lock: if the UI is mid-edit it skips one block instead of waiting (waiting
    // on the audio thread causes dropouts).
    mutable juce::SpinLock lock;
    std::atomic<int> numRegions { 0 };
    std::vector<AudioRegion> regions;

    // The pitch-corrected copies, one per recording (also guarded by `lock`).
    struct Correction
    {
        std::shared_ptr<const AudioClip> original, corrected;
        float amount = 0.0f;
        int key = -1;
    };
    std::vector<Correction> corrections;

    // What a region actually plays: its recording, or the corrected copy. (With `lock` held.)
    const AudioClip& getClipToPlay (const AudioRegion& region) const;

    // addPlayback for a region recorded at a different rate from the output.
    static void addConvertedPlayback (const AudioRegion& region, const AudioClip& clip, juce::AudioBuffer<float>& output,
                                      int startSample, int numSamples, double blockStartBeat,
                                      double samplesPerBeat, double outputSampleRate, float gain);
};

// All the audio tracks in the song.
//
// It's a FIXED-size array with a counter, rather than a list that grows. Why?
// The audio thread loops over the tracks hundreds of times a second. If the UI
// added a track to a growing list, the list could move to a new place in memory
// while the audio thread was reading it, and crash. With a fixed array, "adding"
// a track just means setting it up and then increasing `count`.
struct AudioTrackList
{
    static constexpr int maxTracks = 32; // (memory for all of them is set aside; unused ones take no processing)

    int size() const                              { return count.load(); }
    AudioTrack& operator[] (int index)             { return tracks[(size_t) index]; }
    const AudioTrack& operator[] (int index) const { return tracks[(size_t) index]; }

    std::array<AudioTrack, maxTracks> tracks;
    std::atomic<int> count { 0 };
};
