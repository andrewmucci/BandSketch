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

    constexpr int pad = 12, badgeWidth = 50, badgeHeight = 22, arrowWidth = 14, gap = 10, rowGap = 6;
}

//==============================================================================
// The list of findings (inside a Viewport, in case there are a lot).
class MixCheckPanel::Rows : public juce::Component
{
public:
    std::function<void()> onHeightChanged; // a finding was opened or closed

    void setFindings (std::vector<MixCheck::Finding> list, std::function<void (const MixCheck::Finding&)> onAction)
    {
        rows.clear();
        for (auto& finding : list)
        {
            auto row = std::make_unique<Row>();
            row->finding = std::move (finding);
            row->button.setButtonText (buttonTextFor (row->finding));
            row->button.setWantsKeyboardFocus (false);
            row->button.setColour (juce::TextButton::buttonColourId, Theme::raisedDown);
            row->button.setColour (juce::TextButton::textColourOffId, Theme::text);
            row->button.onClick = [r = row.get(), onAction] { if (onAction) onAction (r->finding); };
            addChildComponent (row->button);
            rows.push_back (std::move (row));
        }
        if (! rows.empty())
            rows.front()->open = true; // the most important one starts open
    }

    // Returns true if anything looks different now.
    bool refresh (const MixCheck::Song& songNow)
    {
        bool changed = false;
        for (auto& row : rows)
        {
            const auto status = MixCheck::getStatus (row->finding, songNow);
            if (status.fixed == row->fixed && status.detail == row->finding.detail)
                continue;
            row->fixed = status.fixed;
            row->finding.detail = status.detail;
            changed = true;
        }
        return changed;
    }

    int count (Kind kind) const
    {
        return (int) std::count_if (rows.begin(), rows.end(), [kind] (const auto& r) { return r->finding.kind == kind && ! r->fixed; });
    }
    int countFixed() const { return (int) std::count_if (rows.begin(), rows.end(), [] (const auto& r) { return r->fixed; }); }

    // Lays the rows out for this width, and returns the height they need.
    int layOut (int width)
    {
        int y = 0;
        const int titleX = pad + badgeWidth + gap;
        for (auto& row : rows)
        {
            const auto lay = [] (const juce::String& string, float size, int style, juce::Colour colour, int textWidth)
            {
                juce::AttributedString text;
                text.append (string, juce::FontOptions (Theme::fontName(), size, style), colour);
                text.setLineSpacing (2.0f);
                juce::TextLayout layout;
                layout.createLayout (text, (float) juce::jmax (40, textWidth));
                return layout;
            };
            row->title = lay (row->finding.title, Theme::textLabel, juce::Font::bold,
                              row->fixed ? Theme::textFaint : Theme::text, width - titleX - arrowWidth - gap - pad);
            row->detail = lay (row->finding.detail, Theme::textBody, juce::Font::plain,
                               row->fixed ? Theme::textFaint : Theme::textMuted, width - pad * 2);

            int height = pad + juce::jmax (badgeHeight, (int) std::ceil (row->title.getHeight()));
            row->headerHeight = height + pad;
            const bool showButton = row->open && row->button.getButtonText().isNotEmpty() && ! row->fixed;
            if (row->open)
            {
                height += 8 + (int) std::ceil (row->detail.getHeight());
                if (showButton)
                {
                    row->button.setBounds (pad, y + height + 10, 124, 30);
                    height += 10 + 30;
                }
            }
            row->button.setVisible (showButton);
            height += pad;
            row->bounds = { 0, y, width, height };
            y += height + rowGap;
        }
        return juce::jmax (0, y - rowGap);
    }

    void paint (juce::Graphics& g) override
    {
        for (const auto& row : rows)
        {
            const auto colour = row->fixed ? Theme::play : colourFor (row->finding.kind);
            const auto area = row->bounds.toFloat();
            g.setColour (Theme::raised);
            g.fillRoundedRectangle (area, Theme::radius);
            g.setColour (row->fixed ? colour.withAlpha (0.5f) : colour);
            g.fillRoundedRectangle (area.withWidth (4.0f), 2.0f); // a coloured edge

            const float top = area.getY() + (float) pad;
            const auto badge = juce::Rectangle<float> ((float) pad, top, (float) badgeWidth, (float) badgeHeight);
            g.setColour (colour.withAlpha (0.18f));
            g.fillRoundedRectangle (badge, Theme::radiusSmall);
            g.setColour (colour);
            if (row->fixed)
            {
                const auto c = badge.getCentre();
                juce::Path tick;
                tick.startNewSubPath (c.x - 6.0f, c.y);
                tick.lineTo (c.x - 1.5f, c.y + 4.5f);
                tick.lineTo (c.x + 6.5f, c.y - 4.5f);
                g.strokePath (tick, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            else
            {
                g.setFont (juce::FontOptions (Theme::fontName(), Theme::textCaption, juce::Font::bold));
                g.drawText (labelFor (row->finding.kind), badge, juce::Justification::centred);
            }

            row->title.draw (g, { (float) (pad + badgeWidth + gap), top, row->title.getWidth(), row->title.getHeight() });
            if (row->open)
                row->detail.draw (g, { (float) pad, area.getY() + (float) (row->headerHeight - pad + 8),
                                       row->detail.getWidth(), row->detail.getHeight() });

            // The little arrow: > closed, v open.
            const juce::Point<float> c (area.getRight() - (float) pad - arrowWidth / 2.0f, top + badgeHeight / 2.0f);
            juce::Path arrow;
            if (row->open)
            {
                arrow.startNewSubPath (c.x - 4.5f, c.y - 2.0f);
                arrow.lineTo (c.x, c.y + 2.5f);
                arrow.lineTo (c.x + 4.5f, c.y - 2.0f);
            }
            else
            {
                arrow.startNewSubPath (c.x - 2.0f, c.y - 4.5f);
                arrow.lineTo (c.x + 2.5f, c.y);
                arrow.lineTo (c.x - 2.0f, c.y + 4.5f);
            }
            g.setColour (Theme::textFaint);
            g.strokePath (arrow, juce::PathStrokeType (1.6f));
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        setMouseCursor (getRowAt (e.getPosition()) != nullptr ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mouseWasDraggedSinceMouseDown())
            return;
        if (auto* row = getRowAt (e.getPosition()))
        {
            row->open = ! row->open;
            if (onHeightChanged)
                onHeightChanged();
        }
    }

private:
    struct Row
    {
        MixCheck::Finding finding;
        bool open = false, fixed = false;
        juce::TextButton button;
        juce::TextLayout title, detail;
        juce::Rectangle<int> bounds;
        int headerHeight = 0;
    };

    Row* getRowAt (juce::Point<int> position)
    {
        for (auto& row : rows)
            if (row->bounds.contains (position))
                return row.get();
        return nullptr;
    }

    std::vector<std::unique_ptr<Row>> rows;
};

//==============================================================================
MixCheckPanel::MixCheckPanel() : rows (std::make_unique<Rows>())
{
    setTitle ("Check My Mix");
    rows->onHeightChanged = [this] { layOutRows(); };
    viewport.setViewedComponent (rows.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setWantsKeyboardFocus (false); // (Space, R and the rest keep working)
    addAndMakeVisible (viewport);

    checkAgainButton.setTooltip ("Listen to the whole song again (Ctrl+M)");
    checkAgainButton.onClick = [this] { if (onCheckAgain) onCheckAgain(); };
    closeButton.setTooltip ("Close this list (Esc)");
    closeButton.onClick = [this] { if (onClose) onClose(); };
    for (auto* button : { &checkAgainButton, &closeButton })
    {
        button->setWantsKeyboardFocus (false);
        addAndMakeVisible (*button);
    }
}

MixCheckPanel::~MixCheckPanel() = default;

void MixCheckPanel::setFindings (std::vector<MixCheck::Finding> newFindings)
{
    changedSinceCheck = false;
    rows->setFindings (std::move (newFindings), [this] (const MixCheck::Finding& finding) { if (onAction) onAction (finding); });
    viewport.setViewPosition (0, 0);
    updateSummary();
    layOutRows();
}

void MixCheckPanel::refresh (const MixCheck::Song& songNow, bool songChanged)
{
    const bool rowsChanged = rows->refresh (songNow);
    if (! rowsChanged && songChanged == changedSinceCheck)
        return;
    changedSinceCheck = songChanged;
    updateSummary();
    layOutRows();
}

void MixCheckPanel::updateSummary()
{
    const int problems = rows->count (Kind::problem), tips = rows->count (Kind::tip), fixed = rows->countFixed();
    juce::StringArray parts;
    if (problems > 0) parts.add (juce::String (problems) + " to fix");
    if (tips > 0)     parts.add (juce::String (tips) + (tips == 1 ? " tip" : " tips"));
    if (fixed > 0)    parts.add (juce::String (fixed) + " done");
    if (problems + tips > 0) summary = parts.joinIntoString (", ");
    else                     summary = fixed > 0 ? "All done!" : "Your mix looks good.";

    hint = changedSinceCheck ? "Your song has changed. Check again to update this list."
                             : "Click one to read more.";
    checkAgainButton.setColour (juce::TextButton::buttonColourId, changedSinceCheck ? Theme::accent : Theme::raised);
    repaint();
}

void MixCheckPanel::layOutRows()
{
    // (Twice, because a scrollbar appearing makes the rows narrower.)
    for (int pass = 0; pass < 2; ++pass)
    {
        const int width = viewport.getMaximumVisibleWidth();
        rows->setSize (width, rows->layOut (width));
    }
    rows->repaint();
}

void MixCheckPanel::paint (juce::Graphics& g)
{
    g.setColour (Theme::surface);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), Theme::radiusLarge);

    auto area = getLocalBounds().reduced (pad);
    g.setColour (Theme::text);
    g.setFont (juce::FontOptions (Theme::fontName(), Theme::textTitle, juce::Font::bold));
    g.drawFittedText ("Check My Mix", area.removeFromTop (30).withTrimmedRight (176), juce::Justification::centredLeft, 1);
    area.removeFromTop (6);
    g.setFont (juce::FontOptions (Theme::fontName(), Theme::textBody, juce::Font::bold));
    g.drawText (summary, area.removeFromTop (20), juce::Justification::centredLeft);
    g.setColour (Theme::textMuted);
    g.setFont (juce::FontOptions (Theme::fontName(), Theme::textSmall, juce::Font::plain));
    g.drawFittedText (hint, area.removeFromTop (20), juce::Justification::centredLeft, 1);
}

void MixCheckPanel::resized()
{
    auto area = getLocalBounds().reduced (pad);
    auto top = area.removeFromTop (30);
    closeButton.setBounds (top.removeFromRight (62));
    top.removeFromRight (6);
    checkAgainButton.setBounds (top.removeFromRight (104));
    area.removeFromTop (6 + 20 + 20 + 8);
    viewport.setBounds (area);
    layOutRows();
}
