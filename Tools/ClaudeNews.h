// Turns what Claude Code or Codex tells a hook or a status line into a message for Studio LED. Only the state, the folder name
// and a few numbers leave this file: never a question, an answer or a command.
#pragma once
#include <juce_core/juce_core.h>

namespace news
{
using juce::var;

// Tokens in the chat and life of the cache, from the last answer in the conversation file.
inline void readChat (const juce::File& file, juce::DynamicObject& out)
{
    juce::FileInputStream in (file);
    if (! in.openedOk()) return;
    const juce::int64 most = 3 << 20;
    in.setPosition (juce::jmax ((juce::int64) 0, in.getTotalLength() - most));
    juce::MemoryBlock data;
    in.readIntoMemoryBlock (data);
    juce::StringArray lines;
    lines.addLines (juce::String::fromUTF8 (static_cast<const char*> (data.getData()), (int) data.getSize()));
    bool counted = false;
    double answered = 0;
    for (int i = lines.size(); --i >= 0;)
    {
        if (! lines[i].contains ("\"usage\"")) continue;
        const auto v = juce::JSON::parse (lines[i]);
        const auto u = v["message"]["usage"];
        if (v["type"].toString() != "assistant" || (bool) v["isSidechain"] || ! u.isObject()) continue;
        const double fresh = u["input_tokens"], written = u["cache_creation_input_tokens"], reused = u["cache_read_input_tokens"];
        if (fresh + written + reused <= 0) continue;
        if (! counted)
        {
            counted = true;
            out.setProperty ("tokens", fresh + written + reused);
            if (written + reused <= 0) return;             // no cache in use
            answered = (double) juce::Time::fromISO8601 (v["timestamp"].toString()).toMilliseconds() / 1000;
        }
        // The length of its life is only written when something new goes in the cache.
        const double hour = u["cache_creation"]["ephemeral_1h_input_tokens"], minutes = u["cache_creation"]["ephemeral_5m_input_tokens"];
        if (hour + minutes <= 0) continue;
        const double life = hour > 0 ? 3600 : 300;
        if (answered > 0) { out.setProperty ("cache_until", answered + life); out.setProperty ("cache_total", life); }
        return;
    }
}

// Where Claude Code will sum up the chat, which is what "full" means: often long before the limit of the model.
// The rule: code.claude.com/docs/en/model-config, "Context window and auto-compaction".
inline double chatWindow (double most, const juce::String& model, const var& settings, const juce::String& variable)
{
    auto size = [] (const var& v)                          // 200000, "500k", "1M", "200"; 0 = auto
    {
        const auto s = v.toString().trim().toLowerCase();
        const double n = s.getDoubleValue();
        return n <= 0 ? 0.0 : s.endsWithChar ('m') ? n * 1e6 : s.endsWithChar ('k') || n <= 1000 ? n * 1000 : n;
    };
    if (most <= 0) return 0;
    if (settings.hasProperty ("autoCompactEnabled") && ! (bool) settings["autoCompactEnabled"]) return most;
    const auto name = model.upToFirstOccurrenceOf ("[", false, false);
    const auto own = settings["modelSettings"][juce::Identifier (name.isEmpty() ? juce::String ("none") : name)]["autoCompactWindow"];
    double w = variable.getDoubleValue();
    if (w <= 0) w = size (own);
    if (w <= 0 && own.isVoid()) w = size (settings["autoCompactWindow"]);
    if (w <= 0) w = most >= 1e6 && ! name.contains ("-4-6") ? 400000 : most;
    return juce::jmin (w, most);
}

inline var basics (const var& in, const char* from = "CLAUDE")
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("cmd", "ai_state");
    o->setProperty ("from", from);
    o->setProperty ("session", in["session_id"].toString());
    o->setProperty ("at", (double) juce::Time::currentTimeMillis() / 1000);
    const auto folder = in["cwd"].toString().replaceCharacter ('\\', '/').trimCharactersAtEnd ("/").fromLastOccurrenceOf ("/", false, false);
    o->setProperty ("project", folder);
    const auto model = in["model"].isObject() ? in["model"]["id"].toString() : in["model"].toString();
    const auto settings = juce::JSON::parse (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".claude/settings.json"));
    if (const double w = chatWindow (in["context_window"]["context_window_size"], model, settings,
                                     juce::SystemStats::getEnvironmentVariable ("CLAUDE_CODE_AUTO_COMPACT_WINDOW", {})); w > 0) o->setProperty ("window", w);
    return o;
}

inline var fromHook (const var& in, const char* from = "CLAUDE")                        // nothing = not interesting
{
    const auto event = in["hook_event_name"].toString();
    const bool helper = in["agent_id"].toString().isNotEmpty();
    juce::String state;
    int tasks = 0;
    if (event == "UserPromptSubmit" || event == "PostToolUse" || event == "PostToolUseFailure" || event == "PostCompact") state = "working";
    else if (event == "PreToolUse" || event == "PermissionRequest" || event == "Notification") state = "waiting";
    else if (event == "PreCompact") state = "compacting";
    else if (event == "Stop")                              // answered, but commands or helpers may still run in the background
    {
        const auto* running = in["background_tasks"].getArray();
        tasks = running != nullptr ? running->size() : 0;
        state = tasks > 0 ? "pending" : "done";
    }
    else if (event == "StopFailure") state = juce::StringArray { "rate_limit", "billing_error" }.contains (in["error"].toString()) ? "limit" : "error";
    else if (event == "Interrupt" || event == "SessionEnd") state = "off";
    if (state.isEmpty() || in["session_id"].toString().isEmpty()) return {};
    // Compacting by hand is not followed by an answer.
    if (event == "PostCompact" && in["trigger"].toString() == "manual") state = "off";

    auto v = basics (in, from);
    auto* o = v.getDynamicObject();
    o->setProperty ("state", state);
    if (tasks > 0) o->setProperty ("tasks", tasks);          // only how many
    if (event == "UserPromptSubmit") o->setProperty ("new", true);
    if (event == "SessionEnd") o->setProperty ("ended", true);
    if (event == "PostCompact") o->setProperty ("tokens", -1);
    if (helper) o->setProperty ("helper", true);
    return v;
}

inline var fromStatus (const var& in)
{
    if (in["session_id"].toString().isEmpty()) return {};
    auto v = basics (in);
    auto* o = v.getDynamicObject();
    for (auto [from, to] : { std::pair { "five_hour", "five_hours" }, std::pair { "seven_day", "seven_days" } })
    {
        const auto l = in["rate_limits"][from];
        if (! l.isObject()) continue;
        auto* x = new juce::DynamicObject();
        x->setProperty ("percent", l["used_percentage"]);
        x->setProperty ("resets", l["resets_at"]);
        o->setProperty (to, juce::var (x));
    }
    if (const double t = in["context_window"]["total_input_tokens"]; t > 0)
    {
        o->setProperty ("tokens", t);
        if (const double percent = in["context_window"]["used_percentage"]; percent > 0) o->setProperty ("window", t * 100 / percent);
    }
    if (const double until = in["prompt_cache"]["expires_at"]; until > 0)
    {
        o->setProperty ("cache_until", until);
        o->setProperty ("cache_total", in["prompt_cache"]["ttl"].toString() == "5m" ? 300 : 3600);
    }
    return v;
}

// The answer of Claude Code to /usage: "Current session: 22% used · ... · resets Dec 23, 10:20pm (Europe/Rome)"
inline bool readUsage (const juce::String& answer, juce::Time now, juce::DynamicObject& out)
{
    juce::StringArray lines;
    lines.addLines (answer);
    bool any = false;
    for (auto [start, key] : { std::pair { "Current session:", "five_hours" }, std::pair { "Current week (all models):", "seven_days" } })
        for (auto& l : lines)
        {
            if (! l.trim().startsWithIgnoreCase (start) || ! l.contains ("% used")) continue;
            const auto number = l.fromFirstOccurrenceOf (":", false, false).upToFirstOccurrenceOf ("%", false, false).trim();
            if (number.isEmpty() || ! number.containsOnly ("0123456789.")) continue;
            auto* x = new juce::DynamicObject();
            x->setProperty ("percent", number.getDoubleValue());
            const auto when = l.fromFirstOccurrenceOf ("resets ", false, true).upToFirstOccurrenceOf ("(", false, false).trim();
            const auto clock = when.fromLastOccurrenceOf (" ", false, false).toLowerCase();
            const int month = juce::StringArray { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" }.indexOf (when.substring (0, 3));
            const int day = when.substring (4).getIntValue(), hour = clock.getIntValue();
            if (month >= 0 && day > 0 && hour >= 1 && hour <= 12 && (clock.endsWith ("am") || clock.endsWith ("pm")))
            {
                const int h = hour % 12 + (clock.endsWith ("pm") ? 12 : 0), m = clock.fromFirstOccurrenceOf (":", false, false).getIntValue();
                const int year = now.getYear() + (month < now.getMonth() - 6 ? 1 : 0);
                x->setProperty ("resets", (double) juce::Time (year, month, day, h, m).toMilliseconds() / 1000);
            }
            out.setProperty (key, juce::var (x));
            any = true;
            break;
        }
    return any;
}

inline juce::String statusText (const var& in)             // what the terminal shows
{
    juce::StringArray parts;
    auto add = [&] (const char* name, const var& v) { if (v.isInt() || v.isInt64() || v.isDouble()) parts.add (name + juce::String (juce::roundToInt ((double) v)) + "%"); };
    add ("chat ", in["context_window"]["used_percentage"]);
    add ("5h ", in["rate_limits"]["five_hour"]["used_percentage"]);
    add ("7d ", in["rate_limits"]["seven_day"]["used_percentage"]);
    return parts.joinIntoString ("  ");
}
} // namespace news
