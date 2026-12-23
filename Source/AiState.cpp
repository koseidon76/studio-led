#include "AiState.h"
#include <algorithm>
#include <cmath>

namespace led
{
static double number (const juce::var& v, double otherwise)
{
    if (! (v.isInt() || v.isInt64() || v.isDouble())) return otherwise;
    const auto d = (double) v;
    return std::isfinite (d) ? d : otherwise;
}

juce::String AiBoard::forPanel (const juce::String& s)
{
    juce::String out;
    for (auto c : s.toUpperCase().substring (0, 60))
        out << juce::String::charToString ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? c : (juce::juce_wchar) ' ');
    while (out.contains ("  ")) out = out.replace ("  ", " ");
    return out.trim().substring (0, 24).trim();
}

bool AiBoard::tell (const juce::var& m, double now)
{
    const auto id = m["session"].toString().substring (0, 80);
    const auto word = m["state"].toString();
    const juce::StringArray words { "off", "working", "waiting", "done", "limit", "error", "compacting", "pending" };
    const int state = words.indexOf (word);
    if (id.isEmpty() || (word.isNotEmpty() && state < 0)) return false;

    for (auto i = sessions.begin(); i != sessions.end();) if (now - juce::jmax (i->second.at, i->second.numbersAt) > 12 * 3600) i = sessions.erase (i); else ++i;
    if (sessions.size() >= 64 && sessions.find (id) == sessions.end())
        sessions.erase (std::min_element (sessions.begin(), sessions.end(), [] (auto& a, auto& b) { return a.second.at < b.second.at; }));

    auto& s = sessions[id];
    if (const auto n = forPanel (m["from"].toString()); n.isNotEmpty()) s.name = n;
    if (const auto n = forPanel (m["project"].toString()); n.isNotEmpty()) s.project = n;

    if (state >= 0)
    {
        const double told = number (m["at"], now);
        const auto next = (AiShow::State) state;
        const bool helper = (bool) m["helper"];            // a helper of the AI only says that a question has been answered
        const auto old = stateNow (s, now);
        if (helper && old == AiShow::pending) s.at = now;  // still busy
        if (told >= s.told && ! (helper && next == AiShow::working && old != AiShow::waiting && old != AiShow::working))
        {
            s.told = told;
            s.at = now;
            if (next != old) s.since = now;
            if (next == AiShow::working && ((bool) m["new"] || old == AiShow::none || old == AiShow::done || old == AiShow::limit || old == AiShow::error)) s.asked = now;
            s.state = next;
            s.tasks = next == AiShow::pending ? juce::jlimit (0, 99, (int) number (m["tasks"], 0)) : 0;
            if (word == "off" && (bool) m["ended"]) { s.tokens = -1; s.fullAt = -1; }
        }
    }
    if (const double w = number (m["window"], 0); w > 0) s.window = w;
    if (m.hasProperty ("tokens"))
    {
        const int before = s.chat();
        s.tokens = number (m["tokens"], -1);
        s.numbersAt = now;
        if (s.chat() < 90) s.fullAt = -1; else if (before >= 0 && before < 90) s.fullAt = now;
    }
    if (const double u = number (m["cache_until"], -1); u > 0)
    {
        s.cacheTotal = juce::jlimit (60.0, 86400.0, number (m["cache_total"], 3600));
        s.cacheUntil = juce::jmin (u, now + s.cacheTotal);
        s.numbersAt = now;
    }
    for (auto [key, limit] : { std::pair { "five_hours", &five }, std::pair { "seven_days", &seven } })
        if (const double p = number (m[key]["percent"], -1); p >= 0)
            *limit = { juce::jlimit (0, 100, juce::roundToInt (p)), number (m[key]["resets"], 0), now };
    return true;
}

AiShow::State AiBoard::stateNow (const Session& s, double now)
{
    const double quiet = now - s.at;
    const double most = s.state == AiShow::waiting ? forgetWaiting : s.state == AiShow::working || s.state == AiShow::compacting || s.state == AiShow::pending ? forgetWorking : forgetRest;
    return quiet > most ? AiShow::none : s.state;
}

AiLimit AiBoard::limitNow (const Limit& l, double now)
{
    if (l.percent < 0 || (l.resets > 0 && now >= l.resets)) return {};
    AiLimit out { l.percent, now - l.at > 600, {} };
    if (l.resets > 0) out.resets = juce::Time ((juce::int64) (l.resets * 1000)).formatted ("%H:%M");
    return out;
}

AiShow AiBoard::show (double now) const
{
    AiShow out;
    // Who waits for the user comes first, then news of the last seconds, then who works, then who has something running. Among equals the latest.
    auto rank = [now] (const Session& s)
    {
        const auto state = stateNow (s, now);
        if (state == AiShow::waiting) return 5;
        if (state == AiShow::working || state == AiShow::compacting) return 3;
        if (state == AiShow::pending) return 2;
        if (state == AiShow::none) return 0;
        return now - s.since < fresh ? 4 : 1;
    };
    const Session *best = nullptr, *numbers = nullptr;
    for (auto& [id, s] : sessions)
    {
        if (best == nullptr || rank (s) > rank (*best) || (rank (s) == rank (*best) && s.at > best->at)) best = &s;
        if (s.numbersAt > 0 && (numbers == nullptr || s.numbersAt > numbers->numbersAt)) numbers = &s;
        if (s.fullAt > 0 && (out.chatFullAge < 0 || now - s.fullAt < out.chatFullAge)) out.chatFullAge = now - s.fullAt;
    }
    if (best != nullptr)
    {
        out.state = stateNow (*best, now);
        out.age = juce::jmax (0.0, now - (out.state == AiShow::working ? best->asked : best->since));
        if (best->name.isNotEmpty()) out.name = best->name;
        out.project = best->project;
        if (out.state == AiShow::pending) out.tasks = best->tasks;
        if (out.state != AiShow::none) numbers = best->numbersAt > 0 ? best : nullptr;     // never the chat and cache of another one
    }
    if (numbers != nullptr)
    {
        out.chat = numbers->chat();
        out.cacheTotal = numbers->cacheTotal;
        if (numbers->cacheUntil > 0) out.cacheLeft = juce::jmax (0.0, numbers->cacheUntil - now);
    }
    out.fiveHours = limitNow (five, now);
    out.sevenDays = limitNow (seven, now);
    return out;
}
} // namespace led
