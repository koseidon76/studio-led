// What Claude and other AI programs are doing. They tell us through Tools/McpBridge.cpp; nothing here looks at other programs.
#pragma once
#include <juce_core/juce_core.h>
#include <map>

namespace led
{
struct AiLimit { int percent = -1; bool old = false; juce::String resets; };   // -1 = not known

struct AiShow                                              // one picture of the moment, for the views
{
    enum State { none, working, waiting, done, limit, error, compacting,
                 pending } state = none;               // pending: has answered, but something of it still runs
    double age = 0;                                        // seconds in this state; for "working" since the question
    juce::String name { "AI" }, project;                   // ready for the panel: A to Z, digits and spaces
    int chat = -1;                                         // percent, -1 = not known
    double cacheLeft = -1, cacheTotal = 3600;              // seconds, -1 = not known
    AiLimit fiveHours, sevenDays;
    double chatFullAge = -1;                               // seconds since the chat went above 90 percent
    int tasks = 0;                                         // still running while "pending", 0 = not known
    juce::String turnText { "YOUR TURN" }, doneText { "DONE" }, limitText { "LIMIT" }, errorText { "ERROR" }, compactText { "SUMMARY" }, fullText { "CHAT FULL" }, pendingText { "PENDING" }, taskText { "TASK" }, tasksText { "TASKS" };
};

// Times are seconds since 1970. Not thread safe: the owner locks.
class AiBoard
{
public:
    static constexpr double forgetWorking = 30 * 60, forgetWaiting = 2 * 3600, forgetRest = 10 * 60, fresh = 8;

    bool tell (const juce::var& message, double now);      // false = not understood
    AiShow show (double now) const;
    static juce::String forPanel (const juce::String&);

private:
    struct Session
    {
        AiShow::State state = AiShow::none;
        int tasks = 0;
        double at = 0, since = 0, asked = 0, told = 0;     // last news, state began, question asked, time stamp of the sender
        juce::String name, project;
        double tokens = -1, window = 0, cacheUntil = -1, cacheTotal = 3600, fullAt = -1, numbersAt = 0;
        int chat() const { return tokens < 0 || window <= 0 ? -1 : juce::jlimit (0, 100, juce::roundToInt (tokens / window * 100)); }
    };
    struct Limit { int percent = -1; double resets = 0, at = 0; };
    static AiShow::State stateNow (const Session&, double now);
    static AiLimit limitNow (const Limit&, double now);
    std::map<juce::String, Session> sessions;
    Limit five, seven;
};
} // namespace led
