#include "Printer.h"

namespace led
{
static double nowMs() { return juce::Time::getMillisecondCounterHiRes(); }

juce::String cleanProjectName (juce::String n)
{
    n = n.fromLastOccurrenceOf ("/", false, false);
    for (auto* e : { ".3mf", ".gcode" }) if (n.endsWithIgnoreCase (e)) n = n.dropLastCharacters (juce::String (e).length());
    // The slicer adds "_plate(01)_PLA_0.2_2h33m" after the project name.
    if (const int p = n.indexOfIgnoreCase ("_plate("); p > 0) n = n.substring (0, p);
    return n.replaceCharacter ('_', ' ').trim();
}

// The scale may be 0-1 or 0-100. Only 1 itself is ambiguous: the layers decide.
double printPercent (double p, int layer, int layers)
{
    if (p > 1.0) return juce::jmin (100.0, p);
    if (p <= 0.0) return 0.0;
    if (p < 1.0) return p * 100.0;
    return layers > 0 && layer * 2 > layers ? 100.0 : 1.0;
}

static PrintData::State jobState (const juce::String& s)
{
    if (s == "printing" || s == "resuming" || s == "resumed") return PrintData::printing;
    if (s == "paused" || s == "pausing") return PrintData::paused;
    if (s == "finished") return PrintData::finished;
    if (s.startsWith ("stop")) return PrintData::stopped;
    if (s == "failed") return PrintData::failed;
    return PrintData::preparing;                           // heating, levelling, feeding, checking...
}

bool parseKobra (const juce::var& m, PrintData& out)
{
    if (m["type"].toString() != "info" || ! m["data"].isObject()) return false;
    const auto d = m["data"];
    PrintData r;
    r.nozzle = juce::jlimit (0, 999, (int) d["temp"]["curr_nozzle_temp"]);
    r.bed = juce::jlimit (0, 999, (int) d["temp"]["curr_hotbed_temp"]);
    r.state = PrintData::idle;
    const bool running = d["project"].isObject();
    if (const auto j = running ? d["project"] : d["last_project"]; j.isObject())
    {
        r.project = cleanProjectName (j["filename"].toString());
        r.percent = printPercent ((double) j["progress"], (int) j["curr_layer"], (int) j["total_layers"]);
        r.left = juce::jmax (0, (int) j["remain_time"]);
        r.state = jobState (j["state"].toString());
        // An old job must never look like a running one.
        if (! running && (r.state == PrintData::printing || r.state == PrintData::paused || r.state == PrintData::preparing)) r.state = PrintData::idle;
    }
    else if (d["state"].toString() == "busy") r.state = PrintData::preparing;
    out = r;
    return true;
}

//==============================================================================
juce::String PrinterService::cleanAddress (const juce::String& s)
{
    auto a = s.trim();
    if (a.contains ("://")) a = a.fromFirstOccurrenceOf ("://", false, false);
    return a.upToFirstOccurrenceOf ("/", false, false).upToFirstOccurrenceOf (":", false, false).trim()
            .retainCharacters ("0123456789.-_abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ").substring (0, 60);
}

void PrinterService::setAddress (const juce::String& a)
{
    {
        const juce::ScopedLock l (lock);
        address = cleanAddress (a);
        data = {};
        heard = -1e12;
        since = nowMs();
        state = address.isEmpty() ? Status::noAddress : Status::loading;
        changed = true;
    }
    notify();
}

bool PrinterService::active() const { return nowMs() - wantedAt < 20000; }   // a quick look at another view does not hang up

void PrinterService::setWanted (bool on)
{
    if (! on || state == Status::noAddress) return;
    wantedAt = nowMs();
    if (! isThreadRunning()) startThread (juce::Thread::Priority::low);
}

int PrinterService::secondsOld() const
{
    const juce::ScopedLock l (lock);
    return juce::jlimit (0, 999, (int) ((nowMs() - heard) / 1000));
}

PrintShow PrinterService::latest() const
{
    const juce::ScopedLock l (lock);
    PrintShow s;
    const double now = nowMs();
    if (now - heard < 90000) static_cast<PrintData&> (s) = data;   // a short interruption does not show; old news is no news
    s.age = juce::jmax (0.0, now - since) / 1000;
    return s;
}

void PrinterService::run()
{
    int pause = 0;
    while (! threadShouldExit())
    {
        juce::String host;
        {
            const juce::ScopedLock l (lock);
            if (changed.exchange (false)) pause = 0;
            host = address;
        }
        if (host.isEmpty() || ! active()) { wait (500); continue; }
        bool any = false;
        const auto stop = [this] { return threadShouldExit() || changed || ! active(); };
        const auto why = readKobra (host, stop, [this, &any] (const PrintData& d)
        {
            const juce::ScopedLock l (lock);
            if (changed) return;
            any = true;
            heard = nowMs();
            if (d.state != data.state) since = heard;
            data = d;
            state = Status::ready;
        });
        {
            const juce::ScopedLock l (lock);
            if (! changed) state = stop() ? Status::loading : why;
        }
        pause = any ? 5000 : juce::jmin (60000, pause + 10000);   // a printer that is off is not hammered
        for (int t = 0; t < pause && ! stop(); t += 250) wait (250);
    }
}
} // namespace led
