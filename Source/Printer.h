// What a 3D printer is doing. READ ONLY: the app asks how the print is going and can send nothing else.
#pragma once
#include <juce_core/juce_core.h>
#include <atomic>
#include <functional>

namespace led
{
struct PrintData
{
    enum State { offline, idle, preparing, printing, paused, finished, stopped, failed } state = offline;
    juce::String project;
    double percent = 0;
    int left = 0;                                          // minutes
    int nozzle = 0, bed = 0;                               // degrees now
};

struct PrintShow : PrintData                               // one picture of the moment, for the view
{
    double age = 0;                                        // seconds in this state
    juce::String nameText { "PRINTER" }, readyText { "READY" }, prepareText { "PREPARING" }, pausedText { "PAUSED" }, doneText { "DONE" }, stoppedText { "STOPPED" }, errorText { "ERROR" };
};

juce::String cleanProjectName (juce::String fileName);
double printPercent (double progress, int layer, int layers);
bool parseKobra (const juce::var& message, PrintData& out);   // false = not about the print

// Asks the printer at the address typed by the user, only while the view is on the panel.
class PrinterService : private juce::Thread
{
public:
    enum class Status { noAddress, loading, ready, notFound, lanOff, refused, lost };
    PrinterService() : juce::Thread ("Studio LED printer") {}
    ~PrinterService() override { stopThread (15000); }
    static juce::String cleanAddress (const juce::String&);
    void setAddress (const juce::String&);
    void setWanted (bool);                                 // call it often
    Status status() const { return state; }
    int secondsOld() const;                                // since the last data
    PrintShow latest() const;

private:
    void run() override;
    bool active() const;
    juce::CriticalSection lock;
    juce::String address;
    PrintData data;
    double since = 0, heard = -1e12;
    std::atomic<bool> changed { false };
    std::atomic<double> wantedAt { -1e12 };
    std::atomic<Status> state { Status::noAddress };
};

// One conversation with an Anycubic Kobra in LAN mode. Returns why it ended.
PrinterService::Status readKobra (const juce::String& host, const std::function<bool()>& stop, const std::function<void (const PrintData&)>& got);
} // namespace led
