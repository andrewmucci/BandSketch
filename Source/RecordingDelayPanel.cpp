#include "RecordingDelayPanel.h"
#include "Theme.h"

RecordingDelayPanel::RecordingDelayPanel (Hooks h) : hooks (std::move (h))
{
    title.setText ("RECORDING TIMING", juce::dontSendNotification);
    title.setFont (juce::FontOptions (Theme::textCaption, juce::Font::bold));
    title.setColour (juce::Label::textColourId, Theme::textFaint);
    addAndMakeVisible (title);

    devices.setFont (juce::FontOptions (Theme::textBody));
    devices.setColour (juce::Label::textColourId, Theme::text);
    addAndMakeVisible (devices);

    fixLabel.setText ("Extra delay fix:", juce::dontSendNotification);
    fixLabel.setFont (juce::FontOptions (Theme::textLabel));
    fixLabel.setColour (juce::Label::textColourId, Theme::textMuted);
    addAndMakeVisible (fixLabel);

    fixSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    fixSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 24);
    fixSlider.setRange (-50.0, 250.0, 1.0);
    fixSlider.setTextValueSuffix (" ms");
    fixSlider.setDoubleClickReturnValue (true, 0.0);
    fixSlider.setTooltip ("If your recordings land late against the beat, turn this up. Double-click for 0.");
    fixSlider.onValueChange = [this]
    {
        if (hooks.setFixMs)
            hooks.setFixMs (fixSlider.getValue());
        refresh();
    };
    addAndMakeVisible (fixSlider);

    measureButton.setTooltip ("Play 8 clicks and listen for them, to measure the delay exactly");
    measureButton.onClick = [this] { askToMeasure(); };
    addAndMakeVisible (measureButton);

    explanation.setFont (juce::FontOptions (Theme::textSmall));
    explanation.setColour (juce::Label::textColourId, Theme::textMuted);
    explanation.setJustificationType (juce::Justification::topLeft);
    addAndMakeVisible (explanation);

    refresh();
    startTimerHz (5); // the devices can change while the dialog is open
}

RecordingDelayPanel::~RecordingDelayPanel()
{
    if (measuring && hooks.cancelMeasuring)
        hooks.cancelMeasuring();
}

void RecordingDelayPanel::paint (juce::Graphics& g)
{
    g.setColour (Theme::border);
    g.fillRect (0, 0, getWidth(), 1);
}

void RecordingDelayPanel::resized()
{
    auto area = getLocalBounds().reduced (16, 10);
    title.setBounds (area.removeFromTop (18));
    devices.setBounds (area.removeFromTop (22));
    area.removeFromTop (4);

    auto row = area.removeFromTop (30);
    measureButton.setBounds (row.removeFromRight (110));
    row.removeFromRight (10);
    fixLabel.setBounds (row.removeFromLeft (115));
    fixSlider.setBounds (row);

    area.removeFromTop (4);
    explanation.setBounds (area);
}

void RecordingDelayPanel::refresh()
{
    const auto description = hooks.deviceDescription ? hooks.deviceDescription() : juce::String();
    const bool hasDevice = description.isNotEmpty();

    if (description != shownDevices)
    {
        // A different device: show ITS fix.
        shownDevices = description;
        fixSlider.setValue (hasDevice && hooks.getFixMs ? hooks.getFixMs() : 0.0, juce::dontSendNotification);
    }

    devices.setText (hasDevice ? description : juce::String ("No audio device is open."), juce::dontSendNotification);
    fixSlider.setEnabled (hasDevice && ! measuring);
    measureButton.setEnabled (hasDevice && ! measuring);
    measureButton.setButtonText (measuring ? "Listening..." : "Measure...");

    if (measuring)
    {
        explanation.setText ("Listening for the clicks... keep quiet for a few seconds.", juce::dontSendNotification);
    }
    else if (hasDevice)
    {
        const double reported = hooks.reportedMs ? hooks.reportedMs() : 0.0;
        const double total = juce::jmax (0.0, reported + fixSlider.getValue());
        explanation.setText ("Windows reports " + juce::String (juce::roundToInt (reported)) + " ms of delay for these devices. "
                             "Recordings are moved " + juce::String (juce::roundToInt (total)) + " ms earlier so they land on the beat.\n"
                             "Recordings late or early against the drums? Click Measure.",
                             juce::dontSendNotification);
    }
    else
    {
        explanation.setText ({}, juce::dontSendNotification);
    }
}

void RecordingDelayPanel::timerCallback()
{
    if (measuring && hooks.isMeasuring && ! hooks.isMeasuring())
    {
        measuring = false;
        const auto result = hooks.finishMeasuring ? hooks.finishMeasuring() : LatencyMeasurer::Result();
        refresh();
        showResult (result, reportedWhenStarted);
        return;
    }
    refresh();
}

void RecordingDelayPanel::askToMeasure()
{
    auto options = juce::MessageBoxOptions()
        .withIconType (juce::MessageBoxIconType::InfoIcon)
        .withTitle ("Measure the recording delay")
        .withMessage (
        "BandSketch will play 8 clicks and listen for them, to find out exactly how late your recordings arrive.\n\n"
        "Either:\n"
        "  - hold one side of your headphones right against your mic, with the headphones turned up, or\n"
        "  - plug a cable from your interface's output into the input you record with (the record track's In 1 / In 2).\n\n"
        "Keep the room quiet. It takes about 6 seconds.")
        .withButton ("Start", 1)
        .withButton ("Cancel", 0)
        .withAssociatedComponent (getTopLevelComponent());

    juce::AlertWindow::showAsync (options, [safeThis = juce::Component::SafePointer<RecordingDelayPanel> (this)] (int button)
    {
        if (safeThis == nullptr || button != 1)
            return;

        safeThis->reportedWhenStarted = safeThis->hooks.reportedMs ? safeThis->hooks.reportedMs() : 0.0;
        if (safeThis->hooks.startMeasuring && safeThis->hooks.startMeasuring())
            safeThis->measuring = true;
        safeThis->refresh();
    });
}

void RecordingDelayPanel::showResult (const LatencyMeasurer::Result& result, double reported)
{
    if (! result.ok)
    {
        juce::String heard;
        for (auto ms : result.clickMs)
            heard << (heard.isEmpty() ? "" : ", ") << juce::roundToInt (ms);
        if (heard.isNotEmpty())
            heard = "\n(The clicks came back after " + heard + " ms.)";

        juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOk (
            juce::MessageBoxIconType::WarningIcon, "Couldn't measure it",
            result.problem + heard + "\n\nTurn your headphones up, hold them right against the mic (or use a cable), "
            "keep the room quiet, and try again. Your delay fix wasn't changed.", "OK", getTopLevelComponent()), nullptr);
        return;
    }

    const double fix = std::round (result.roundTripMs - reported);
    fixSlider.setValue (juce::jlimit (fixSlider.getMinimum(), fixSlider.getMaximum(), fix), juce::sendNotificationSync);

    juce::String message;
    message << "Your recordings arrive " << juce::roundToInt (result.roundTripMs) << " ms after the beat you hear.\n"
            << "Windows only reports " << juce::roundToInt (reported) << " ms, so BandSketch now adds "
            << juce::roundToInt (fix) << " ms for these devices.\n\n"
            << "Your next recordings will land on the beat. (Recordings you already made don't move.)\n\n"
            << "Share this number, and other people with the same interface get perfect timing "
            << "without measuring. (It opens a form on GitHub: you see everything before sending.)";

    const auto deviceNames = hooks.deviceDescription ? hooks.deviceDescription() : juce::String();
    const auto details = hooks.deviceDetails ? hooks.deviceDetails() : juce::String();
    const auto options = juce::MessageBoxOptions()
        .withIconType (juce::MessageBoxIconType::InfoIcon)
        .withTitle ("Measured")
        .withMessage (message)
        .withButton ("Share This Result", 1)
        .withButton ("OK", 0)
        .withAssociatedComponent (getTopLevelComponent());

    juce::AlertWindow::showAsync (options, [deviceNames, details, fix, total = result.roundTripMs, reported] (int button)
    {
        if (button == 1)
            shareResult (deviceNames, details, fix, total, reported);
    });
}

void RecordingDelayPanel::shareResult (const juce::String& devices, const juce::String& details,
                                       double fixMs, double totalMs, double reportedMs)
{
    // A pre-filled GitHub issue form (.github/ISSUE_TEMPLATE/interface-delay.yml).
    // Only the device names and numbers: nothing about you or your songs.
    const auto interfaceName = devices.fromFirstOccurrenceOf ("(", false, false).upToFirstOccurrenceOf (")", false, false);
    const auto title = "Interface delay: " + (interfaceName.isNotEmpty() ? interfaceName : devices)
                     + " = " + juce::String (juce::roundToInt (fixMs)) + " ms";
    const auto measurement = "Devices: " + devices
                           + "\nExtra delay (the fix): " + juce::String (juce::roundToInt (fixMs)) + " ms"
                           + "\nTotal measured: " + juce::String (juce::roundToInt (totalMs)) + " ms"
                           + "\nWindows reports: " + juce::String (juce::roundToInt (reportedMs)) + " ms\n" + details;

    juce::URL ("https://github.com/andrewmucci/BandSketch/issues/new")
        .withParameter ("template", "interface-delay.yml")
        .withParameter ("title", title)
        .withParameter ("interface", interfaceName)
        .withParameter ("extra-delay", juce::String (juce::roundToInt (fixMs)))
        .withParameter ("measurement", measurement)
        .launchInDefaultBrowser();
}
