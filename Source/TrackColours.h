#pragma once
// TrackColours.h - the colours you can give a track (right-click its header >
// Colour). The header's stripe and the track's regions are drawn in it.

#include <array>
#include <juce_graphics/juce_graphics.h>

namespace TrackColours
{
    struct Choice { const char* name; juce::uint32 argb; };

    inline constexpr std::array<Choice, 8> palette {{
        { "Blue",   0xff5c9ded }, // (instrument tracks used to always be blue...)
        { "Amber",  0xffe0a030 }, // (...and audio tracks amber)
        { "Green",  0xff5cc76a },
        { "Purple", 0xffa77ee8 },
        { "Red",    0xffe8625c },
        { "Teal",   0xff3fbfb8 },
        { "Pink",   0xffe879b8 },
        { "Grey",   0xff9aa0a8 },
    }};

    inline juce::Colour get (size_t index) { return juce::Colour (palette[index % palette.size()].argb); }

    // A little square of the colour, to go next to a name in a menu.
    inline juce::Image makeSwatch (juce::Colour colour)
    {
        juce::Image swatch (juce::Image::ARGB, 14, 14, true);
        juce::Graphics g (swatch);
        g.setColour (colour);
        g.fillRoundedRectangle (1.0f, 1.0f, 12.0f, 12.0f, 3.0f);
        return swatch;
    }

    inline const juce::Colour defaultInstrument { palette[0].argb };
    inline const juce::Colour defaultAudio { palette[1].argb };

    // Songs store a colour as text, e.g. "ff5c9ded". Empty/unreadable = the fallback.
    inline juce::String toText (juce::Colour colour) { return colour.toString(); }
    inline juce::Colour fromText (const juce::String& text, juce::Colour fallback)
    {
        return text.length() == 8 && text.containsOnly ("0123456789abcdefABCDEF") ? juce::Colour::fromString (text) : fallback;
    }

    // For a new track: the palette colour the fewest tracks are using already
    // (the first one, if there's a tie), so a song gets colourful by itself.
    inline juce::Colour leastUsed (const juce::Array<juce::Colour>& inUse)
    {
        size_t best = 0;
        int bestCount = std::numeric_limits<int>::max();
        for (size_t i = 0; i < palette.size(); ++i)
        {
            int count = 0;
            for (const auto& c : inUse)
                count += c == get (i) ? 1 : 0;
            if (count < bestCount)
            {
                best = i;
                bestCount = count;
            }
        }
        return get (best);
    }
}
