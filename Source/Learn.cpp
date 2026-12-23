#ifdef _WIN32
 #include <windows.h>
 #include <objbase.h>
#endif
#include "Learn.h"
#include <algorithm>
#include <cmath>

namespace led
{
std::optional<Profile> trackProfile (const std::vector<Bands>& blocks)
{
    if (blocks.size() < 5) return {};
    std::vector<double> lows;
    for (auto& b : blocks) lows.push_back (b[0]);
    std::sort (lows.begin(), lows.end());
    const double enough = lows[lows.size() * 3 / 4] * 0.25;                 // within 6 dB of the full parts

    auto decibels = [] (Bands b) { for (auto& v : b) v = 10 * std::log10 (v + 1e-14); return b; };
    Bands sum {}, part {};
    std::vector<Bands> parts;                                               // four seconds each, like the Balance view
    int inPart = 0;
    for (auto& b : blocks)
    {
        if (b[0] < enough) continue;
        for (size_t i = 0; i < 4; ++i) { sum[i] += b[i]; part[i] += b[i]; }
        if (++inPart == 4) { parts.push_back (decibels (part)); part = {}; inPart = 0; }
    }
    Profile p;
    p.level = decibels (sum);
    Genre own { {}, {}, {} };
    for (size_t i = 0; i < 4; ++i) own.target[i] = (float) p.level[i];
    for (auto& x : parts)
    {
        const auto d = balanceDeviation (x, own);
        for (size_t i = 0; i < 4; ++i) p.spread[i] += d[i] * d[i] / (double) parts.size();
    }
    for (auto& v : p.spread) v = std::sqrt (v);
    return p;
}

Genre makeTarget (const std::vector<Profile>& tracks)
{
    Genre g { {}, {}, { 1.5f, 1.5f, 1.5f, 1.5f } };
    if (tracks.empty()) return g;
    const double n = (double) tracks.size();
    Bands mean {}, spread {};
    for (auto& t : tracks)
    {
        const double level = (t.level[0] + t.level[1] + t.level[2] + t.level[3]) / 4;   // loudness does not count
        for (size_t i = 0; i < 4; ++i) mean[i] += (t.level[i] - level) / n;
    }
    for (size_t i = 0; i < 4; ++i) g.target[i] = (float) (mean[i] - mean[0]);
    for (auto& t : tracks)
    {
        const auto d = balanceDeviation (t.level, g);
        for (size_t i = 0; i < 4; ++i)
            spread[i] += tracks.size() < 3 ? t.spread[i] * t.spread[i] / n : d[i] * d[i] / (n - 1);
    }
    for (size_t i = 0; i < 4; ++i) g.tolerance[i] = (float) juce::jlimit (1.0, 3.0, 1.3 * std::sqrt (spread[i]));
    return g;
}

//==============================================================================
juce::Array<juce::File> FileLearner::audioFiles (const juce::StringArray& paths)
{
    const juce::String types ("*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.m4a;*.wma");
    juce::Array<juce::File> out;
    for (auto& p : paths)
    {
        const juce::File f (p);
        if (f.isDirectory()) out.addArray (f.findChildFiles (juce::File::findFiles, true, types));
        else if (juce::WildcardFileFilter (types, {}, {}).isFileSuitable (f)) out.add (f);
    }
    if (out.size() > 200) out.removeRange (200, out.size());
    return out;
}

std::optional<Profile> FileLearner::analyse (const juce::File& f, const std::function<bool()>& stop)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
    if (r == nullptr || r->sampleRate < 8000 || r->numChannels < 1) return {};
    Analyzer a;
    a.prepare (r->sampleRate);
    juce::AudioBuffer<float> b (2, 65536);
    for (juce::int64 at = 0; at < r->lengthInSamples; at += b.getNumSamples())
    {
        if (stop()) return {};
        const int n = (int) juce::jmin ((juce::int64) b.getNumSamples(), r->lengthInSamples - at);
        r->read (&b, 0, n, at, true, true);
        a.process (b.getReadPointer (0), b.getReadPointer (r->numChannels > 1 ? 1 : 0), n);
    }
    return trackProfile (a.takeBlocks());
}

void FileLearner::start (const juce::Array<juce::File>& f)
{
    cancel();
    files = f;
    count = f.size();
    finished = 0;
    { const juce::ScopedLock l (lock); profiles.clear(); }
    startThread (juce::Thread::Priority::low);
}

void FileLearner::run()
{
   #if JUCE_WINDOWS
    const auto com = CoInitializeEx (nullptr, COINIT_MULTITHREADED);        // Windows decodes MP3 and M4A
   #endif
    for (auto& f : files)
    {
        if (threadShouldExit()) break;
        if (const auto p = analyse (f, [this] { return threadShouldExit(); }))
        {
            const juce::ScopedLock l (lock);
            profiles.push_back (*p);
        }
        ++finished;
    }
   #if JUCE_WINDOWS
    if (SUCCEEDED (com)) CoUninitialize();
   #endif
}

//==============================================================================
static juce::var numbers (const double* v, int n)
{
    juce::Array<juce::var> a;
    for (int i = 0; i < n; ++i) a.add (juce::roundToInt (v[i] * 100) / 100.0);
    return a;
}

void TargetStore::load()
{
    targets.clear();
    const auto json = juce::JSON::parse (file);
    auto* list = json.getArray();
    if (list == nullptr) return;
    for (auto& v : *list)
    {
        Saved s;
        s.genre.name = v["name"].toString();
        auto *t = v["target"].getArray(), *w = v["width"].getArray();
        if (s.genre.name.isEmpty() || t == nullptr || w == nullptr || t->size() != 4 || w->size() != 4) continue;
        for (int i = 0; i < 4; ++i)
        {
            s.genre.target[(size_t) i] = juce::jlimit (-60.0f, 60.0f, (float) t->getReference (i));
            s.genre.tolerance[(size_t) i] = juce::jlimit (0.5f, 6.0f, (float) w->getReference (i));
        }
        if (auto* tracks = v["tracks"].getArray())
            for (auto& x : *tracks)
                if (auto* q = x.getArray(); q != nullptr && q->size() == 8)
                {
                    Profile p;
                    for (int i = 0; i < 4; ++i) { p.level[(size_t) i] = (double) q->getReference (i); p.spread[(size_t) i] = (double) q->getReference (i + 4); }
                    s.tracks.push_back (p);
                }
        targets.push_back (std::move (s));
    }
}

const Saved* TargetStore::find (const juce::String& name) const
{
    for (auto& t : targets) if (t.genre.name.equalsIgnoreCase (name)) return &t;
    return nullptr;
}

void TargetStore::save (const juce::String& name, std::vector<Profile> tracks, bool addToOld)
{
    load();
    if (const auto* old = find (name); old != nullptr && addToOld) tracks.insert (tracks.begin(), old->tracks.begin(), old->tracks.end());
    if (tracks.size() > 500) tracks.erase (tracks.begin(), tracks.end() - 500);
    std::erase_if (targets, [&] (auto& t) { return t.genre.name.equalsIgnoreCase (name); });
    Saved s { makeTarget (tracks), std::move (tracks) };
    s.genre.name = name;
    targets.push_back (std::move (s));
    write();
}

void TargetStore::remove (const juce::String& name)
{
    load();
    std::erase_if (targets, [&] (auto& t) { return t.genre.name.equalsIgnoreCase (name); });
    write();
}

void TargetStore::write() const
{
    juce::Array<juce::var> list;
    for (auto& s : targets)
    {
        auto* o = new juce::DynamicObject();
        double t[4], w[4];
        for (size_t i = 0; i < 4; ++i) { t[i] = s.genre.target[i]; w[i] = s.genre.tolerance[i]; }
        juce::Array<juce::var> tracks;
        for (auto& p : s.tracks)
        {
            double x[8];
            for (size_t i = 0; i < 4; ++i) { x[i] = p.level[i]; x[i + 4] = p.spread[i]; }
            tracks.add (numbers (x, 8));
        }
        o->setProperty ("name", s.genre.name);
        o->setProperty ("target", numbers (t, 4));
        o->setProperty ("width", numbers (w, 4));
        o->setProperty ("tracks", tracks);
        list.add (juce::var (o));
    }
    file.getParentDirectory().createDirectory();
    file.replaceWithText (juce::JSON::toString (juce::var (list)));
}
} // namespace led
