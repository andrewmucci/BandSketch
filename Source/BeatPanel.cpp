#include "BeatPanel.h"
#include "BeatNumbers.h"
#include "Theme.h"

BeatPanel::BeatPanel (const Transport& t)
    : transport (t),
      onEveryFrame (this, [this] { if (isShowing()) repaint(); })
{
    setInterceptsMouseClicks (false, false);
}

void BeatPanel::paint (juce::Graphics& g)
{
    g.setColour (Theme::surface);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), Theme::radiusLarge);

    const int beatsPerBar = juce::jmax (1, transport.timeSigNumerator.load());
    const bool recording = transport.isRecording;
    const auto beat = BeatNumbers::beatAt (transport.currentPosition.load(), beatsPerBar, transport.getQuarterNotesPerClick(),
                                           recording, transport.recordStartPosition.load());

    // On the left: what's happening.
    auto area = getLocalBounds().reduced (20, 14);
    auto words = area.removeFromLeft (juce::jlimit (110, 210, getWidth() / 6)).withSizeKeepingCentre (juce::jlimit (110, 210, getWidth() / 6), 76);
    const auto draw = [&] (const juce::String& text, float size, bool bold, juce::Colour colour, int height)
    {
        g.setColour (colour);
        g.setFont (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
        g.drawText (text, words.removeFromTop (height), juce::Justification::centredLeft);
    };
    const auto barText = "Bar " + juce::String (juce::jmax (1, beat.bar));
    if (beat.countingIn)
    {
        draw ("COUNT-IN", Theme::textCaption, true, Theme::warning, 20);
        draw ("Get ready", Theme::textLarge, true, Theme::text, 32);
        draw ("Starts in " + juce::String (beat.beatsLeft), Theme::textBody, false, Theme::textMuted, 24);
    }
    else
    {
        draw (recording ? "RECORDING" : "PLAYING", Theme::textCaption, true, recording ? Theme::record : Theme::play, 20);
        draw (recording ? trackName : barText, Theme::textLarge, true, Theme::text, 32);
        if (recording)
            draw (barText, Theme::textBody, false, Theme::textMuted, 24);
    }

    // The numbers. The lit one is brightest right on the beat, then fades a little,
    // so you can see every beat land.
    area.removeFromLeft (16);
    const float gap = beatsPerBar > 5 ? 8.0f : 14.0f;
    const float width = ((float) area.getWidth() - gap * (float) (beatsPerBar - 1)) / (float) beatsPerBar;
    const auto box = area.toFloat().withWidth (width);
    g.setFont (juce::FontOptions (juce::jmin (70.0f, width * 0.8f), juce::Font::bold));
    for (int number = 1; number <= beatsPerBar; ++number)
    {
        const auto place = box.translated ((width + gap) * (float) (number - 1), 0.0f);
        const bool lit = number == beat.number;
        const auto colour = beat.countingIn || number == 1 ? Theme::warning : Theme::play;
        g.setColour (lit ? colour.interpolatedWith (Theme::well, 0.3f * (float) beat.phase) : Theme::well);
        g.fillRoundedRectangle (place, Theme::radius);
        g.setColour (lit ? Theme::background : Theme::textFaint.withAlpha (0.6f));
        g.drawText (juce::String (number), place, juce::Justification::centred, false);
    }
}
