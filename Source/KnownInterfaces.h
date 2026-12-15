#pragma once
// KnownInterfaces.h - audio interfaces whose hidden recording delay we know.
//
// Through the normal Windows driver ("Windows Audio"), many USB interfaces add
// more delay than Windows reports (their converters and the USB trip), so
// recordings land late. For interfaces listed here, BandSketch already knows how
// much to add: recordings line up the moment you plug in, with no measuring.
//
// Only list a number that was MEASURED (Audio Settings > Measure, or lining a
// real recording up against the beat), through "Windows Audio", at 44.1/48 kHz.
// Anything not listed gets measured once instead (6 seconds, see LatencyMeasurer.h).
// ASIO drivers report their delay themselves, so they don't need a list.

#include <juce_core/juce_core.h>

namespace KnownInterfaces
{
    struct Interface
    {
        const char* nameContains; // in BOTH the input and output names, e.g. "Line (Studio 24)", "Speakers (Studio 24)"
        double extraDelayMs;      // what Windows doesn't report
        const char* measuredHow;
    };

    inline constexpr Interface list[] =
    {
        { "Studio 24", 56.0, "PreSonus Studio 24c: Measure (cable from Main Out to the input), 44.1 kHz (Dec 2026)" },
        { "Sennheiser Profile", 81.0, "Sennheiser Profile USB mic: Measure (headphones held against the mic), 48 kHz, issue #1 (Dec 2026)" },
    };

    // The extra delay for this input and output, if they're one known interface
    // used through "Windows Audio". Returns false if we don't know it.
    inline bool findExtraDelay (const juce::String& deviceType, const juce::String& input,
                                const juce::String& output, double& extraDelayMs)
    {
        if (deviceType != "Windows Audio")
            return false; // (other modes have different delays: not measured)

        for (const auto& known : list)
            if (input.contains (known.nameContains) && output.contains (known.nameContains))
            {
                extraDelayMs = known.extraDelayMs;
                return true;
            }
        return false;
    }
}
