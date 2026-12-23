#include "Language.h"
#include <Words.h>
#include <atomic>

namespace led
{
namespace
{
struct Language { juce::String code, name; juce::StringPairArray words; };

const std::vector<Language>& all()
{
    static const auto list = []
    {
        std::vector<Language> v;
        for (int i = 0; i < Words::namedResourceListSize; ++i)
        {
            int size = 0;
            const auto* data = Words::getNamedResource (Words::namedResourceList[i], size);
            const juce::LocalisedStrings file (juce::String::fromUTF8 (data, size), false);
            v.push_back ({ juce::String (Words::originalFilenames[i]).upToLastOccurrenceOf (".", false, false), file.getLanguageName(), file.getMappings() });
        }
        std::sort (v.begin(), v.end(), [] (auto& a, auto& b) { return a.name.compareNatural (b.name) < 0; });
        v.insert (v.begin(), { "en", "English", {} });
        return v;
    }();
    return list;
}
std::atomic<int> current { 0 };
}

std::function<void (const juce::String&)> missingWord;

juce::String tr (const juce::String& english)
{
    const int i = current;
    if (i == 0 || english.isEmpty()) return english;
    const auto& words = all()[(size_t) i].words;
    if (words.containsKey (english)) return words[english];
    if (missingWord) missingWord (english);
    return english;
}

juce::StringArray languageNames()
{
    juce::StringArray names;
    for (auto& l : all()) names.add (l.name);
    return names;
}

int languageIndex() { return current; }
juce::String languageCode() { return all()[(size_t) current.load()].code; }
void setLanguage (int index) { current = juce::jlimit (0, (int) all().size() - 1, index); }
void setLanguage (const juce::String& code)
{
    int found = 0;                                         // unknown: English
    for (size_t i = 0; i < all().size(); ++i) if (all()[i].code == code) found = (int) i;
    current = found;
}
} // namespace led
