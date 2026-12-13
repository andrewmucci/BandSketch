// Main.cpp - the app's starting point.
// JUCE calls initialise() when the app launches and shutdown() when it quits.
// Our only job here is to open one window that shows MainComponent.

#include <juce_gui_extra/juce_gui_extra.h>
#include "MainComponent.h"
#include "BandSketchLookAndFeel.h"
#include "Theme.h"

class BandSketchApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise (const juce::String&) override
    {
        // Every control in the app (and its dialogs) is drawn in BandSketch's style.
        juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);
        mainWindow = std::make_unique<MainWindow> (getApplicationName());
    }

    void shutdown() override
    {
        mainWindow = nullptr;                              // closes the window
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr); // (before lookAndFeel itself goes)
    }
    // Closing the window (or Windows asking us to quit): check for unsaved changes first.
    void systemRequestedQuit() override
    {
        if (mainWindow != nullptr)
            if (auto* content = dynamic_cast<MainComponent*> (mainWindow->getContentComponent()))
            {
                content->askToSaveChanges ([] { juce::JUCEApplication::getInstance()->quit(); });
                return;
            }

        quit();
    }

private:
    // The actual desktop window (title bar, minimise/maximise/close buttons).
    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (const juce::String& name)
            : DocumentWindow (name, Theme::background, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);              // normal Windows title bar
            setContentOwned (new MainComponent(), true); // put our UI inside the window
            setResizable (true, true);
            setResizeLimits (900, 600, 10000, 10000);

            // Fit on the screen: never bigger than the space above the taskbar
            // (on a laptop with display scaling that's often under 880 pixels
            // tall), and centred in it, so the title bar is always visible.
            if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            {
                const auto screen = display->userBounds.toNearestInt().reduced (8);
                const int titleBarSpace = 32; // (the native title bar is added outside our size)
                const int width = juce::jmin (getWidth(), screen.getWidth());
                const int height = juce::jmin (getHeight(), screen.getHeight() - titleBarSpace);
                setBounds (juce::Rectangle<int> (width, height).withCentre (screen.getCentre())
                                                               .withY (screen.getY() + titleBarSpace
                                                                       + juce::jmax (0, (screen.getHeight() - titleBarSpace - height) / 2)));
            }
            else
            {
                centreWithSize (getWidth(), getHeight());
            }

            setVisible (true);
            getContentComponent()->grabKeyboardFocus(); // so the spacebar works straight away
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

    private:
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
    };

    BandSketchLookAndFeel lookAndFeel; // (declared first, so it outlives the window)
    std::unique_ptr<MainWindow> mainWindow;
};

// This macro creates the real Windows "main" function for us.
START_JUCE_APPLICATION (BandSketchApplication)
