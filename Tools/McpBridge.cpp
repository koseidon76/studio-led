// MCP bridge: AI programs (Claude, ChatGPT desktop, Cursor, LM Studio...) start it and talk over stdin and stdout.
// Every command goes to the Studio LED that is open on this PC, plugin or app, through its local port.
#include "../Source/AiLink.h"
#include "../Source/LastNews.h"
#include "ClaudeNews.h"
#include <iostream>
#include <atomic>
#include <string>
#include <thread>
#include <vector>

namespace
{
using juce::var;
constexpr int firstPort = led::AiLink::firstPort, ports = led::AiLink::ports;

var obj (std::initializer_list<std::pair<const char*, var>> kv)
{
    auto* o = new juce::DynamicObject();
    for (auto& p : kv) o->setProperty (p.first, p.second);
    return var (o);
}
var t (const char* type, const char* desc) { return obj ({ { "type", type }, { "description", desc } }); }
var list (const var& items, const char* desc) { return obj ({ { "type", "array" }, { "items", items }, { "description", desc } }); }

var props (std::initializer_list<std::pair<const char*, var>> kv, juce::StringArray required = {})
{
    auto* p = new juce::DynamicObject();
    for (auto& x : kv) p->setProperty (x.first, x.second);
    p->setProperty ("instance", t ("integer", "Port of one Studio LED when several are open (47981-47996). Leave it out to use the one connected to the panel."));
    juce::Array<var> req;
    for (auto& r : required) req.add (r);
    return obj ({ { "type", "object" }, { "properties", var (p) }, { "required", req } });
}

struct Tool { const char *name, *cmd, *description; var schema; };

const std::vector<Tool>& tools()
{
    const auto name = t ("string", "Name, up to 40 letters");
    static const std::vector<Tool> all {
        { "studio_led_describe", "describe", "How Studio LED and these tools work, and how to draw for real LEDs. Read this first.", props ({}) },
        { "studio_led_info", "info", "What is on the panel now and every setting with its possible values.", props ({}) },
        { "set", "set", "Change what the panel shows. Give only what should change; possible values are in studio_led_info.",
          props ({ { "view", t ("string", "Balance, Levels, LUFS, Spectrum, Correlator, VU Meter, Clock, Weather, Printer (Windows app only), Crowd, Console, Text...") }, { "right_view", t ("string", "Second view on the right half; turns the split on") },
                   { "split", t ("boolean", "false = one view") }, { "colours", t ("string", "Original or one colour, for spectrums and scenes") }, { "motion_speed", t ("string", "Half, Normal, Double, for scenes") },
                   { "brightness", t ("integer", "Percent, never above the user's own") }, { "text", t ("string", "Words for the Text view") }, { "text_colour", t ("string", "Rainbow, White, Red...") },
                   { "text_motion", t ("string", "Scroll or Still") }, { "text_speed", t ("integer", "1 to 10") }, { "target", t ("string", "Balance target, like Techno") }, { "balance_speed", t ("string", "Fast, Medium, Slow") },
                   { "spectrum_gain", t ("number", "-18 to 18 dB") }, { "lufs_over", t ("string", "Last 3 seconds or Whole track") }, { "vu_zero", t ("string", "-18 dBFS to -4 dBFS") }, { "sign", t ("string", "On Air, Recording, Do Not Disturb") },
                   { "forecast", t ("string", "Now, Next hours, Week") }, { "city", t ("string", "City for the weather, only if the user names it") }, { "countdown", t ("string", "Minutes like 25, or a time like 21:30") },
                   { "upside_down", t ("boolean", "Hologram only") } }) },
        { "timer", "timer", "Start, pause or reset the timer or the countdown.", props ({ { "which", t ("string", "timer or countdown") }, { "action", t ("string", "start, pause or reset") } }, { "which", "action" }) },
        { "see_panel", "see_panel", "A picture of the panel as it is now.", props ({}) },
        { "list_presets", "list_presets", "All presets and who made them: Studio LED, the user or an AI.", props ({}) },
        { "get_preset", "get_preset", "Everything inside a preset, also the pictures of an animation.", props ({ { "name", name } }, { "name" }) },
        { "recall_preset", "recall_preset", "Show a preset.", props ({ { "name", name } }, { "name" }) },
        { "save_preset", "save_preset", "Save what is on the panel now as a preset of yours. Presets of the user and of Studio LED are never changed: yours gets a number. Returns its name.", props ({ { "name", name } }, { "name" }) },
        { "draw_animation", "draw_animation", "Draw your own animation, show it and save it as a preset. Each frame has 16 rows of exactly 64 letters.",
          props ({ { "name", name }, { "palette", t ("object", "One letter for each colour: {\"R\":\"#ff0000\",\"W\":\"#ffffff\"}. Any other letter, like a dot, is dark.") },
                   { "frames", list (list (obj ({ { "type", "string" } }), "16 rows of 64 letters"), "1 to 64 pictures") }, { "beats", t ("number", "Length of the whole loop in beats of the music (default 4)") },
                   { "seconds", t ("number", "Length in seconds instead, without following the music") } }, { "name", "palette", "frames" }) },
        { "create_target", "create_target", "Make a Balance target, show it and save it as a preset. Learned targets of the user are never changed.",
          props ({ { "name", name }, { "levels", list (obj ({ { "type", "number" } }), "Four band levels in dB relative to the lows: 20-250 Hz (0), 250-2000, 2000-8000, 8000-20000, for example [0,-9,-15,-22]") },
                   { "widths", list (obj ({ { "type", "number" } }), "Half width of the green area for each band, 0.5 to 6 dB (default 1.5)") } }, { "name", "levels" }) },
    };
    return all;
}

var send (int port, const var& req, juce::String& error)
{
    juce::StreamingSocket s;
    if (! s.connect ("127.0.0.1", port, 400)) { error = "no connection"; return {}; }
    const auto out = juce::JSON::toString (req, true) + "\n";
    if (s.write (out.toRawUTF8(), (int) out.getNumBytesAsUTF8()) < 0) { error = "write failed"; return {}; }
    juce::MemoryOutputStream line;
    for (int waited = 0; waited < 12000;)
    {
        const int r = s.waitUntilReady (true, 200);
        if (r < 0) break;
        if (r == 0) { waited += 200; continue; }
        char c[4096];
        const int n = s.read (c, sizeof (c), false);
        if (n <= 0) break;
        for (int i = 0; i < n; ++i)
        {
            if (c[i] == '\n') return juce::JSON::parse (line.toString());
            line.writeByte (c[i]);
        }
    }
    error = "no reply";
    return {};
}

int findInstance (const var& preferred, juce::String& error)
{
    juce::String e;
    const auto ping = obj ({ { "cmd", "ping" } });
    if (! preferred.isVoid())
    {
        const int p = (int) preferred;
        if (p >= firstPort && p < firstPort + ports && send (p, ping, e).isObject()) return p;
        error = "no Studio LED on port " + juce::String (p);
        return 0;
    }
    int found = 0;
    for (int p = firstPort; p < firstPort + ports; ++p)    // ports are taken in order, so the first gap after one is the end
    {
        const auto r = send (p, ping, e);
        if (! r.isObject()) { if (found != 0) break; continue; }
        if (found == 0) found = p;
        if ((bool) r["result"]["connected"]) return p;
    }
    if (found == 0) error = "Studio LED is not open, or AI control is off in its settings. Open the app, or the plugin in the DAW, and try again.";
    return found;
}

var callTool (const juce::String& name, const var& args)
{
    auto answer = [] (const var& content, bool isErr) { return obj ({ { "content", juce::Array<var> { content } }, { "isError", isErr } }); };
    auto text = [&] (const juce::String& s, bool isErr) { return answer (obj ({ { "type", "text" }, { "text", s } }), isErr); };
    for (auto& tool : tools())
        if (name == tool.name)
        {
            juce::String err;
            const int port = findInstance (args["instance"], err);
            if (port == 0) return text (err, true);
            auto* req = new juce::DynamicObject();
            if (auto* a = args.getDynamicObject())
                for (auto& kv : a->getProperties())
                    if (kv.name.toString() != "instance") req->setProperty (kv.name, kv.value);
            req->setProperty ("cmd", tool.cmd);
            const auto reply = send (port, var (req), err);
            if (! reply.isObject()) return text ("lost the connection to Studio LED: " + err, true);
            const auto& result = reply["result"];
            if (! (bool) reply["ok"]) return text (reply["error"].toString(), true);
            if (result.hasProperty ("png")) return answer (obj ({ { "type", "image" }, { "data", result["png"] }, { "mimeType", "image/png" } }), false);
            return text (result.isString() ? result.toString() : juce::JSON::toString (result), false);
        }
    return text ("unknown tool " + name, true);
}
// To every open Studio LED at the same time: a closed port may take a moment to say no.
bool tellAll (const var& message)                         // true = somebody listens
{
    std::atomic<bool> heard { false };
    std::vector<std::thread> all;
    const auto line = juce::JSON::toString (message, true) + "\n";
    for (int p = firstPort; p < firstPort + ports; ++p)
        all.emplace_back ([p, line, &heard]
        {
            juce::StreamingSocket s;
            if (! s.connect ("127.0.0.1", p, 300)) return;
            if (s.write (line.toRawUTF8(), (int) line.getNumBytesAsUTF8()) < 0) return;
            char c[256];
            if (s.waitUntilReady (true, 1500) == 1 && s.read (c, sizeof (c), false) > 0) heard = true;
        });
    for (auto& x : all) x.join();
    return heard;
}

// The desktop app of Claude has no status line, so the limits of the plan are asked to Claude Code itself, with its own
// command /usage. It costs no tokens. At most every five minutes, and only while a Studio LED is open.
void askLimits (const juce::String& session)
{
    const auto file = led::lastNews::limitsFile (led::lastNews::folder());
    auto old = led::lastNews::read (file);
    const double now = (double) juce::Time::currentTimeMillis() / 1000;
    if (old.isObject() && ((bool) old["never"] || now - (double) old["at"] < 300 || now - (double) old["asked"] < 300)) return;
    if (! old.isObject()) old = obj ({});
    old.getDynamicObject()->setProperty ("asked", now);
    if (! file.getParentDirectory().isDirectory() || ! file.replaceWithText (juce::JSON::toString (old, true))) return;

    juce::String program = juce::SystemStats::getEnvironmentVariable ("CLAUDE_CODE_EXECPATH", {});
    if (! juce::File::isAbsolutePath (program) || ! juce::File (program).existsAsFile()) program = "claude";
    juce::File::getSpecialLocation (juce::File::tempDirectory).setAsCurrentWorkingDirectory();      // no project, no project settings
    juce::ChildProcess claude;
    if (! claude.start (juce::StringArray { program, "-p", "/usage", "--output-format", "json", "--no-session-persistence",
                                            "--strict-mcp-config", "--settings", "{\"disableAllHooks\":true}" }, juce::ChildProcess::wantStdOut)) return;
    std::thread guard ([&claude] { if (! claude.waitForProcessToFinish (30000)) claude.kill(); });
    const auto text = claude.readAllProcessOutput();
    guard.join();
    const auto answer = juce::JSON::parse (text);
    if ((int) answer["num_turns"] > 0)                     // a version that does not know the command and asked the AI: never again
    {
        old.getDynamicObject()->setProperty ("never", true);
        file.replaceWithText (juce::JSON::toString (old, true));
        return;
    }
    auto message = obj ({ { "cmd", "ai_state" }, { "session", session }, { "at", (double) juce::Time::currentTimeMillis() / 1000 } });
    if (! news::readUsage (answer["result"].toString(), juce::Time::getCurrentTime(), *message.getDynamicObject())) return;
    led::lastNews::keep (led::lastNews::folder(), message);
    tellAll (message);
}

// Claude Code calls this when something happens. It must never disturb: no output, always success.
int hook (bool codex)
{
    const std::string text ((std::istreambuf_iterator<char> (std::cin)), {});
    const auto in = juce::JSON::parse (juce::String::fromUTF8 (text.data(), (int) text.size()));
    const auto message = news::fromHook (in, codex ? "CODEX" : "CLAUDE");
    if (codex)                                             // its hooks tell no sizes and no limits
    {
        if (! message.isObject()) return 0;
        led::lastNews::keep (led::lastNews::folder(), message);
        tellAll (message);
        return 0;
    }
    if (! message.isObject()) return 0;
    const juce::File chat = juce::File::isAbsolutePath (in["transcript_path"].toString()) ? juce::File (in["transcript_path"].toString()) : juce::File();
    const auto state = message["state"].toString();
    if (state == "done" || state == "pending") { tellAll (message); juce::Thread::sleep (600); }     // the last answer reaches the file a moment later
    if (state != "off" && in["hook_event_name"].toString() != "PostCompact" && in["agent_id"].toString().isEmpty()) news::readChat (chat, *message.getDynamicObject());
    led::lastNews::keep (led::lastNews::folder(), message);
    if (tellAll (message) && state != "off" && in["agent_id"].toString().isEmpty()) askLimits (in["session_id"].toString());
    return 0;
}

int statusLine()
{
    const std::string text ((std::istreambuf_iterator<char> (std::cin)), {});
    const auto in = juce::JSON::parse (juce::String::fromUTF8 (text.data(), (int) text.size()));
    std::cout << news::statusText (in).toStdString() << std::endl;
    if (const auto message = news::fromStatus (in); message.isObject()) { led::lastNews::keep (led::lastNews::folder(), message); tellAll (message); }
    return 0;
}
} // namespace

int main (int argc, char** argv)
{
    const std::string mode (argc > 1 ? argv[1] : "");
    if (mode == "--hook") return hook (argc > 2 && std::string (argv[2]) == "codex");
    if (mode == "--status") return statusLine();
    std::string line;
    while (std::getline (std::cin, line))
    {
        if (line.size() >= 3 && (unsigned char) line[0] == 0xEF && (unsigned char) line[1] == 0xBB && (unsigned char) line[2] == 0xBF)
            line.erase (0, 3);
        const juce::String l = juce::String::fromUTF8 (line.c_str()).trim();
        if (l.isEmpty()) continue;
        var msg;
        if (juce::JSON::parse (l, msg).failed() || ! msg.isObject())
        {
            std::cout << juce::JSON::toString (obj ({ { "jsonrpc", "2.0" }, { "id", var() }, { "error", obj ({ { "code", -32700 }, { "message", "parse error" } }) } }), true).toStdString() << "\n" << std::flush;
            continue;
        }
        const auto method = msg["method"].toString();
        const auto params = msg["params"];
        const bool hasId = msg.getDynamicObject()->hasProperty ("id");
        var result, error;
        if (method == "initialize")
        {
            const auto pv = params["protocolVersion"].isString() ? params["protocolVersion"].toString() : juce::String ("2025-06-18");
            result = obj ({ { "protocolVersion", pv }, { "capabilities", obj ({ { "tools", obj ({ { "listChanged", false } }) } }) },
                            { "serverInfo", obj ({ { "name", "studio-led" }, { "title", "Studio LED" }, { "version", STUDIO_LED_VERSION } }) },
                            { "instructions", "Controls Studio LED (music on a 64 x 16 LED panel, by John Consalvo), plugin or app. Call studio_led_describe first, then studio_led_info; "
                                              "set changes the view, draw_animation makes your own, see_panel shows the result, save_preset keeps it. You cannot delete anything." } });
        }
        else if (method == "ping") result = obj ({});
        else if (method == "tools/list")
        {
            juce::Array<var> all;
            for (auto& tool : tools()) all.add (obj ({ { "name", tool.name }, { "description", tool.description }, { "inputSchema", tool.schema } }));
            result = obj ({ { "tools", all } });
        }
        else if (method == "tools/call") result = callTool (params["name"].toString(), params["arguments"]);
        else if (method == "resources/list") result = obj ({ { "resources", juce::Array<var>() } });
        else if (method == "prompts/list") result = obj ({ { "prompts", juce::Array<var>() } });
        else if (method.startsWith ("notifications/")) continue;
        else error = obj ({ { "code", -32601 }, { "message", "method not found: " + method } });
        if (! hasId) continue;
        const auto reply = error.isVoid() ? obj ({ { "jsonrpc", "2.0" }, { "id", msg["id"] }, { "result", result } })
                                          : obj ({ { "jsonrpc", "2.0" }, { "id", msg["id"] }, { "error", error } });
        std::cout << juce::JSON::toString (reply, true).toStdString() << "\n" << std::flush;
    }
    return 0;
}
