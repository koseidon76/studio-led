#pragma once
#include <juce_core/juce_core.h>

namespace led
{
// English is written in the code. Every file in Languages/ adds one language, see README.
juce::String tr (const juce::String& english);             // safe from any thread
juce::StringArray languageNames();                         // English first
juce::String languageCode();                               // "en", "it"...
int languageIndex();
void setLanguage (int index);
void setLanguage (const juce::String& code);
extern std::function<void (const juce::String&)> missingWord;   // for the tests only
}
