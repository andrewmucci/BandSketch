#pragma once
// Theme.h - BandSketch's design tokens: every colour, corner radius and the
// font, in one place. Change a value here and the whole app follows.
// (See docs/UI-REFRESH-PLAN.md for where this is heading.)

#include <juce_graphics/juce_graphics.h>

namespace Theme
{
    // --- Surfaces, darkest to lightest ---
    inline const juce::Colour background   { 0xff141518 }; // the window behind everything
    inline const juce::Colour surface      { 0xff1c1d21 }; // panels: tracks, Smart Controls, mixer
    inline const juce::Colour raised       { 0xff26282d }; // controls: buttons, menus, fields
    inline const juce::Colour raisedHover  { 0xff2f3238 };
    inline const juce::Colour raisedDown   { 0xff383b42 };
    inline const juce::Colour border       { 0xff2c2e34 }; // hairlines, only where needed
    inline const juce::Colour well         { 0xff101114 }; // slider tracks, meters

    // --- Text ---
    inline const juce::Colour text         { 0xffeceef2 };
    inline const juce::Colour textMuted    { 0xff9499a3 };
    inline const juce::Colour textFaint    { 0xff62666f };

    // --- Meaning ---
    inline const juce::Colour accent       { 0xff5b8cff }; // selection, focus, "on"
    inline const juce::Colour play         { 0xff34c46b };
    inline const juce::Colour record       { 0xffef4444 };
    inline const juce::Colour recordDim    { 0xff5a2328 }; // record button at rest
    inline const juce::Colour solo         { 0xfff2c94c };
    inline const juce::Colour mute         { 0xff5b8cff };
    inline const juce::Colour warning      { 0xfff2c94c };
    inline const juce::Colour cycle        { 0xfff2c94c }; // the cycle (loop) button and ruler strip

    // --- Shape ---
    constexpr float radiusSmall  = 5.0f;  // checkboxes, small chips
    constexpr float radius       = 8.0f;  // buttons, fields, menus
    constexpr float radiusLarge  = 12.0f; // panels

    // --- Type ---
    // Windows 11's own UI font, with Windows 10's as the fallback.
    inline juce::String fontName()
    {
        static const juce::String name = []
        {
            const auto installed = juce::Font::findAllTypefaceNames();
            for (auto candidate : { "Segoe UI Variable Text", "Segoe UI" })
                if (installed.contains (candidate))
                    return juce::String (candidate);
            return juce::String(); // (JUCE's default)
        }();
        return name;
    }
}
