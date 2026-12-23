// "Learn": turns finished tracks into a Balance target.
#pragma once
#include "Core.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <optional>

namespace led
{
using Bands = std::array<double, 4>;

struct Profile { Bands level {}, spread {}; };             // average of one track in dB, and how much it moves

// Only the full parts of a track count: intro and breaks without low end are left out.
std::optional<Profile> trackProfile (const std::vector<Bands>& blocks);

// The centre is the average of the tracks. The width is how much they differ, or with
// one or two tracks how much the music itself moves.
Genre makeTarget (const std::vector<Profile>& tracks);

class FileLearner : private juce::Thread
{
public:
    FileLearner() : juce::Thread ("Studio LED learn") {}
    ~FileLearner() override { stopThread (5000); }
    static juce::Array<juce::File> audioFiles (const juce::StringArray& paths);   // opens folders too
    static std::optional<Profile> analyse (const juce::File&, const std::function<bool()>& stop);

    void start (const juce::Array<juce::File>&);
    void cancel() { stopThread (5000); }
    bool isBusy() const { return isThreadRunning(); }
    int done() const { return finished; }
    int total() const { return count; }
    std::vector<Profile> result() const { const juce::ScopedLock l (lock); return profiles; }
private:
    void run() override;
    juce::Array<juce::File> files;
    std::atomic<int> finished { 0 }, count { 0 };
    juce::CriticalSection lock;
    std::vector<Profile> profiles;
};

struct Saved { Genre genre; std::vector<Profile> tracks; };

class TargetStore                                          // the user's own targets, shared by plugin and app
{
public:
    explicit TargetStore (juce::File f) : file (std::move (f)) { load(); }
    void load();
    void save (const juce::String& name, std::vector<Profile> tracks, bool addToOld);
    void remove (const juce::String& name);
    const Saved* find (const juce::String& name) const;    // capitals do not matter
    const std::vector<Saved>& list() const { return targets; }
private:
    void write() const;
    juce::File file;
    std::vector<Saved> targets;
};
} // namespace led
