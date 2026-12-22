#pragma once
// MixCheck.h - "Check my mix": looks over a song the way a friend who knows
// mixing would, and says what to fix in plain words.
//
//   Recordings   clipped (recorded too loud: distorted, and turning the track
//                down can't fix it), or recorded very quietly
//   Tracks       turned almost all the way down, muted, or soloed (so they're
//                left out of the export)
//   Key          Pitch Correction is on but the song has no key yet
//   The mix      how loud it is (vs streaming), peaks over the maximum, and
//                the balance of bass, middle and treble
//
// It's measurements, not guesswork or AI, and it all happens on your computer.
// It only reads: nothing is changed. MainComponent fills in a Song (the mix is
// rendered exactly like an export) and shows the findings in a panel beside the
// tracks, which ticks them off as you fix them (see getStatus).
//
// Only needs JUCE's audio basics, so Tools/MixCheckCheck can test it.

#include <juce_audio_basics/juce_audio_basics.h>
#include <memory>
#include <vector>

namespace MixCheck
{
    // One recording as the song plays it: the clip's audio, and which part of it.
    struct Recording
    {
        juce::String name;                       // "Take 19"
        const juce::AudioBuffer<float>* audio = nullptr;
        juce::int64 start = 0, length = 0;       // in samples of `audio`
    };

    struct Track
    {
        int id = 0;                    // the track's own ID, handed back in a Finding (never its position, which can change)
        juce::String name;
        bool isRecorded = false;       // an audio track (voice, guitar...) rather than an instrument
        bool hasParts = false;         // has regions to play
        float volume = 1.0f;           // the fader (gain)
        bool hasVolumeAutomation = false;
        bool muted = false, soloed = false;
        float pitchCorrection = 0.0f;  // 0 = off
        bool limitToKey = true;
        std::vector<Recording> recordings;
    };

    struct Song
    {
        std::vector<Track> tracks;
        bool hasKey = false;
        const juce::AudioBuffer<float>* mix = nullptr; // the whole song rendered (stereo), or nullptr
        double sampleRate = 44100.0;
    };

    struct Finding
    {
        enum class Kind { problem, tip, good };
        Kind kind = Kind::tip;
        juce::String title;   // one short line: what's wrong (or right)
        juce::String detail;  // why it matters and what to do
        int trackId = -1;     // the track it's about (-1 = the whole song)
        bool aboutKey = false; // "set the song's key": the panel can suggest one

        // What it depends on, for what can be ticked off without listening again.
        enum class Topic { needsAnotherListen, muted, soloed, faderDown, key };
        Topic topic = Topic::needsAnotherListen;
    };

    // Problems first, then tips, then what's good.
    std::vector<Finding> check (const Song& song);

    // Is a finding still true for the song as it is now? Quick (it only looks at
    // faders, buttons and the key), so the panel can ask while you work. Recordings
    // and the mix need another check(), so those stay as they are.
    // `songNow` needs no recordings or mix.
    struct Status { bool fixed = false; juce::String detail; }; // detail: brought up to date
    Status getStatus (const Finding& finding, const Song& songNow);

    // The measurements, for the check tool and for tuning the thresholds.
    struct Clipping { int places = 0; float peak = 0.0f; }; // places: separate moments that hit the top
    Clipping findClipping (const Recording& recording);

    struct Balance { double lowDb = -100.0, midDb = -100.0, highDb = -100.0; }; // RMS level of each band
    Balance measureBalance (const juce::AudioBuffer<float>& mix, double sampleRate);

    // The thresholds (in one place, so they're easy to tune).
    constexpr float clippedLevel = 0.995f;         // a sample this close to the top counts as clipped
    constexpr int clippedPlacesForProblem = 3;     // fewer than this: a tip, not a problem
    constexpr float quietRecordingDb = -26.0f;     // a recording whose loudest moment is below this is very quiet
    constexpr float quietFaderDb = -30.0f;         // a fader below this is "almost all the way down"
    constexpr double quietMixLufs = -20.0;         // quieter than this: suggest "Make it louder"
    constexpr double strongBassDb = 2.0;           // bass band this much above the middle: very strong bass
    constexpr double thinBassDb = -20.0;           // bass band this far below the middle: thin
    constexpr double darkTrebleDb = -30.0;         // treble this far below the middle: dull / muffled
}
