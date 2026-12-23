#include "ClaudeSetup.h"
#include "LastNews.h"

namespace led::claude
{
namespace
{
#if JUCE_WINDOWS
constexpr const char* bridgeName = "StudioLEDMcp.exe";
#else
constexpr const char* bridgeName = "StudioLEDMcp";
#endif
struct Event { const char *name, *matcher; bool background; };
constexpr Event events[] {
    { "UserPromptSubmit", "", true }, { "PreToolUse", "AskUserQuestion|ExitPlanMode", true }, { "PermissionRequest", "", true },
    { "Notification", "elicitation_dialog|elicitation_url_dialog", true }, { "PostToolUse", "", true }, { "PostToolUseFailure", "", true },
    { "PreCompact", "", true }, { "PostCompact", "", true }, { "Stop", "", true }, { "StopFailure", "", true }, { "Interrupt", "", false }, { "SessionEnd", "", false } };
// learn.chatgpt.com/docs/hooks: the same shape, but no "args", and the command goes through a shell.
constexpr Event codexEvents[] {
    { "UserPromptSubmit", "", true }, { "PreToolUse", "^request_user_input$", true }, { "PermissionRequest", "", true }, { "PostToolUse", "", true },
    { "PreCompact", "", true }, { "PostCompact", "", true }, { "Stop", "", true }, { "Interrupt", "", false }, { "SessionEnd", "", false } };

juce::var object (std::initializer_list<std::pair<const char*, juce::var>> items)
{
    auto* o = new juce::DynamicObject();
    for (auto& i : items) o->setProperty (i.first, i.second);
    return o;
}
bool isOurs (const juce::var& v) { return v["command"].toString().contains ("StudioLEDMcp"); }

bool read (const juce::File& f, juce::var& out)
{
    if (! f.existsAsFile() || f.loadFileAsString().trim().isEmpty()) { out = juce::var (new juce::DynamicObject()); return true; }
    return juce::JSON::parse (f.loadFileAsString(), out).wasOk() && out.getDynamicObject() != nullptr;
}

bool write (const juce::File& f, const juce::var& v, juce::String& error)
{
    const auto copy = f.getSiblingFile (f.getFileNameWithoutExtension() + ".before-studio-led.json");
    if ((f.existsAsFile() && ! copy.existsAsFile() && ! f.copyFileTo (copy)) || ! f.getParentDirectory().createDirectory()
        || ! f.replaceWithText (juce::JSON::toString (v) + "\n", false, false, "\n")) { error = "Could not write the file"; return false; }
    return true;
}

bool removeOurs (juce::var& root)                          // false = the hooks are not in a shape we know
{
    auto* top = root.getDynamicObject();
    if (isOurs (root["statusLine"])) top->removeProperty ("statusLine");
    if (! top->hasProperty ("hooks")) return true;
    auto* hooks = root["hooks"].getDynamicObject();
    if (hooks == nullptr) return false;
    juce::StringArray names;
    for (auto& e : hooks->getProperties()) names.add (e.name.toString());
    for (auto& n : names)
    {
        const auto value = hooks->getProperty (n);
        auto* groups = value.getArray();
        if (groups == nullptr) continue;
        bool touched = false;
        for (int g = groups->size(); --g >= 0;)
        {
            const auto inner = groups->getReference (g)["hooks"];
            auto* list = inner.getArray();
            if (list == nullptr) continue;
            const int before = list->size();
            for (int i = before; --i >= 0;) if (isOurs (list->getReference (i))) list->remove (i);
            if (list->size() != before) { touched = true; if (list->isEmpty()) groups->remove (g); }
        }
        if (touched && groups->isEmpty()) hooks->removeProperty (n);
    }
    if (hooks->getProperties().isEmpty()) top->removeProperty ("hooks");
    return true;
}
}

juce::File settingsFile (Program program)
{
    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    if (program == Program::claudeCode) return home.getChildFile (".claude/settings.json");
    const auto own = juce::SystemStats::getEnvironmentVariable ("CODEX_HOME", {});
    return (juce::File::isAbsolutePath (own) ? juce::File (own) : home.getChildFile (".codex")).getChildFile ("hooks.json");
}

juce::File findBridge (const juce::String& remembered)
{
    if (juce::File::isAbsolutePath (remembered) && juce::File (remembered).existsAsFile()) return juce::File (remembered);
    const auto program = juce::File::getSpecialLocation (juce::File::currentApplicationFile);
    for (auto& f : { program.getSiblingFile (bridgeName),
                     juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("STUDIO LED").getChildFile (bridgeName) })
        if (f.existsAsFile()) return f;
    return {};
}

bool isConnected (const juce::File& settings)
{
    juce::var v;
    if (! read (settings, v)) return false;
    if (auto* groups = v["hooks"]["Stop"].getArray())
        for (auto& g : *groups) if (auto* list = g["hooks"].getArray()) for (auto& h : *list) if (isOurs (h)) return true;
    return false;
}

static const char* unreadable (const juce::File& settings) { return settings.getFileName() == "hooks.json" ? "Codex's settings could not be read" : "Claude's settings could not be read"; }

bool connect (const juce::File& settings, const juce::File& bridge, juce::String& error, Program program)
{
    const bool codex = program == Program::codex;
    juce::var root;
    if (codex && ! settings.getParentDirectory().isDirectory()) { error = "Codex not found"; return false; }
    if (! read (settings, root) || ! removeOurs (root)) { error = unreadable (settings); return false; }
    if (! bridge.existsAsFile()) { error = "StudioLEDMcp not found"; return false; }
    auto* top = root.getDynamicObject();
    if (! top->hasProperty ("hooks")) top->setProperty ("hooks", juce::var (new juce::DynamicObject()));
    auto* hooks = root["hooks"].getDynamicObject();
    const auto path = bridge.getFullPathName();
    auto add = [&] (const Event& e)
    {
        auto call = codex ? object ({ { "type", "command" }, { "command", "\"" + path + "\" --hook codex" } })
                          : object ({ { "type", "command" }, { "command", path }, { "args", juce::Array<juce::var> { "--hook" } } });
        if (e.background) call.getDynamicObject()->setProperty ("async", true);
        auto group = object ({ { "hooks", juce::Array<juce::var> { call } } });
        if (*e.matcher != 0) group.getDynamicObject()->setProperty ("matcher", e.matcher);
        juce::Array<juce::var> groups;
        if (auto* old = hooks->getProperty (e.name).getArray()) groups = *old;
        groups.add (group);
        hooks->setProperty (e.name, groups);
    };
    if (codex) { for (auto& e : codexEvents) add (e); return write (settings, root, error); }
    for (auto& e : events) add (e);
    // The limits of the plan only reach a status line. If the user already has one it stays, and Usage has no data.
    if (! top->hasProperty ("statusLine"))
        top->setProperty ("statusLine", object ({ { "type", "command" }, { "command", "\"" + path.replaceCharacter ('\\', '/') + "\" --status" } }));
    return write (settings, root, error);
}

bool disconnect (const juce::File& settings, juce::String& error)
{
    juce::var root;
    if (! read (settings, root) || ! removeOurs (root)) { error = unreadable (settings); return false; }
    if (! write (settings, root, error)) return false;
    lastNews::forget (settings.getParentDirectory());
    return true;
}
} // namespace led::claude
