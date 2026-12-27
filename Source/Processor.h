#pragma once
#include "AiLink.h"
#include "Core.h"
#include "Guard.h"
#include "Language.h"
#include "Learn.h"
#include "Loopback.h"
#include "PanelLink.h"
#include "Presets.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace led
{
#if JUCE_MAC
inline constexpr bool onMac = true;
#else
inline constexpr bool onMac = false;
#endif

inline juce::File settingsFolder()
{
    const auto f = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    return f.getChildFile ("Application Support/Studio LED");
   #else
    return f.getChildFile ("Studio LED");
   #endif
}

class Processor : public juce::AudioProcessor, private juce::Thread
{
public:
    explicit Processor (bool isApp = false);
    ~Processor() override;

    void startEngine();
    Frame picture() const { const juce::ScopedLock l (pictureLock); return shown; }
    bool hearsAudio() const { return audible; }

    void setConnect (bool);
    void choosePanel (std::uint64_t address);              // remembered on this PC, never in the project; 0 forgets it

    // Balance target, by name. The user's own targets are kept on this PC.
    void setTarget (const juce::String& name);
    juce::String targetName() const { return params.state.getProperty ("target", "House").toString(); }
    bool hasOwnTarget() const { return params.state.hasProperty ("targetData"); }   // learned, or made by an AI
    void chooseTarget (const juce::String& name) { params.state.removeProperty ("targetData", nullptr); setTarget (name); }

    // Presets and AI, see Remote.cpp
    PresetStore presets;
    juce::var currentLook() const;
    bool applyLook (const juce::var& look, bool strict, juce::String& error);   // strict = all or nothing
    void recall (const Preset&);
    void setAnimation (const juce::var&);                  // nothing = the heart
    juce::var remote (const juce::var& request);
    bool aiAllowed() const { return ownSettings->getBoolValue ("ai", true); }
    void allowAi (bool);
    int aiPort() const { return ai.openPort(); }
    bool aiAlerts() const { return alerts; }               // over the other views; kept on this PC
    void setAiAlerts (bool);
    juce::String aiName() const { return ownSettings->getValue ("aiName"); }   // empty = the AI says its own
    void setAiName (const juce::String&);
    juce::String bridgePath() const { return ownSettings->getValue ("bridge"); }
    void rememberBridge (const juce::String& path);
    std::atomic<double> quietAfter { 1800 };               // seconds without sound until the music views go dark

    void setText (const juce::String&);
    juce::String text() const { return params.state.getProperty ("text", "STUDIO LED").toString(); }
    TargetStore store;

    enum class Learn { idle, files, listening, ready, failed };
    Learn learnState();                                    // message thread only, like the calls below
    void learnFromFiles (const juce::Array<juce::File>&);
    void learnByListening();
    void learnStopListening();
    void learnSave (const juce::String& name, bool addToOld);
    void learnCancel();
    int learnDone() const { return learner.done(); }
    int learnTotal() const { return learner.total(); }
    int learnSeconds() const { const juce::ScopedLock l (heardLock); return (int) heard.size(); }

    // Timer and countdown. They keep running when another view is on the panel.
    void timerStartPause();
    void timerReset();
    bool timerRuns() const { const juce::ScopedLock l (showLock); return timer.running; }
    bool countdownStartPause();                            // false = the text is not a time
    void countdownReset();
    bool countdownRuns() const { const juce::ScopedLock l (showLock); return countdown.running; }
    void setCountdownText (const juce::String&);
    juce::String countdownText() const { return params.state.getProperty ("countdown", "10").toString(); }
    juce::String correlationText (int band) const;         // now and the lowest since reset, "--" without sound
    juce::String peakText() const;                         // highest peak left and right since reset
    WeatherService weather;
    void setCity (const juce::String&);                    // kept on this PC, never in the project
    juce::String city() const { return ownSettings->getValue ("city"); }
    PrinterService printer;                                // app only, never Mac
    void setPrinter (const juce::String& address);         // kept on this PC, never in a project, a preset or an answer to an AI
    juce::String printerAddress() const { return ownSettings->getValue ("printer"); }
    bool staysOpen() const { return ownSettings->getBoolValue ("tray", true); }   // closing the window leaves the app near the clock
    void setStaysOpen (bool on) { keep ("tray", on); }
    bool firstHide();                                      // true only once: time to explain
    void chooseLanguage (int index);                       // for every Studio LED on this PC
    void resetNumbers() { wantReset = true; }
    std::uint64_t chosenPanel() const { return panelChoice; }

    const bool app;
    juce::AudioProcessorValueTreeState params;
    PanelLink panel;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { processBlock (b, m); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Studio LED"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

private:
    void run() override;
    float value (const char* id) const { return params.getRawParameterValue (id)->load(); }

    Beat beatNow (const BeatTracker&, double now, double lastAudio, double dt);
    void restoreExtras();
    void embedTarget (const Genre&);

    struct Clock { double beats = 0, bpm = 0, at = -1e9; bool playing = false, recording = false; };
    juce::SpinLock clockLock;
    Clock clock;
    double disagree = 0, amount = 0;
    bool followHost = true;

    FileLearner learner;
    Learn learning = Learn::idle;
    std::vector<Profile> learned;
    void setLearn (Learn);
    std::atomic<int> learnPhase { 0 };
    std::atomic<double> learnSince { 0 };
    LearnShow learnShow (double now) const;
    std::atomic<bool> listening { false };
    juce::CriticalSection heardLock;
    std::vector<Bands> heard;

    juce::CriticalSection showLock;
    Genre target;
    TextMask mask;
    Stopwatch timer, countdown;
    double countdownTotal = 600;
    std::shared_ptr<const Animation> animation;
    std::array<std::atomic<float>, 2> correlation { 9.0f, 9.0f }, lowest { 9.0f, 9.0f }, peaks { -100.0f, -100.0f };   // 9 = no sound
    std::atomic<int> aiBright { 100 };                     // an AI can only go below the user's brightness
    std::atomic<bool> wantReset { false }, alerts { false };
    AiBoard board;                                         // under showLock, like the name
    juce::String ownAiName;
    AiShow aiShow() const;
    PrintShow printShow() const;
    void keep (const char* key, const juce::var&);         // writes one of the settings of this PC

    StereoFifo sound;
    std::unique_ptr<Loopback> loopback;                    // app only
    std::unique_ptr<juce::PropertiesFile> ownSettings;
    std::atomic<std::uint64_t> panelChoice { 0 };
    std::atomic<bool> audible { false };
    juce::CriticalSection pictureLock;
    Frame shown;
    JUCE_DECLARE_WEAK_REFERENCEABLE (Processor)
    AiLink ai;                                             // last: it stops first
};
} // namespace led
