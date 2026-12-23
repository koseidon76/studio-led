// A small door for AI programs: one JSON line in, one JSON line out, only from this PC. See Tools/McpBridge.cpp.
#pragma once
#include <juce_events/juce_events.h>
#include <functional>

namespace led
{
class AiLink : private juce::Thread
{
public:
    static constexpr int firstPort = 47981, ports = 16;
    using Handler = std::function<juce::var (const juce::var&)>;
    explicit AiLink (Handler h) : juce::Thread ("Studio LED AI"), handler (std::move (h)) {}   // called on the message thread
    ~AiLink() override { stop(); }
    void start() { if (! isThreadRunning()) startThread(); }
    void stop() { stopThread (3000); port = 0; }
    int openPort() const { return port; }                  // 0 = closed
private:
    void run() override;
    void talk (juce::StreamingSocket&);
    Handler handler;
    std::atomic<int> port { 0 };
};
} // namespace led
