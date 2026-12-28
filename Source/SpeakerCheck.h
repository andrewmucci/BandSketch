#pragma once
// SpeakerCheck.h - are you recording with just the computer? That's its own mic (not a
// USB or Bluetooth one) while the sound comes out of its own speakers (not headphones).
// Then the mic hears everything that plays.
//
// Give it the names of the devices in use, as the audio settings show them. It asks
// Windows about them, so call it when recording starts, not all the time.

#include <juce_core/juce_core.h>

namespace SpeakerCheck
{
    // What Windows says about a sound device.
    struct Device
    {
        int kind = -1;     // Windows' "form factor": 1 speakers, 3 headphones, 4 microphone, 5 headset
        juce::String bus;  // how it's connected: "HDAUDIO", "USB", "BTHENUM"...
    };

    inline bool isBuiltIn (const Device& device)
    {
        return device.bus.isNotEmpty() && ! device.bus.startsWithIgnoreCase ("USB") && ! device.bus.startsWithIgnoreCase ("BTH"); // (BTH: Bluetooth)
    }

    inline bool isJustTheComputer (const Device& input, const Device& output)
    {
        return isBuiltIn (input) && input.kind == 4 && isBuiltIn (output) && output.kind == 1;
    }

    bool isRecordingWithoutHeadphones (const juce::String& inputDevice, const juce::String& outputDevice);

    // False if another program is keeping one of these to itself. (True for a device Windows
    // doesn't list: we can't tell.) Windows can take seconds to answer: use a background thread.
    bool areFree (const juce::String& inputDevice, const juce::String& outputDevice);
}
