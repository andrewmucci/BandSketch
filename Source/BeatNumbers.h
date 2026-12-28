#pragma once
// BeatNumbers.h - the rules for the big beat numbers (see BeatPanel.h): when they
// show, when the click goes quiet, and which number is lit.
//
// They're for someone recording on just a laptop. Without headphones, the click comes
// out of the speakers and into the recording. So the click plays for the count-in only,
// and big numbers show the beat from there on. Nobody else needs to see them.

#include <cmath>

namespace BeatNumbers
{
    enum class Mode { automatic = 0, always = 1, off = 2 }; // (saved in the settings as 0, 1, 2)

    inline Mode modeFrom (int saved) { return saved == 1 ? Mode::always : saved == 2 ? Mode::off : Mode::automatic; }

    struct Situation
    {
        bool playing = false;      // (recording counts as playing too)
        bool recordingAudio = false; // recording a mic, not a keyboard or drums
        bool noHeadphones = false; // the computer's own mic and speakers (see SpeakerCheck.h)
    };

    inline bool shouldShow (Mode mode, Situation now)
    {
        if (mode == Mode::off || ! now.playing)
            return false;
        return mode == Mode::always || (now.recordingAudio && now.noHeadphones);
    }

    // Does the click stop after the count-in? Only if the mic would hear it, and the
    // numbers are there to follow instead.
    inline bool shouldQuietClick (Mode mode, Situation now)
    {
        return shouldShow (mode, now) && now.recordingAudio && now.noHeadphones;
    }

    struct Beat
    {
        int number = 1;          // 1, 2, 3, 4...
        int bar = 1;
        double phase = 0.0;      // 0 = right on the beat, nearly 1 = just before the next one
        bool countingIn = false;
        int beatsLeft = 0;       // until recording starts
    };

    // position and recordStart are in quarter notes, like everything in Transport.h.
    inline Beat beatAt (double position, int beatsPerBar, double quarterNotesPerBeat, bool recording, double recordStart)
    {
        const double beats = position / quarterNotesPerBeat + 1.0e-9;
        const auto whole = (long long) std::floor (beats);

        Beat result;
        result.number = (int) (((whole % beatsPerBar) + beatsPerBar) % beatsPerBar) + 1;
        result.bar = (int) std::floor (beats / beatsPerBar) + 1;
        result.phase = beats - (double) whole;
        result.countingIn = recording && position < recordStart - 1.0e-9;
        if (result.countingIn)
            result.beatsLeft = (int) std::ceil ((recordStart - position) / quarterNotesPerBeat - 1.0e-6);
        return result;
    }
}
