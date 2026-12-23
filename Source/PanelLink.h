// Bluetooth link to a B.K.Light ACT1033 panel, on its own thread.
#pragma once
#include "Core.h"
#include <juce_core/juce_core.h>
#include <atomic>

namespace led
{
enum class PanelStatus { off, scanning, notFound, chooseOne, busy, noBluetooth, connecting, connected, retrying,
                         notAllowed, hostBlocked };       // Mac only: refused by the user, or not declared by the DAW

class PanelLink : private juce::Thread
{
public:
    struct Device { juce::String name; std::uint64_t address = 0; int kind = 0; };

    PanelLink();
    ~PanelLink() override;

    void start() { startThread(); }
    void setEnabled (bool e) { enabled = e; notify(); }
    bool isEnabled() const { return enabled; }
    void setPreferred (std::uint64_t address) { preferred = address; }     // 0 = not chosen yet
    void setFrame (const Frame& f) { const juce::ScopedLock l (lock); frame = f; }

    PanelStatus status() const { return state; }
    std::vector<Device> devices() const { const juce::ScopedLock l (lock); return found; }
    int framesSent() const { return sent; }
    juce::String lastError() const { const juce::ScopedLock l (lock); return error; }

private:
    void run() override;
    bool stopping() const { return threadShouldExit() || ! enabled; }
    bool scan (Device&);
    void session (const Device&);
    Frame current() const { const juce::ScopedLock l (lock); return frame; }
    void setError (const juce::String& e) { const juce::ScopedLock l (lock); error = e; }

    std::atomic<bool> enabled { false };
    std::atomic<std::uint64_t> preferred { 0 };
    std::atomic<PanelStatus> state { PanelStatus::off };
    std::atomic<int> sent { 0 };
    mutable juce::CriticalSection lock;
    Frame frame;
    std::vector<Device> found;
    juce::String error;
   #if JUCE_MAC
    struct Native;
    std::unique_ptr<Native> native;
   #endif
};
} // namespace led
