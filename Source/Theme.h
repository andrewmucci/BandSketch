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
    inline const juce::Colour textMuted    { 0xffaeb3bd };
    inline const juce::Colour textFaint    { 0xff80858f };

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
    // Every text size in the app comes from this scale (so text can't drift
    // into lots of slightly different sizes). Segoe UI looks small for its size
    // in JUCE, so these run a little bigger than you might expect.
    constexpr float textCaption = 12.5f; // tiny UPPERCASE labels, ruler numbers, region names
    constexpr float textSmall   = 14.0f; // hints, secondary lines, the status bar
    constexpr float textBody    = 15.0f; // most text: lists, menus' small print, tooltips
    constexpr float textLabel   = 15.5f; // control labels, dropdown text
    constexpr float textControl = 16.0f; // menus, buttons, value boxes
    constexpr float textTitle   = 17.5f; // track names, panel titles
    constexpr float textLarge   = 22.0f; // the big numbers (position display, headings)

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
