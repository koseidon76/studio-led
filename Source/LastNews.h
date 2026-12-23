// The last thing Claude Code said, kept by StudioLEDMcp next to Claude's settings, so that a Studio LED opened later does
// not start empty. Only what Tools/ClaudeNews.h sends: state, folder name, numbers.
// Not in the settings folder of Studio LED: on Windows the desktop app of Claude gets a private copy of that place.
#pragma once
#include <juce_core/juce_core.h>

namespace led::lastNews
{
inline juce::File folder()
{
    const auto test = juce::SystemStats::getEnvironmentVariable ("STUDIO_LED_STATE", {});   // see App.cpp
    return test.isNotEmpty() ? juce::File (test).getParentDirectory() : juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".claude");
}
inline juce::File chatFile (const juce::File& f)   { return f.getChildFile ("studio-led-last.json"); }
inline juce::File limitsFile (const juce::File& f) { return f.getChildFile ("studio-led-limits.json"); }

inline juce::var read (const juce::File& f)
{
    if (! f.existsAsFile() || f.getSize() > 20000) return {};
    juce::var v;
    return juce::JSON::parse (f.loadFileAsString(), v).wasOk() && v.getDynamicObject() != nullptr ? v : juce::var();
}

inline void keep (const juce::File& place, const juce::var& message)
{
    auto* now = message.getDynamicObject();
    if (now == nullptr || (bool) message["helper"] || ! place.isDirectory()) return;
    juce::DynamicObject::Ptr out (new juce::DynamicObject());
    if (message["state"].toString().isEmpty())             // from the status line: only the limits are worth it
    {
        if (! message.hasProperty ("five_hours") && ! message.hasProperty ("seven_days")) return;
        for (auto* k : { "session", "at", "five_hours", "seven_days" }) if (now->hasProperty (k)) out->setProperty (k, message[k]);
        limitsFile (place).replaceWithText (juce::JSON::toString (juce::var (out.get()), true));
        return;
    }
    const auto old = read (chatFile (place));
    if (old["session"] == message["session"])
    {
        if ((double) old["at"] > (double) message["at"]) return;                      // late news
        if (! (bool) message["ended"])                     // a state without numbers does not forget them
            for (auto* k : { "window", "tokens", "cache_until", "cache_total" }) if (old.hasProperty (k)) out->setProperty (k, old[k]);
    }
    for (auto& p : now->getProperties()) out->setProperty (p.name, p.value);
    chatFile (place).replaceWithText (juce::JSON::toString (juce::var (out.get()), true));
}

inline void forget (const juce::File& place) { chatFile (place).deleteFile(); limitsFile (place).deleteFile(); }
} // namespace led::lastNews
