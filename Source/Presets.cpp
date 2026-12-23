#include "Presets.h"
#include <cmath>

namespace led
{
void Animation::draw (Frame& f, int x0, int w, double beatsNow, double secondsNow) const
{
    if (frames.empty()) return;
    const double at = (beats ? beatsNow : secondsNow) / juce::jmax (0.1, length);
    const auto& p = frames[(size_t) juce::jlimit (0, (int) frames.size() - 1, (int) ((at - std::floor (at)) * (double) frames.size()))];
    const int skip = (W - w) / 2;                          // half a panel shows the middle
    for (int y = 0; y < H; ++y) for (int x = 0; x < w; ++x) f.set (x0 + x, y, p.get (x + skip, y));
}

const Animation& heart()
{
    static const Animation a = []
    {
        const char* const big[] { "..###...###..", ".#####.#####.", "#############", "#############", "#############", ".###########.", "..#########..", "...#######...", "....#####....", ".....###.....", "......#......" };
        const char* const small[] { ".##.##.", "#######", "#######", ".#####.", "..###..", "...#..." };
        auto put = [] (Frame& f, int x, int y, auto& rows, Rgb c) { for (auto* r : rows) { for (int i = 0; r[i] != 0; ++i) if (r[i] == '#') f.set (x + i, y, c); ++y; } };
        Frame wide, tight;
        put (wide, 26, 2, big, { 255, 0, 60 });
        put (tight, 29, 5, small, { 255, 0, 60 });
        for (int x : { 6, 51 }) { put (wide, x, 5, small, { 255, 0, 160 }); for (int y = 6; y < 9; ++y) tight.hline (x + 2, y, 3, { 255, 0, 160 }); }
        return Animation { { wide, tight }, 1, true };
    }();
    return a;
}

std::optional<Animation> parseAnimation (const juce::var& v, juce::String& error)
{
    auto fail = [&error] (const juce::String& why) { error = why; return std::nullopt; };
    const auto* colours = v["palette"].getDynamicObject();
    const auto* frames = v["frames"].getArray();
    if (colours == nullptr || frames == nullptr) return fail ("palette and frames are needed");
    if (frames->isEmpty() || frames->size() > Animation::mostFrames) return fail ("1 to 64 frames");
    std::array<Rgb, 128> palette {};
    for (auto& c : colours->getProperties())
    {
        const auto key = c.name.toString();
        const auto hex = c.value.toString().trimCharactersAtStart ("#");
        if (key.length() != 1 || key[0] >= 128 || hex.length() != 6 || ! hex.containsOnly ("0123456789abcdefABCDEF")) return fail ("palette: one letter and a colour like #ff0000");
        const int rgb = hex.getHexValue32();
        palette[(size_t) key[0]] = { (std::uint8_t) (rgb >> 16), (std::uint8_t) (rgb >> 8), (std::uint8_t) rgb };
    }
    Animation a;
    for (auto& one : *frames)
    {
        const auto* rows = one.getArray();
        if (rows == nullptr || rows->size() != H) return fail ("every frame needs 16 rows");
        Frame f;
        for (int y = 0; y < H; ++y)
        {
            const auto row = rows->getReference (y).toString();
            if (row.length() != W) return fail ("every row needs 64 letters: frame " + juce::String ((int) a.frames.size() + 1) + ", row " + juce::String (y + 1) + " has " + juce::String (row.length()));
            auto t = row.getCharPointer();
            for (int x = 0; x < W; ++x) { const auto c = t.getAndAdvance(); if (c < 128) f.set (x, y, palette[(size_t) c]); }
        }
        a.frames.push_back (f);
    }
    a.beats = ! v.hasProperty ("seconds");
    a.length = a.beats ? (v.hasProperty ("beats") ? (double) v["beats"] : 4.0) : (double) v["seconds"];
    if (! (a.length >= 0.25 && a.length <= 600)) return fail ("beats or seconds: 0.25 to 600");
    return a;
}

//==============================================================================
void PresetStore::load()
{
    presets.clear();
    const auto json = juce::JSON::parse (file);
    if (const auto* all = json.getArray())
        for (auto& v : *all)
        {
            Preset p { v["name"].toString(), (bool) v["ai"], v["look"] };
            if (p.name.isNotEmpty() && p.look.getDynamicObject() != nullptr && find (p.name) == nullptr) presets.push_back (std::move (p));
        }
}

const std::vector<Preset>& PresetStore::builtIn()
{
    static const std::vector<Preset> all = []
    {
        std::vector<Preset> v;
        for (auto [name, look] : std::initializer_list<std::pair<const char*, const char*>> {
                 { "Mix check",       R"({"view":"Balance","right_view":"Correlator","split":true})" },
                 { "Loudness",        R"({"view":"LUFS","right_view":"Meter L/R","split":true})" },
                 { "Analog",          R"({"view":"VU Meter"})" },
                 { "Violet spectrum", R"({"view":"Spectrum","colours":"Violet"})" },
                 { "Studio time",     R"({"view":"Clock","right_view":"Timer","split":true})" },
                 { "DJ set",          R"({"view":"Console"})" },
                 { "Party",           R"({"view":"Crowd"})" },
                 { "Heartbeat",       R"({"view":"Animation"})" } })
            v.push_back ({ name, false, juce::JSON::parse (look) });
        return v;
    }();
    return all;
}

const Preset* PresetStore::own (const juce::String& name) const
{
    for (auto& p : presets) if (p.name.equalsIgnoreCase (name.trim())) return &p;
    return nullptr;
}

const Preset* PresetStore::find (const juce::String& name) const
{
    for (auto& p : builtIn()) if (p.name.equalsIgnoreCase (name.trim())) return &p;
    return own (name);
}

juce::String PresetStore::freeName (const juce::String& wanted) const
{
    const auto base = wanted.trim().substring (0, 40);
    if (find (base) == nullptr) return base;
    for (int i = 2;; ++i) if (const auto n = base + " " + juce::String (i); find (n) == nullptr) return n;
}

juce::String PresetStore::saveMine (const juce::String& wanted, const juce::var& look)
{
    load();                                                // another Studio LED may have saved
    auto name = wanted.trim().substring (0, 40);
    if (name.isEmpty()) return {};
    if (own (name) == nullptr) name = freeName (name);     // a changed built-in preset becomes a copy
    std::erase_if (presets, [&] (auto& p) { return p.name.equalsIgnoreCase (name); });
    presets.push_back ({ name, false, look });
    return write() ? name : juce::String();
}

juce::String PresetStore::saveAi (const juce::String& wanted, const juce::var& look, juce::String& error)
{
    load();
    auto name = wanted.trim().substring (0, 40);
    if (name.isEmpty()) { error = "a name is needed"; return {}; }
    const auto* old = find (name);
    if (old != nullptr && old->ai) name = old->name;       // its own: change it
    else
    {
        if (std::count_if (presets.begin(), presets.end(), [] (auto& p) { return p.ai; }) >= mostByAi) { error = "100 AI presets already: the user can delete some in the window"; return {}; }
        name = freeName (name);                            // the user's: a copy beside it
    }
    std::erase_if (presets, [&] (auto& p) { return p.name == name; });
    presets.push_back ({ name, true, look });
    if (! write()) { error = "could not write the presets file"; return {}; }
    return name;
}

std::vector<Preset> PresetStore::take (const std::function<bool (const Preset&)>& which)
{
    load();
    std::vector<Preset> gone;
    for (auto& p : presets) if (which (p)) gone.push_back (p);
    std::erase_if (presets, which);
    write();
    return gone;
}
std::vector<Preset> PresetStore::remove (const juce::String& name) { return take ([&] (auto& p) { return p.name.equalsIgnoreCase (name); }); }
std::vector<Preset> PresetStore::removeAi() { return take ([] (auto& p) { return p.ai; }); }

void PresetStore::restore (const std::vector<Preset>& gone)
{
    load();
    for (auto& p : gone) presets.push_back ({ freeName (p.name), p.ai, p.look });
    write();
}

bool PresetStore::write() const
{
    juce::Array<juce::var> all;
    for (auto& p : presets)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("name", p.name);
        o->setProperty ("ai", p.ai);
        o->setProperty ("look", p.look);
        all.add (juce::var (o));
    }
    file.getParentDirectory().createDirectory();
    return file.replaceWithText (juce::JSON::toString (juce::var (all), true));
}
} // namespace led
