// Presets and drawn animations: plain JSON, easy to share.
#pragma once
#include "Core.h"
#include <functional>
#include <optional>

namespace led
{
struct Animation                                           // pictures in a loop
{
    static constexpr int mostFrames = 64;
    std::vector<Frame> frames;
    double length = 4;                                     // of the whole loop
    bool beats = true;                                     // length in beats, otherwise in seconds
    void draw (Frame&, int x0, int width, double beatsNow, double secondsNow) const;
};
// {"palette":{"R":"#ff0000"},"frames":[["64 letters", 16 rows]],"beats":4} or "seconds". Other letters are dark.
const Animation& heart();                                  // beats until someone draws something else
std::optional<Animation> parseAnimation (const juce::var&, juce::String& error);

struct Preset
{
    juce::String name;
    bool ai = false;                                       // made by an AI: only those can be changed by one
    juce::var look;                                        // settings, text, target and animation
};

class PresetStore
{
public:
    static constexpr int mostByAi = 100;
    explicit PresetStore (juce::File f) : file (std::move (f)) { load(); }
    void load();
    const std::vector<Preset>& list() const { return presets; }
    static const std::vector<Preset>& builtIn();           // cannot be changed or deleted
    const Preset* find (const juce::String& name) const;   // built in too; capitals do not matter
    juce::String freeName (const juce::String& wanted) const;   // "Red", "Red 2", "Red 3"
    juce::String saveMine (const juce::String& name, const juce::var& look);   // returns the name it got
    juce::String saveAi (const juce::String& name, const juce::var& look, juce::String& error);   // returns the name it got
    std::vector<Preset> remove (const juce::String& name);  // returns what is gone, for restore
    std::vector<Preset> removeAi();
    void restore (const std::vector<Preset>&);
private:
    const Preset* own (const juce::String& name) const;
    std::vector<Preset> take (const std::function<bool (const Preset&)>&);
    bool write() const;
    juce::File file;
    std::vector<Preset> presets;
};
} // namespace led
