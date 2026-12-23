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
    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
};

class App : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Studio LED"; }
    const juce::String getApplicationVersion() override { return "1.1.0"; }
    bool moreThanOneInstanceAllowed() override { return testState().isNotEmpty(); }

    void initialise (const juce::String&) override
    {
        processor = std::make_unique<led::Processor> (true);
        juce::MemoryBlock state;
        if (file().loadFileAsData (state)) processor->setStateInformation (state.getData(), (int) state.getSize());
        window = std::make_unique<Window> (*processor);
    }
    void shutdown() override
    {
        window.reset();
        if (processor == nullptr) return;
        juce::MemoryBlock state;
        processor->getStateInformation (state);
        file().getParentDirectory().createDirectory();
        file().replaceWithData (state.getData(), state.getSize());
        processor.reset();
    }
    void anotherInstanceStarted (const juce::String&) override { if (window) window->toFront (true); }

private:
    // For tests: a second copy with its own settings file.
    static juce::String testState() { return juce::SystemStats::getEnvironmentVariable ("STUDIO_LED_STATE", {}); }
    static juce::File file()
    {
        if (testState().isNotEmpty()) return juce::File (testState());
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Studio LED/app.state");
    }
    std::unique_ptr<led::Processor> processor;
    std::unique_ptr<Window> window;
};

START_JUCE_APPLICATION (App)
