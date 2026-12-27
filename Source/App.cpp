// The app: same engine and window as the plugin, listening to the PC audio.
#include "Editor.h"
#include <juce_gui_extra/juce_gui_extra.h>

class Window : public juce::DocumentWindow
{
public:
    explicit Window (led::Processor& p)
        : juce::DocumentWindow ("Studio LED", juce::Colour (0xff15191e), minimiseButton | closeButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (p.createEditor(), true);
        setResizable (false, false);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
        getContentComponent()->grabKeyboardFocus();
    }
    void closeButtonPressed() override { if (onClose) onClose(); }
    void show()
    {
        setVisible (true);
        if (isMinimised()) setMinimised (false);
        toFront (true);
    }
    std::function<void()> onClose;
};

#if JUCE_WINDOWS
class Tray : public juce::SystemTrayIconComponent          // the icon near the clock
{
public:
    Tray (std::function<void()> openIt, std::function<void()> quitIt) : open (std::move (openIt)), quit (std::move (quitIt))
    {
        juce::Image picture (juce::Image::ARGB, 32, 32, true);
        juce::Graphics g (picture);
        g.setColour (juce::Colour (0xff15191e));
        g.fillRoundedRectangle (0, 0, 32, 32, 6);
        const int height[] { 2, 4, 3 };
        for (int x = 0; x < 3; ++x) for (int y = 0; y < height[x]; ++y)
        {
            g.setColour (juce::Colour (y == 3 ? 0xffff3b1f : y == 2 ? 0xffffbe00 : 0xff2fd48a));
            g.fillEllipse (4.0f + (float) x * 8.5f, 24.0f - (float) y * 7.0f, 7, 6);
        }
        setIconImage (picture, picture);
        setIconTooltip ("Studio LED");
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu()) { open(); return; }
        juce::Process::makeForegroundProcess();            // or the menu stays when clicking elsewhere
        juce::PopupMenu m;
        m.addItem (1, led::tr ("Open Studio LED"));
        m.addItem (2, led::tr ("Quit"));
        m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe = juce::Component::SafePointer<Tray> (this)] (int id)
        {
            if (safe == nullptr) return;
            if (id == 1) safe->open();
            if (id == 2) safe->quit();
        });
    }
private:
    std::function<void()> open, quit;
};
#endif

class App : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Studio LED"; }
    const juce::String getApplicationVersion() override { return STUDIO_LED_VERSION; }
    bool moreThanOneInstanceAllowed() override { return testState().isNotEmpty(); }

    void initialise (const juce::String&) override
    {
        processor = std::make_unique<led::Processor> (true);
        juce::MemoryBlock state;
        if (file().loadFileAsData (state)) processor->setStateInformation (state.getData(), (int) state.getSize());
        window = std::make_unique<Window> (*processor);
        window->onClose = [this] { closeWindow(); };
       #if JUCE_WINDOWS
        tray = std::make_unique<Tray> ([this] { window->show(); }, [this] { systemRequestedQuit(); });
       #endif
    }
    void shutdown() override
    {
       #if JUCE_WINDOWS
        tray.reset();
       #endif
        window.reset();
        if (processor == nullptr) return;
        save();
        processor.reset();
    }
    void anotherInstanceStarted (const juce::String&) override { if (window) window->show(); }

private:
    void save()
    {
        juce::MemoryBlock state;
        processor->getStateInformation (state);
        file().getParentDirectory().createDirectory();
        file().replaceWithData (state.getData(), state.getSize());
    }
    void closeWindow()
    {
       #if JUCE_WINDOWS
        if (processor->staysOpen())
        {
            save();
            window->setVisible (false);
            if (processor->firstHide()) tray->showInfoBubble ("Studio LED", led::tr ("Still running here. Right click to quit."));
            return;
        }
       #endif
        systemRequestedQuit();
    }

    // For tests: a second copy with its own settings file.
    static juce::String testState() { return juce::SystemStats::getEnvironmentVariable ("STUDIO_LED_STATE", {}); }
    static juce::File file()
    {
        if (testState().isNotEmpty()) return juce::File (testState());
        return led::settingsFolder().getChildFile ("app.state");
    }
    std::unique_ptr<led::Processor> processor;
    std::unique_ptr<Window> window;
   #if JUCE_WINDOWS
    std::unique_ptr<Tray> tray;
   #endif
};

START_JUCE_APPLICATION (App)
