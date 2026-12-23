// Looks (what a preset keeps) and everything an AI may do. Message thread only.
#include "Processor.h"

namespace led
{
namespace
{
struct Setting { const char *key, *id; };
// Brightness, connection, city and the other habits of this PC are not part of a look.
constexpr Setting settings[] {
    { "view", "viewA" }, { "right_view", "viewB" }, { "split", "split" }, { "colours", "tint" }, { "motion_speed", "motion" },
    { "balance_speed", "speed" }, { "spectrum_gain", "gain" }, { "text_colour", "textColour" }, { "text_motion", "textMove" }, { "text_speed", "textSpeed" },
    { "upside_down", "turned" }, { "lufs_over", "lufs" }, { "sign", "sign" }, { "vu_zero", "vuZero" }, { "forecast", "forecast" } };

juce::var object (std::initializer_list<std::pair<const char*, juce::var>> items)
{
    auto* o = new juce::DynamicObject();
    for (auto& i : items) o->setProperty (i.first, i.second);
    return o;
}
juce::var good (const juce::var& result) { return object ({ { "ok", true }, { "result", result } }); }
juce::var bad (const juce::String& why) { return object ({ { "ok", false }, { "error", why } }); }

juce::var numbers (const std::array<float, 4>& a) { juce::Array<juce::var> v; for (auto x : a) v.add (x); return v; }
bool readNumbers (const juce::var& v, std::array<float, 4>& out, float low, float high)
{
    const auto* a = v.getArray();
    if (a == nullptr || a->size() != 4) return false;
    for (int i = 0; i < 4; ++i)
    {
        const auto& x = a->getReference (i);
        if (! (x.isDouble() || x.isInt() || x.isInt64()) || ! ((double) x >= low && (double) x <= high)) return false;
        out[(size_t) i] = (float) (double) x;
    }
    return true;
}
bool isNumber (const juce::var& v) { return v.isInt() || v.isInt64() || (v.isDouble() && std::isfinite ((double) v)); }

const char* const guide =
    "Studio LED shows music on a panel of 64 x 16 LEDs. You control the panel only, never the sound.\n"
    "- info: what is on the panel now, and every setting with its possible values.\n"
    "- set: change any of those settings. right_view turns the split on; split false turns it off. Hologram always takes the whole panel.\n"
    "- see_panel: a picture of the panel. Look at it after a change.\n"
    "- Presets: list_presets, get_preset, recall_preset, save_preset (saves what is on now). You may start from any preset, also the user's: recall it, "
    "change it with set, then save it. If the name belongs to the user or to Studio LED your preset gets a number; use the name in the reply from then on. "
    "Saving again under a name of yours replaces it. You cannot delete anything: the user does that in the window.\n"
    "- draw_animation: your own pictures in a loop, following the beat or in seconds. It is shown and saved as a preset that plays without you.\n"
    "- create_target: a Balance target for a genre, shown and saved as a preset.\n"
    "- timer: start, pause or reset the timer or the countdown.\n"
    "Drawing for real LEDs: dark colours look off, so use strong full colours (at least one channel above 150) on black. Big simple shapes, no thin detail, "
    "no small faces. 2 to 8 frames are often enough. Movement in steps of one or two LEDs looks smooth. A split shows the middle 32 columns.\n"
    "To protect the panel and the eyes Studio LED limits the total light, rests pictures that never change and allows three full flashes a second at most. "
    "Brightness can only go below what the user has chosen.";
}

//==============================================================================
void Processor::setAnimation (const juce::var& v)
{
    juce::String error;
    std::shared_ptr<const Animation> next;
    if (auto a = parseAnimation (v, error)) next = std::make_shared<const Animation> (std::move (*a));
    if (next) params.state.setProperty ("animation", juce::JSON::toString (v, true), nullptr);
    else params.state.removeProperty ("animation", nullptr);
    const juce::ScopedLock l (showLock);
    animation = std::move (next);
}

juce::var Processor::currentLook() const
{
    auto* o = new juce::DynamicObject();
    for (auto& s : settings)
    {
        auto* q = params.getParameter (s.id);
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (q))    o->setProperty (s.key, c->getCurrentChoiceName());
        else if (auto* b = dynamic_cast<juce::AudioParameterBool*> (q)) o->setProperty (s.key, b->get());
        else                                                            o->setProperty (s.key, juce::roundToInt (value (s.id)));
    }
    o->setProperty ("text", text());
    o->setProperty ("target", targetName());
    if (params.state.hasProperty ("targetData"))
    {
        const juce::ScopedLock l (showLock);
        o->setProperty ("target_levels", numbers (target.target));
        o->setProperty ("target_widths", numbers (target.tolerance));
    }
    const auto drawn = params.state.getProperty ("animation").toString();
    const bool animated = (int) value ("viewA") == (int) View::animation || (value ("split") > 0.5f && (int) value ("viewB") == (int) View::animation);
    if (animated && drawn.isNotEmpty()) o->setProperty ("animation", juce::JSON::parse (drawn));
    return o;
}

bool Processor::applyLook (const juce::var& look, bool strict, juce::String& error)
{
    const auto* o = look.getDynamicObject();
    if (o == nullptr) { error = "settings are needed"; return false; }
    std::vector<std::pair<juce::RangedAudioParameter*, float>> changes;    // first check everything, then change everything
    auto complain = [&] (const juce::String& why) { if (error.isEmpty()) error = why; };
    for (auto& item : o->getProperties())
    {
        const auto key = item.name.toString();
        const auto& v = item.value;
        const auto* s = std::find_if (std::begin (settings), std::end (settings), [&] (auto& x) { return key == x.key; });
        if (s == std::end (settings))
        {
            if (! juce::StringArray { "text", "target", "target_levels", "target_widths", "animation" }.contains (key)) complain ("unknown setting: " + key);
            continue;
        }
        auto* q = params.getParameter (s->id);
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (q))
        {
            const int i = c->choices.indexOf (v.toString().trim(), true);
            if (i < 0) complain (key + " must be one of: " + c->choices.joinIntoString (", ")); else changes.emplace_back (q, q->convertTo0to1 ((float) i));
        }
        else if (dynamic_cast<juce::AudioParameterBool*> (q) != nullptr)
        {
            if (! v.isBool()) complain (key + " must be true or false"); else changes.emplace_back (q, (bool) v ? 1.0f : 0.0f);
        }
        else if (! isNumber (v)) complain (key + " must be a number");
        else
        {
            const auto r = q->getNormalisableRange();
            changes.emplace_back (q, q->convertTo0to1 (juce::jlimit (r.start, r.end, (float) (double) v)));
        }
    }
    std::array<float, 4> levels {}, widths { 1.5f, 1.5f, 1.5f, 1.5f };
    const auto name = look["target"].toString().trim().substring (0, 40);
    const bool own = look.hasProperty ("target_levels");
    if (own && (! readNumbers (look["target_levels"], levels, -60, 30) || (look.hasProperty ("target_widths") && ! readNumbers (look["target_widths"], widths, 0.5f, 6)))) complain ("target_levels: four numbers from -60 to 30; target_widths: four from 0.5 to 6");
    const bool known = store.find (name) != nullptr || std::any_of (genres().begin(), genres().end(), [&] (auto& g) { return g.name.equalsIgnoreCase (name); }) || name.equalsIgnoreCase (targetName());
    if (name.isNotEmpty() && ! own && ! known) complain ("unknown target: " + name);
    juce::String why;
    const bool draws = look.hasProperty ("animation");
    const bool drawn = draws && parseAnimation (look["animation"], why).has_value();
    if (draws && ! drawn) complain ("animation: " + why);
    if (strict && error.isNotEmpty()) return false;

    for (auto& [q, v] : changes) if (! juce::approximatelyEqual (q->getValue(), v)) { q->beginChangeGesture(); q->setValueNotifyingHost (v); q->endChangeGesture(); }
    if (look.hasProperty ("text")) setText (look["text"].toString().substring (0, 200));
    if (name.isNotEmpty() && (own || known))
    {
        if (own && store.find (name) == nullptr) embedTarget ({ name, levels, widths });
        else if (! name.equalsIgnoreCase (targetName())) params.state.removeProperty ("targetData", nullptr);
        setTarget (name);
    }
    if (drawn) setAnimation (look["animation"]);
    return true;
}

void Processor::recall (const Preset& p)
{
    auto* o = new juce::DynamicObject();                   // these three always start clean
    o->setProperty ("split", false);
    o->setProperty ("colours", "Original");
    o->setProperty ("motion_speed", "Normal");
    const juce::var look (o);
    if (const auto* items = p.look.getDynamicObject()) for (auto& i : items->getProperties()) o->setProperty (i.name, i.value);
    if (! look.hasProperty ("animation") && look["view"].toString() == "Animation") setAnimation ({});
    juce::String ignored;
    applyLook (look, false, ignored);
}

void Processor::allowAi (bool on)
{
    ownSettings->reload();
    ownSettings->setValue ("ai", on);
    ownSettings->saveIfNeeded();
    if (on) ai.start(); else ai.stop();
}

//==============================================================================
juce::var Processor::remote (const juce::var& request)
{
    const auto cmd = request["cmd"].toString();
    juce::String error;
    const juce::StringArray ownKeys { "cmd", "brightness", "city", "countdown" };

    if (cmd == "ping")     return good (object ({ { "connected", panel.status() == PanelStatus::connected }, { "app", app } }));
    if (cmd == "ai_state")                                 // news from Claude Code and others, see Tools/ClaudeNews.h
    {
        const juce::ScopedLock l (showLock);
        return board.tell (request, (double) juce::Time::currentTimeMillis() / 1000) ? good ("done") : bad ("session and a known state are needed");
    }
    if (cmd == "describe") return good (guide);
    if (cmd == "info")
    {
        auto now = currentLook();
        if (now.hasProperty ("animation")) now.getDynamicObject()->setProperty ("animation", "drawn, see get_preset");
        auto* values = new juce::DynamicObject();
        for (auto& s : settings)
        {
            auto* q = params.getParameter (s.id);
            if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (q)) values->setProperty (s.key, c->choices.joinIntoString (", "));
            else if (dynamic_cast<juce::AudioParameterBool*> (q) != nullptr) values->setProperty (s.key, "true, false");
            else { const auto r = q->getNormalisableRange(); values->setProperty (s.key, juce::String (r.start) + " to " + juce::String (r.end)); }
        }
        juce::StringArray targets;
        for (auto& g : genres()) targets.add (g.name);
        for (auto& t : store.list()) targets.addIfNotAlreadyThere (t.genre.name, true);
        values->setProperty ("target", targets.joinIntoString (", "));
        values->setProperty ("text", "up to 200 letters, for the Text view");
        const int most = juce::roundToInt (value ("bright"));
        values->setProperty ("brightness", "5 to " + juce::String (most) + ", the user's own limit");
        values->setProperty ("countdown", "minutes like 25, or a time like 21:30");
        values->setProperty ("city", "for the Weather view, only when the user names one");
        return good (object ({ { "running_in", app ? (onMac ? "Mac app" : "Windows app") : "DAW" }, { "panel", panel.status() == PanelStatus::connected ? "connected" : "not connected" }, { "hears_music", hearsAudio() },
                               { "brightness", juce::jmin (most, (int) aiBright) }, { "now", now }, { "possible_values", juce::var (values) } }));
    }
    if (cmd == "see_panel")
    {
        const auto f = picture();
        constexpr int cell = 10;
        juce::Image image (juce::Image::RGB, W * cell, H * cell, true, juce::SoftwareImageType());
        {
            juce::Graphics g (image);
            g.fillAll (juce::Colours::black);
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x)
            {
                const auto c = f.get (x, y);
                g.setColour (c == Rgb {} ? juce::Colour (0xff181818) : juce::Colour (c.r, c.g, c.b));
                g.fillRect (x * cell, y * cell, cell - 1, cell - 1);
            }
        }
        juce::MemoryOutputStream png;
        juce::PNGImageFormat().writeImageToStream (image, png);
        return good (object ({ { "png", juce::Base64::toBase64 (png.getData(), png.getDataSize()) } }));
    }
    if (cmd == "set")
    {
        auto* look = new juce::DynamicObject();
        const juce::var v (look);
        for (auto& i : request.getDynamicObject()->getProperties()) if (! ownKeys.contains (i.name.toString())) look->setProperty (i.name, i.value);
        if (look->hasProperty ("right_view") && ! look->hasProperty ("split")) look->setProperty ("split", true);
        if (request.hasProperty ("brightness") && ! isNumber (request["brightness"])) return bad ("brightness must be a number");
        if (! applyLook (v, true, error)) return bad (error);
        if (request.hasProperty ("brightness")) aiBright = juce::jlimit (5, 100, juce::roundToInt ((double) request["brightness"]));
        if (request.hasProperty ("countdown")) setCountdownText (request["countdown"].toString().substring (0, 8));
        if (request.hasProperty ("city")) setCity (request["city"].toString().substring (0, 60));
        return good (request.hasProperty ("brightness") ? "done, brightness " + juce::String (juce::jmin ((int) aiBright, juce::roundToInt (value ("bright")))) : juce::String ("done"));
    }
    if (cmd == "timer")
    {
        const auto which = request["which"].toString(), action = request["action"].toString();
        const bool down = which == "countdown";
        if ((! down && which != "timer") || ! juce::StringArray { "start", "pause", "reset" }.contains (action)) return bad ("which: timer or countdown; action: start, pause or reset");
        if (action == "reset") { if (down) countdownReset(); else timerReset(); }
        else if ((down ? countdownRuns() : timerRuns()) != (action == "start"))
        {
            if (! down) timerStartPause();
            else if (! countdownStartPause()) return bad ("set countdown first: minutes like 25, or a time like 21:30");
        }
        return good ("done");
    }

    presets.load();
    if (cmd == "list_presets")
    {
        juce::Array<juce::var> all;
        for (auto& p : PresetStore::builtIn()) all.add (object ({ { "name", p.name }, { "by", "Studio LED" } }));
        for (auto& p : presets.list()) all.add (object ({ { "name", p.name }, { "by", p.ai ? "AI" : "user" } }));
        return good (all);
    }
    if (cmd == "get_preset" || cmd == "recall_preset")
    {
        const auto* p = presets.find (request["name"].toString());
        if (p == nullptr) return bad ("no preset with this name, see list_presets");
        if (cmd == "get_preset") return good (p->look);
        recall (*p);
        return good ("done");
    }
    auto save = [&] (const juce::String& name) -> juce::var
    {
        const auto got = presets.saveAi (name, currentLook(), error);
        return got.isEmpty() ? bad (error) : good (object ({ { "saved_as", got } }));
    };
    if (cmd == "save_preset") return save (request["name"].toString());
    if (cmd == "draw_animation" || cmd == "create_target")
    {
        const auto name = request["name"].toString().trim().substring (0, 40);
        if (name.isEmpty()) return bad ("a name is needed");
        auto* look = new juce::DynamicObject();
        const juce::var v (look);
        look->setProperty ("split", false);
        if (cmd == "draw_animation")
        {
            auto* a = new juce::DynamicObject();
            for (auto* key : { "palette", "frames", "beats", "seconds" }) if (request.hasProperty (key)) a->setProperty (key, request[key]);
            look->setProperty ("view", "Animation");
            look->setProperty ("colours", "Original");
            look->setProperty ("motion_speed", "Normal");
            look->setProperty ("animation", juce::var (a));
        }
        else
        {
            auto taken = [this] (const juce::String& n) { return store.find (n) != nullptr || std::any_of (genres().begin(), genres().end(), [&] (auto& g) { return g.name.equalsIgnoreCase (n); }); };
            auto own = name;
            for (int i = 2; taken (own); ++i) own = name + " " + juce::String (i);
            look->setProperty ("view", "Balance");
            look->setProperty ("target", own);
            look->setProperty ("target_levels", request["levels"]);
            if (request.hasProperty ("widths")) look->setProperty ("target_widths", request["widths"]);
        }
        if (! applyLook (v, true, error)) return bad (error);
        return save (name);
    }
    return bad ("unknown command: " + cmd);
}
} // namespace led
