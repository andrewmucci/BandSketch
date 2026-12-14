#include "TunerPanel.h"
#include "Theme.h"

namespace
{
    constexpr int titleWidth = 250;
    constexpr int timerHz = 20;
}

TunerPanel::TunerPanel (PitchDetector& d) : detector (d)
{
    addAndMakeVisible (doneButton);
    doneButton.setWantsKeyboardFocus (false);
    doneButton.setTooltip ("Close the tuner (T)");
    doneButton.onClick = [this] { if (onClose) onClose(); };
}

void TunerPanel::visibilityChanged()
{
    // Only listen while it's showing.
    if (isVisible())
    {
        hasNote = false;
        framesSinceHeard = 1000;
        recent.clear();
        startTimerHz (timerHz);
    }
    else
        stopTimer();
}

void TunerPanel::timerCallback()
{
    const auto reading = detector.analyse();

    if (reading.found)
    {
        // The middle of the last 5 readings: one odd reading (e.g. the pick
        // hitting the string) doesn't make the needle jump.
        recent.push_back (PitchDetector::frequencyToNote (reading.frequency));
        if (recent.size() > 5)
            recent.erase (recent.begin());
        auto sorted = recent;
        std::sort (sorted.begin(), sorted.end());
        const double exact = sorted[sorted.size() / 2];

        const int nearest = (int) std::round (exact);
        const double newCents = (exact - nearest) * 100.0;

        if (! hasNote || nearest != note || framesSinceHeard > timerHz / 2)
            cents = newCents;                       // a new note: straight there
        else
            cents += (newCents - cents) * 0.35;     // the same note: glide smoothly

        note = nearest;
        frequency = 440.0 * std::pow (2.0, (exact - 69.0) / 12.0);
        hasNote = true;
        framesSinceHeard = 0;
    }
    else if (++framesSinceHeard > timerHz * 2) // 2 seconds of nothing: go back to waiting
    {
        hasNote = false;
        recent.clear();
    }

    repaint();
}

void TunerPanel::resized()
{
    doneButton.setBounds (getLocalBounds().removeFromRight (120).withSizeKeepingCentre (90, 32));
}

void TunerPanel::paint (juce::Graphics& g)
{
    g.setColour (Theme::surface);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), Theme::radiusLarge);

    const bool fresh = hasNote && framesSinceHeard < timerHz / 2; // heard in the last half second
    const bool inTune = hasNote && std::abs (cents) <= inTuneCents;
    const auto noteColour = ! hasNote ? Theme::textFaint
                          : inTune     ? Theme::play
                          : std::abs (cents) <= 15.0 ? Theme::warning : Theme::record;

    // Title on the left.
    auto area = getLocalBounds().reduced (20, 16);
    area.removeFromRight (100); // (the Done button)
    auto title = area.removeFromLeft (titleWidth);
    g.setColour (Theme::accent);
    g.fillRoundedRectangle (title.removeFromLeft (6).withHeight (46).toFloat(), 3.0f);
    title.removeFromLeft (12);
    g.setColour (Theme::textMuted);
    g.setFont (juce::FontOptions (Theme::textBody));
    g.drawText ("TUNER", title.removeFromTop (18), juce::Justification::centredLeft);
    g.setColour (Theme::text);
    g.setFont (juce::FontOptions (Theme::textLarge, juce::Font::bold));
    g.drawText (hasNote ? (inTune ? "In tune" : (cents < 0 ? "Tune up" : "Tune down")) : "Play a string",
                title.removeFromTop (30), juce::Justification::centredLeft);
    g.setColour (Theme::textFaint);
    g.setFont (juce::FontOptions (Theme::textSmall));
    g.drawFittedText ("One string at a time, and let it ring.\nStandard tuning: E A D G B E   (A = 440 Hz)",
                      title.removeFromTop (40), juce::Justification::topLeft, 2);

    // The note: big letter, with the octave and Hz underneath.
    auto noteArea = area.removeFromLeft (150);
    g.setColour (noteColour.withAlpha (fresh || ! hasNote ? 1.0f : 0.6f));
    g.setFont (juce::FontOptions (64.0f, juce::Font::bold));
    g.drawText (hasNote ? PitchDetector::noteName (note) : juce::String ("-"),
                noteArea.removeFromTop (78), juce::Justification::centred);
    g.setColour (Theme::textMuted);
    g.setFont (juce::FontOptions (Theme::textSmall));
    g.drawText (hasNote ? juce::String (frequency, 1) + " Hz   (octave " + juce::String (note / 12 - 1) + ")" : juce::String(),
                noteArea.removeFromTop (20), juce::Justification::centred);

    // The meter: -50 cents (a quarter-tone flat) ... 0 ... +50 cents.
    area.removeFromLeft (30);
    auto meter = area.withSizeKeepingCentre (area.getWidth(), 86).toFloat();
    auto scale = meter.removeFromTop (56);
    const auto xFor = [&] (double c) { return scale.getX() + (float) ((c + 50.0) / 100.0) * scale.getWidth(); };

    g.setColour (Theme::well);
    g.fillRoundedRectangle (scale, Theme::radius);
    // The "in tune" zone in the middle.
    g.setColour (Theme::play.withAlpha (inTune ? 0.35f : 0.15f));
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xFor (-inTuneCents), scale.getY(), xFor (inTuneCents), scale.getBottom()));

    for (int c = -50; c <= 50; c += 10)
    {
        const float x = xFor (c);
        const float tick = c == 0 ? 0.0f : (c % 50 == 0 ? 14.0f : 20.0f);
        g.setColour (c == 0 ? Theme::text : Theme::textFaint);
        g.fillRect (juce::Rectangle<float> (x - (c == 0 ? 1.0f : 0.5f), scale.getY() + tick, c == 0 ? 2.0f : 1.0f,
                                            scale.getHeight() - 2.0f * tick));
    }

    if (hasNote)
    {
        const float x = xFor (juce::jlimit (-50.0, 50.0, cents));
        g.setColour (noteColour.withAlpha (fresh ? 1.0f : 0.5f));
        g.fillRoundedRectangle (juce::Rectangle<float> (x - 3.0f, scale.getY() + 4.0f, 6.0f, scale.getHeight() - 8.0f), 3.0f);
    }

    // Labels under the meter.
    meter.removeFromTop (8);
    g.setFont (juce::FontOptions (Theme::textSmall));
    g.setColour (Theme::textFaint);
    g.drawText (juce::CharPointer_UTF8 ("\xe2\x99\xad flat"), meter, juce::Justification::centredLeft);
    g.drawText (juce::CharPointer_UTF8 ("sharp \xe2\x99\xaf"), meter, juce::Justification::centredRight);
    if (hasNote)
    {
        g.setColour (noteColour);
        const int shown = (int) std::round (cents);
        g.drawText (inTune ? juce::String ("In tune") : (shown > 0 ? "+" : "") + juce::String (shown) + " cents",
                    meter, juce::Justification::centred);
    }
}
