// Connects Claude Code: writes in its settings which program to call when something happens. The user's own settings stay.
#pragma once
#include <juce_core/juce_core.h>

namespace led::claude
{
juce::File settingsFile();                                 // ~/.claude/settings.json
juce::File findBridge (const juce::String& remembered);    // StudioLEDMcp, where it usually is; or no file
bool isConnected (const juce::File& settings);
bool connect (const juce::File& settings, const juce::File& bridge, juce::String& error);   // keeps a copy of the old settings next to them
bool disconnect (const juce::File& settings, juce::String& error);
} // namespace led::claude
