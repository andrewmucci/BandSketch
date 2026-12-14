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
            auto* content = new MainComponent(); // (this also applies your saved interface size)
            setContentOwned (content, true);     // put our UI inside the window
            setResizable (true, true);
            fitOnScreen();

            // Back where you left it last time (if that's still on a screen).
            if (const auto saved = content->getSavedWindowState(); saved.isNotEmpty())
            {
                restoreWindowStateFromString (saved);
                if (! isFullScreen() && ! isOnAScreen())
                    fitOnScreen();
            }

            // A new interface size makes everything bigger or smaller, the window too: fit it again.
            content->onInterfaceSizeChanged = [this] { if (! isFullScreen()) fitOnScreen(); };

            setVisible (true);
            getContentComponent()->grabKeyboardFocus(); // so the spacebar works straight away
        }

        // Fit on the screen: never bigger than the space above the taskbar (on a
        // laptop with display scaling that's often under 880 pixels tall), and
        // centred in it, so the title bar is always visible. (Sizes here are in the
        // app's own units, so they already allow for the interface size.)
        void fitOnScreen()
        {
            const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
            if (display == nullptr)
            {
                setResizeLimits (900, 600, 10000, 10000);
                centreWithSize (getWidth(), getHeight());
                return;
            }

            const auto screen = display->userBounds.toNearestInt().reduced (8);
            const int titleBarSpace = 32; // (the native title bar is added outside our size)
            const int availableHeight = screen.getHeight() - titleBarSpace;

            // The smallest the window may be: 900 x 600, or less if the screen (at this size) is smaller.
            setResizeLimits (juce::jmin (900, screen.getWidth()), juce::jmin (600, availableHeight), 10000, 10000);

            const int width = juce::jmin (getWidth(), screen.getWidth());
            const int height = juce::jmin (getHeight(), availableHeight);
            setBounds (juce::Rectangle<int> (width, height).withCentre (screen.getCentre())
                                                           .withY (screen.getY() + titleBarSpace
                                                                   + juce::jmax (0, (availableHeight - height) / 2)));
        }

        ~MainWindow() override
        {
            // Remember where the window is for next time.
            if (auto* content = dynamic_cast<MainComponent*> (getContentComponent()))
                content->saveWindowState (getWindowStateAsString());
        }

        // Is the whole title bar on one of the screens (e.g. not on a monitor that's gone)?
        bool isOnAScreen() const
        {
            const auto titleBar = getBounds().withHeight (40).translated (0, -32);
            for (const auto& display : juce::Desktop::getInstance().getDisplays().displays)
                if (display.userBounds.toNearestInt().contains (titleBar.withX (titleBar.getX() + 40).withWidth (juce::jmax (1, titleBar.getWidth() - 80))))
                    return true;
            return false;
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
