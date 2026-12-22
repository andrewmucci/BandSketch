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

    using Topic = MixCheck::Finding::Topic;
    using Action = MixCheckPanel::Action;

    // The buttons a finding gets, the most useful first.
    std::vector<std::pair<Action, juce::String>> buttonsFor (const MixCheck::Finding& finding)
    {
        std::vector<std::pair<Action, juce::String>> buttons;
        if (finding.topic == Topic::muted)   buttons.push_back ({ Action::unmute, "Unmute" });
        if (finding.topic == Topic::soloed)  buttons.push_back ({ Action::soloOff, "Turn Solo off" });
        if (finding.topic == Topic::key)     buttons.push_back ({ Action::suggestKey, "Suggest a key" });
        if (! finding.moments.empty())       buttons.push_back ({ Action::playMoment, "Play it" });
        if (finding.trackId != -1)           buttons.push_back ({ Action::selectTrack, "Select track" });
        if (finding.kind != Kind::good && MixCheck::getTopicName (finding.topic).isNotEmpty())
        {
            const bool isChoice = finding.topic == Topic::muted || finding.topic == Topic::faderDown || finding.topic == Topic::key;
            buttons.push_back ({ Action::onPurpose, isChoice ? "It's on purpose" : "Sounds fine" });
            buttons.push_back ({ Action::notOnPurpose, "Put it back" });
        }
        return buttons;
    }

    constexpr int pad = 12, badgeWidth = 50, badgeHeight = 22, arrowWidth = 14, gap = 10, rowGap = 6;
}

//==============================================================================
// The list of findings (inside a Viewport, in case there are a lot).
class MixCheckPanel::Rows : public juce::Component
{
public:
    std::function<void()> onHeightChanged; // a finding was opened or closed

    explicit Rows (MixCheckPanel& panel) : owner (panel)
    {
        showAwayButton.setWantsKeyboardFocus (false);
        showAwayButton.onClick = [this]
        {
            showAway = ! showAway;
            if (onHeightChanged)
                onHeightChanged();
        };
        addChildComponent (showAwayButton);
    }

    void setFindings (std::vector<MixCheck::Finding> list)
    {
        rows.clear();
        showAway = false;
        for (auto& finding : list)
        {
            auto row = std::make_unique<Row>();
            auto* r = row.get();
            row->finding = std::move (finding);

            for (const auto& [action, text] : buttonsFor (row->finding))
            {
                auto button = std::make_unique<juce::TextButton> (text);
                button->setWantsKeyboardFocus (false);
                button->setColour (juce::TextButton::buttonColourId, Theme::raisedDown);
                button->setColour (juce::TextButton::textColourOffId, Theme::text);
                button->onClick = [this, r, a = action]
                {
                    const int moment = r->nextMoment;
                    if (a == Action::playMoment)
                    {
                        r->nextMoment = (r->nextMoment + 1) % (int) r->finding.moments.size();
                        updatePlayButton (*r);
                    }
                    if (owner.onAction)
                        owner.onAction (r->finding, a, moment);
                };
                addChildComponent (*button);
                row->buttons.push_back ({ action, std::move (button) });
            }
            updatePlayButton (*row);

            if (row->finding.topic == Topic::faderDown)
            {
                // The same slider as in the Mixer: more room for the useful settings.
                row->volume = std::make_unique<juce::Slider> (juce::Slider::LinearHorizontal, juce::Slider::NoTextBox);
                row->volume->setTitle ("Volume of the track");
                row->volume->setRange (0.0, 1.0);
                row->volume->setSkewFactorFromMidPoint (0.3);
                row->volume->setScrollWheelEnabled (false); // (the wheel scrolls the list)
                row->volume->setWantsKeyboardFocus (false);
                row->volume->onValueChange = [this, r]
                {
                    if (owner.onVolume)
                        owner.onVolume (r->finding, (float) r->volume->getValue());
                };
                addChildComponent (*row->volume);
            }
            rows.push_back (std::move (row));
        }

        // The most important one starts open.
        const auto first = std::find_if (rows.begin(), rows.end(), [] (const auto& r) { return ! r->finding.onPurpose; });
        if (first != rows.end())
            (*first)->open = true;
    }

    // Returns true if anything looks different now.
    bool refresh (const MixCheck::Song& songNow)
    {
        bool changed = false;
        for (auto& row : rows)
        {
            const auto status = MixCheck::getStatus (row->finding, songNow);
            if (row->volume != nullptr && status.volume >= 0.0f && ! row->volume->isMouseButtonDown())
                row->volume->setValue (status.volume, juce::dontSendNotification);
            if (status.fixed == row->fixed && status.detail == row->finding.detail && status.onPurpose == row->finding.onPurpose)
                continue;
            row->fixed = status.fixed;
            row->finding.detail = status.detail;
            row->finding.onPurpose = status.onPurpose;
            changed = true;
        }
        return changed;
    }

    int count (Kind kind) const
    {
        return (int) std::count_if (rows.begin(), rows.end(), [kind] (const auto& r)
                                    { return r->finding.kind == kind && ! r->fixed && ! r->finding.onPurpose; });
    }
    int countAway() const { return (int) std::count_if (rows.begin(), rows.end(), [] (const auto& r) { return r->finding.onPurpose; }); }
    int countFixed() const { return (int) std::count_if (rows.begin(), rows.end(), [] (const auto& r) { return r->fixed && ! r->finding.onPurpose; }); }

    // Lays the rows out for this width, and returns the height they need.
    int layOut (int width)
    {
        int y = 0;
        const int titleX = pad + badgeWidth + gap;
        for (auto& row : rows)
        {
            const bool away = row->finding.onPurpose;
            row->visible = ! away || showAway;
            for (auto& [action, button] : row->buttons)
                button->setVisible (false);
            if (row->volume != nullptr)
                row->volume->setVisible (row->visible && row->open && ! away);
            if (! row->visible)
            {
                row->bounds = {};
                continue;
            }

            const bool faint = row->fixed || away;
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
                              faint ? Theme::textFaint : Theme::text, width - titleX - arrowWidth - gap - pad);
            row->detail = lay (row->finding.detail, Theme::textBody, juce::Font::plain,
                               faint ? Theme::textFaint : Theme::textMuted, width - pad * 2);

            int height = pad + juce::jmax (badgeHeight, (int) std::ceil (row->title.getHeight()));
            if (row->open)
            {
                // (The slider comes first, so it stays put while the text changes.)
                if (row->volume != nullptr && ! away)
                {
                    row->volume->setBounds (pad - 6, y + height + 6, width - pad * 2 + 12, 28);
                    height += 6 + 28;
                }
                row->detailTop = height + 8;
                height = row->detailTop + (int) std::ceil (row->detail.getHeight());

                // The buttons, side by side, on to a new line when there's no room.
                int x = pad, rowTop = -1;
                for (auto& [action, button] : row->buttons)
                {
                    const bool wanted = away ? action == Action::notOnPurpose : (action != Action::notOnPurpose && ! row->fixed);
                    if (! wanted)
                        continue;
                    const int buttonWidth = button->getBestWidthForHeight (30);
                    if (rowTop < 0 || (x > pad && x + buttonWidth > width - pad))
                    {
                        rowTop = rowTop < 0 ? height + 10 : rowTop + 30 + 6;
                        x = pad;
                    }
                    button->setBounds (x, y + rowTop, buttonWidth, 30);
                    button->setVisible (true);
                    x += buttonWidth + 6;
                    height = rowTop + 30;
                }
            }
            height += pad;
            row->bounds = { 0, y, width, height };
            y += height + rowGap;
        }

        const int away = countAway();
        showAwayButton.setVisible (away > 0);
        if (away > 0)
        {
            showAwayButton.setButtonText (showAway ? juce::String ("Hide the ones you put away")
                                                   : "Show " + juce::String (away) + " you put away");
            showAwayButton.setBounds (0, y, width, 30);
            y += 30 + rowGap;
        }
        return juce::jmax (0, y - rowGap);
    }

    void paint (juce::Graphics& g) override
    {
        for (const auto& row : rows)
        {
            if (! row->visible)
                continue;
            const bool away = row->finding.onPurpose, ticked = row->fixed && ! away;
            const auto colour = away ? Theme::textFaint : ticked ? Theme::play : colourFor (row->finding.kind);
            const auto area = row->bounds.toFloat();
            g.setColour (Theme::raised);
            g.fillRoundedRectangle (area, Theme::radius);
            g.setColour (ticked ? colour.withAlpha (0.5f) : colour);
            g.fillRoundedRectangle (area.withWidth (4.0f), 2.0f); // a coloured edge

            const float top = area.getY() + (float) pad;
            const auto badge = juce::Rectangle<float> ((float) pad, top, (float) badgeWidth, (float) badgeHeight);
            g.setColour (colour.withAlpha (0.18f));
            g.fillRoundedRectangle (badge, Theme::radiusSmall);
            g.setColour (colour);
            if (ticked)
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
                g.drawText (away ? juce::String ("OK") : labelFor (row->finding.kind), badge, juce::Justification::centred);
            }

            row->title.draw (g, { (float) (pad + badgeWidth + gap), top, row->title.getWidth(), row->title.getHeight() });
            if (row->open)
                row->detail.draw (g, { (float) pad, area.getY() + (float) row->detailTop,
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
        bool open = false, fixed = false, visible = true;
        int nextMoment = 0; // which distorted moment "Play it" plays next
        std::vector<std::pair<Action, std::unique_ptr<juce::TextButton>>> buttons;
        std::unique_ptr<juce::Slider> volume; // for a track that's turned down
        juce::TextLayout title, detail;
        juce::Rectangle<int> bounds;
        int detailTop = 0;
    };

    Row* getRowAt (juce::Point<int> position)
    {
        for (auto& row : rows)
            if (row->bounds.contains (position))
                return row.get();
        return nullptr;
    }

    static void updatePlayButton (Row& row)
    {
        const int moments = (int) row.finding.moments.size();
        if (moments > 1)
            for (auto& [action, button] : row.buttons)
                if (action == Action::playMoment)
                    button->setButtonText ("Play " + juce::String (row.nextMoment + 1) + " of " + juce::String (moments));
    }

    MixCheckPanel& owner;
    std::vector<std::unique_ptr<Row>> rows;
    juce::TextButton showAwayButton; // "Show 2 you put away"
    bool showAway = false;
};

//==============================================================================
MixCheckPanel::MixCheckPanel() : rows (std::make_unique<Rows> (*this))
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
    rows->setFindings (std::move (newFindings));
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
                             : "Click one to read more and fix it.";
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
