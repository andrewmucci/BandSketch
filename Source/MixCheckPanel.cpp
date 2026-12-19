#include "MixCheckPanel.h"
#include "Theme.h"

namespace
{
    using Kind = MixCheck::Finding::Kind;

    juce::Colour colourFor (Kind kind)
    {
        switch (kind)
        {
            case Kind::problem: return Theme::record;
            case Kind::tip:     return Theme::warning;
            case Kind::good:    return Theme::play;
        }
        return Theme::textMuted;
    }

    juce::String labelFor (Kind kind)
    {
        switch (kind)
        {
            case Kind::problem: return "FIX";
            case Kind::tip:     return "TIP";
            case Kind::good:    return "GOOD";
        }
        return {};
    }

    juce::String buttonTextFor (const MixCheck::Finding& finding)
    {
        if (finding.aboutKey)       return "Suggest a key";
        if (finding.trackId != -1)  return "Select track";
        return {};
    }

    constexpr int pad = 16, badgeWidth = 52, buttonWidth = 124, gap = 12;
}

// The list of rows (inside a Viewport, in case there are a lot).
class MixCheckPanel::Rows : public juce::Component
{
public:
    Rows (std::vector<MixCheck::Finding> list, std::function<void (const MixCheck::Finding&)> onAction)
        : findings (std::move (list))
    {
        for (size_t i = 0; i < findings.size(); ++i)
        {
            auto button = std::make_unique<juce::TextButton> (buttonTextFor (findings[i]));
            button->setVisible (button->getButtonText().isNotEmpty());
            button->setColour (juce::TextButton::buttonColourId, Theme::raisedDown);
            button->setColour (juce::TextButton::textColourOffId, Theme::text);
            button->onClick = [this, i, onAction] { if (onAction) onAction (findings[i]); };
            addChildComponent (*button);
            buttons.push_back (std::move (button));
        }
    }

    // Lays the rows out for this width, and returns the height they need.
    int layOut (int rowWidth)
    {
        layouts.clear();
        rowTops.clear();
        int y = 0;
        for (size_t i = 0; i < findings.size(); ++i)
        {
            const bool hasButton = buttons[i]->isVisible();
            const float textWidth = (float) (rowWidth - pad * 2 - badgeWidth - gap - (hasButton ? buttonWidth + gap : 0));

            juce::AttributedString text;
            text.append (findings[i].title + "\n", juce::FontOptions (Theme::fontName(), Theme::textTitle, juce::Font::bold), Theme::text);
            text.append (findings[i].detail, juce::FontOptions (Theme::fontName(), Theme::textBody, juce::Font::plain), Theme::textMuted);
            text.setLineSpacing (3.0f);
            juce::TextLayout layout;
            layout.createLayout (text, textWidth);

            const int rowHeight = juce::jmax (44, (int) std::ceil (layout.getHeight())) + pad * 2;
            rowTops.push_back (y);
            if (hasButton)
                buttons[i]->setBounds (rowWidth - pad - buttonWidth, y + pad, buttonWidth, 32);
            layouts.push_back (std::move (layout));
            y += rowHeight + 8;
        }
        rowTops.push_back (y);
        return juce::jmax (0, y - 8);
    }

    void paint (juce::Graphics& g) override
    {
        for (size_t i = 0; i < findings.size(); ++i)
        {
            const auto colour = colourFor (findings[i].kind);
            auto row = juce::Rectangle<int> (0, rowTops[i], getWidth(), rowTops[i + 1] - rowTops[i] - 8).toFloat();
            g.setColour (Theme::surface);
            g.fillRoundedRectangle (row, Theme::radius);
            g.setColour (colour);
            g.fillRoundedRectangle (row.withWidth (4.0f), 2.0f); // a coloured edge

            auto badge = juce::Rectangle<float> ((float) pad, row.getY() + (float) pad + 2.0f, (float) badgeWidth, 22.0f);
            g.setColour (colour.withAlpha (0.18f));
            g.fillRoundedRectangle (badge, Theme::radiusSmall);
            g.setColour (colour);
            g.setFont (juce::FontOptions (Theme::fontName(), Theme::textCaption, juce::Font::bold));
            g.drawText (labelFor (findings[i].kind), badge, juce::Justification::centred);

            const float textX = (float) (pad + badgeWidth + gap);
            layouts[i].draw (g, { textX, row.getY() + (float) pad, layouts[i].getWidth(), layouts[i].getHeight() });
        }
    }

private:
    std::vector<MixCheck::Finding> findings;
    std::vector<std::unique_ptr<juce::TextButton>> buttons;
    std::vector<juce::TextLayout> layouts;
    std::vector<int> rowTops;
};

MixCheckPanel::MixCheckPanel (std::vector<MixCheck::Finding> findings, std::function<void (const MixCheck::Finding&)> onAction)
{
    int problems = 0, tips = 0;
    for (const auto& f : findings)
    {
        problems += f.kind == Kind::problem ? 1 : 0;
        tips += f.kind == Kind::tip ? 1 : 0;
    }
    if (problems + tips == 0)
        summary = "Your mix looks good.";
    else
    {
        juce::StringArray parts;
        if (problems > 0) parts.add (juce::String (problems) + (problems == 1 ? " thing to fix" : " things to fix"));
        if (tips > 0)     parts.add (juce::String (tips) + (tips == 1 ? " tip" : " tips"));
        summary = parts.joinIntoString (" and ") + ". Nothing in your song was changed.";
    }

    rows = std::make_unique<Rows> (std::move (findings), std::move (onAction));
    viewport.setViewedComponent (rows.get(), false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    const int contentHeight = rows->layOut (width - pad * 2 - 10);
    setSize (width, juce::jmin (620, contentHeight + 56 + pad));
}

void MixCheckPanel::paint (juce::Graphics& g)
{
    g.fillAll (Theme::background);
    g.setColour (Theme::text);
    g.setFont (juce::FontOptions (Theme::fontName(), Theme::textControl, juce::Font::plain));
    g.drawText (summary, pad, pad, getWidth() - pad * 2, 24, juce::Justification::centredLeft);
}

void MixCheckPanel::resized()
{
    viewport.setBounds (getLocalBounds().withTrimmedTop (pad + 24 + 12).reduced (pad, 0).withTrimmedBottom (pad));
    const int rowsWidth = viewport.getMaximumVisibleWidth();
    rows->setSize (rowsWidth, rows->layOut (rowsWidth));
}
