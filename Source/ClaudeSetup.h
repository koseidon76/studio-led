// Connects Claude Code or Codex: writes in their settings which program to call when something happens. The user's own settings stay.
#pragma once
#include <juce_core/juce_core.h>

namespace led::claude
{
enum class Program { claudeCode, codex };
juce::File settingsFile (Program = Program::claudeCode);   // ~/.claude/settings.json, ~/.codex/hooks.json
juce::File findBridge (const juce::String& remembered);    // StudioLEDMcp, where it usually is; or no file
bool isConnected (const juce::File& settings);
bool connect (const juce::File& settings, const juce::File& bridge, juce::String& error, Program = Program::claudeCode);   // keeps a copy of the old settings next to them
bool disconnect (const juce::File& settings, juce::String& error);
} // namespace led::claude
