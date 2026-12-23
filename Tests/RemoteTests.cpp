// What an AI can and cannot do, and what the engine does with it.
#include "../Source/ClaudeSetup.h"
#include "../Source/LastNews.h"
#include "../Source/Processor.h"
#include "../Tools/ClaudeNews.h"
#include <iostream>

void setVariable (const char* name, const char* value);     // in WindowTests.cpp
using namespace led;

int remoteTests (const juce::File& folder)
{
    folder.createDirectory();
    for (auto* n : { "presets.json", "targets.json", "Studio LED.settings" }) folder.getChildFile (n).deleteFile();
    setVariable ("STUDIO_LED_STATE", folder.getChildFile ("test.state").getFullPathName().toRawUTF8());
    int bad = 0;
    auto check = [&] (bool ok, const char* what) { std::cout << (ok ? "ok    " : "FAIL  ") << what << std::endl; if (! ok) ++bad; };
    const auto one = std::make_unique<Processor> (true), two = std::make_unique<Processor> (false);   // too large for the stack
    auto &p = *one, &vst = *two;
    p.startEngine();
    auto ask = [&] (const juce::String& json) { return p.remote (juce::JSON::parse (json)); };
    auto fine = [&] (const juce::String& json) { return (bool) ask (json)["ok"]; };
    auto now = [&] (const char* key) { return p.currentLook()[key].toString(); };
    auto turn = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };

    check (now ("vu_zero") == "-8 dBFS" && vst.currentLook()["vu_zero"].toString() == "-18 dBFS", "0 VU: -8 in the app, -18 in the plugin");
    check (fine (R"({"cmd":"set","view":"spectrum","right_view":"Clock","colours":"Violet","text":"Ciao"})") && now ("view") == "Spectrum" && now ("split") == "1" && now ("colours") == "Violet" && now ("text") == "Ciao", "An AI changes the view");
    check (! fine (R"({"cmd":"set","view":"Balance","text_colour":"Pink"})") && now ("view") == "Spectrum", "A wrong value changes nothing");
    check (! fine (R"({"cmd":"set","dark":true})") && ! fine (R"({"cmd":"delete_preset","name":"x"})") && ! fine (R"({"cmd":"set","split":"yes"})") && ! fine ("{}"), "Unknown commands are refused");
    p.presets.saveMine ("Serata", p.currentLook());
    check (ask (R"({"cmd":"save_preset","name":"Serata"})")["result"]["saved_as"].toString() == "Serata 2" && ask (R"({"cmd":"save_preset","name":"Party"})")["result"]["saved_as"].toString() == "Party 2", "Presets of the user and built-in ones stay");
    check (fine (R"({"cmd":"recall_preset","name":"dj set"})") && now ("view") == "Console" && now ("colours") == "Original" && now ("split") == "0", "Recall a built-in preset");
    check (fine (R"({"cmd":"recall_preset","name":"Serata"})") && now ("view") == "Spectrum" && now ("right_view") == "Clock" && now ("text") == "Ciao", "Recall the user's preset");

    juce::String rows;
    for (int i = 0; i < H; ++i) rows << (i ? "," : "") << "\"" << juce::String::repeatedString (i < 4 ? "R" : ".", W) << "\"";
    const auto drawing = "{\"cmd\":\"draw_animation\",\"name\":\"Bar\",\"palette\":{\"R\":\"#ff0000\"},\"seconds\":2,\"frames\":[[" + rows + "]]}";
    check (fine (drawing) && now ("view") == "Animation", "An AI draws");
    juce::MemoryBlock state;
    p.getStateInformation (state);
    p.presets.removeAi();
    p.setAnimation ({});
    p.setStateInformation (state.getData(), (int) state.getSize());
    turn (300);
    check (p.picture().get (0, 0) == Rgb { 255, 0, 0 } && p.picture().get (0, 8) == Rgb {}, "A project keeps the drawing of a deleted preset");
    check (p.presets.find ("Serata") != nullptr && p.presets.find ("Bar") == nullptr, "The user's preset stays");
    check (fine (drawing.replace ("[[", "[[\"short\",")) == false, "A broken drawing is refused");

    check (ask (R"({"cmd":"create_target","name":"Techno","levels":[0,-9,-15,-22],"widths":[2,2,2,2]})")["ok"] && p.targetName() == "Techno 2" && p.store.list().empty(), "A new target never replaces another");
    check (! fine (R"({"cmd":"create_target","name":"x","levels":[0,-9]})") && ! fine (R"({"cmd":"create_target","name":"x","levels":[0,-9,"a",3]})"), "A broken target is refused");
    p.chooseTarget ("House");
    check (! p.hasOwnTarget() && fine (R"({"cmd":"recall_preset","name":"Techno"})") && p.targetName() == "Techno 2" && p.hasOwnTarget(), "Its preset brings it back");

    check (ask (R"({"cmd":"set","brightness":100})")["result"].toString().endsWith (" 65") && ask (R"({"cmd":"set","brightness":20})")["result"].toString().endsWith (" 20"), "Brightness stays under the user's");
    check (fine (R"({"cmd":"timer","which":"timer","action":"start"})") && fine (R"({"cmd":"timer","which":"timer","action":"start"})") && p.timerRuns() && fine (R"({"cmd":"timer","which":"timer","action":"reset"})") && ! p.timerRuns(), "Timer");
    p.setCity ("");
    check (! juce::JSON::toString (ask (R"({"cmd":"info"})")).containsIgnoreCase ("milano") && ask (R"({"cmd":"see_panel"})")["result"]["png"].toString().length() > 200, "Info and picture");

    vst.startEngine();                                     // no sound comes in here
    vst.recall (*vst.presets.find ("Party"));
    turn (300);
    const bool before = ! (vst.picture() == Frame {});
    vst.quietAfter = 0;
    turn (300);
    const bool dark = vst.picture() == Frame {};
    vst.recall (*vst.presets.find ("Studio time"));
    turn (300);
    check (before && dark && ! (vst.picture() == Frame {}), "After a long silence music views go dark, the clock stays");
    check (vst.aiPort() != 0 && p.aiPort() != 0 && vst.aiPort() != p.aiPort(), "Every Studio LED has its own port");
    vst.allowAi (false);
    check (vst.aiPort() == 0 && ! vst.aiAllowed(), "The user can close it");
    vst.allowAi (true);

    // News from Claude Code, alerts and its settings file
    auto hook = [] (const juce::String& json) { return news::fromHook (juce::JSON::parse (json)); };
    const auto prompt = hook (R"({"session_id":"s","cwd":"C:\\Music\\My Song","hook_event_name":"UserPromptSubmit","prompt":"secret words"})");
    check (prompt["state"].toString() == "working" && prompt["project"].toString() == "My Song" && ! juce::JSON::toString (prompt).contains ("secret"), "Only state and folder name leave Claude");
    check (hook (R"({"session_id":"s","hook_event_name":"StopFailure","error":"rate_limit"})")["state"].toString() == "limit"
           && hook (R"({"session_id":"s","hook_event_name":"StopFailure","error":"server_error"})")["state"].toString() == "error"
           && hook (R"({"session_id":"s","hook_event_name":"SessionStart"})").isVoid(), "Limit, error, and what does not matter");
    check (hook (R"({"session_id":"s","hook_event_name":"Stop","background_tasks":[{"id":"1","type":"shell","command":"secret"}]})")["state"].toString() == "pending"
           && hook (R"({"session_id":"s","hook_event_name":"Stop","background_tasks":[]})")["state"].toString() == "done"
           && hook (R"({"session_id":"s","hook_event_name":"Stop"})")["state"].toString() == "done", "Done only when nothing runs in the background");
    const auto pair = hook (R"({"session_id":"s","hook_event_name":"Stop","background_tasks":[{"id":"1","command":"secret"},{"id":"2"}]})");
    check ((int) pair["tasks"] == 2 && ! juce::JSON::toString (pair).contains ("secret"), "How many still run, not what");
    auto window = [] (double most, const char* model, const char* settings, const char* variable) { return (int) news::chatWindow (most, model, juce::JSON::parse (juce::String (settings)), variable); };
    check (window (1e6, "claude-opus-5-6", "{}", "") == 400000 && window (200000, "x", "{}", "") == 200000 && window (1e6, "claude-opus-4-6[1m]", "{}", "") == 1000000
           && window (1e6, "", R"({"autoCompactWindow":300000})", "") == 300000 && window (1e6, "claude-opus-5-6", R"({"autoCompactWindow":300000,"modelSettings":{"claude-opus-5-6":{"autoCompactWindow":"1M"}}})", "") == 1000000
           && window (1e6, "x", "{}", "250000") == 250000 && window (1e6, "x", R"({"autoCompactEnabled":false})", "") == 1000000, "How long a chat can get");
    juce::var plan (new juce::DynamicObject());
    const juce::Time december (2026, 11, 30, 21, 0);
    const bool understood = news::readUsage (juce::String::fromUTF8 ("Hello\n\nCurrent session: 22% used \xc2\xb7 3h 40m of 5h \xc2\xb7 resets Dec 30, 10:20pm (Europe/Rome)\nCurrent week (all models): 60% used \xc2\xb7 day 6 of 7 \xc2\xb7 resets Jan 2, 12am (Europe/Rome)\n"), december, *plan.getDynamicObject());
    check (understood && (int) plan["five_hours"]["percent"] == 22 && (int) plan["seven_days"]["percent"] == 60
           && std::abs ((double) plan["five_hours"]["resets"] - (double) juce::Time (2026, 11, 30, 22, 20).toMilliseconds() / 1000) < 1
           && std::abs ((double) plan["seven_days"]["resets"] - (double) juce::Time (2027, 0, 2, 0, 0).toMilliseconds() / 1000) < 1, "The limits from /usage");
    check (! news::readUsage ("Current session: lots% used\nUnknown command: /usage", december, *plan.getDynamicObject()), "Other words are no limits");
    const auto talk = folder.getChildFile ("talk.jsonl");
    talk.replaceWithText (R"({"type":"assistant","timestamp":"2026-12-23T19:00:00.000Z","message":{"usage":{"input_tokens":4,"cache_creation_input_tokens":96,"cache_read_input_tokens":900,"cache_creation":{"ephemeral_1h_input_tokens":96,"ephemeral_5m_input_tokens":0}}}}
{"type":"assistant","timestamp":"2026-12-23T19:10:00.000Z","message":{"usage":{"input_tokens":4,"cache_creation_input_tokens":0,"cache_read_input_tokens":1996,"cache_creation":{"ephemeral_1h_input_tokens":0,"ephemeral_5m_input_tokens":0}}}}
{"type":"assistant","isSidechain":true,"timestamp":"2026-12-23T19:11:00.000Z","message":{"usage":{"input_tokens":7}}}
{"type":"user","message":{"content":"\"usage\""}}
)");
    juce::var numbers (new juce::DynamicObject());
    news::readChat (talk, *numbers.getDynamicObject());
    check ((int) numbers["tokens"] == 2000 && std::abs ((double) numbers["cache_until"] - (double) juce::Time::fromISO8601 ("2026-12-23T20:10:00.000Z").toMilliseconds() / 1000) < 1, "Chat and cache from the conversation file");

    fine (R"({"cmd":"set","view":"Clock","split":false})");
    turn (200);
    fine (R"({"cmd":"ai_state","session":"s","from":"Claude","state":"waiting"})");
    turn (200);
    auto orange = [&] { int n = 0; const auto f = p.picture(); for (auto& c : f.px) if (c == Rgb { 255, 160, 0 }) ++n; return n; };
    const int off = orange();
    p.setAiAlerts (true);
    turn (200);
    const int on = orange();
    fine (R"({"cmd":"ai_state","session":"s","state":"working"})");
    turn (200);
    check (off == 0 && on > 50 && orange() == 0, "Alerts only if the user wants them, and the view comes back");
    p.setAiAlerts (false);

    const auto settings = folder.getChildFile ("claude/settings.json"), bridge = folder.getChildFile ("StudioLEDMcp test.exe");
    settings.getParentDirectory().deleteRecursively();
    settings.getParentDirectory().createDirectory();
    bridge.replaceWithText ("x");
    const juce::String mine (R"({"theme":"dark","hooks":{"Stop":[{"hooks":[{"type":"command","command":"mine"}]}]}})");
    settings.replaceWithText (mine);
    juce::String error;
    const bool linked = claude::connect (settings, bridge, error) && claude::connect (settings, bridge, error) && claude::isConnected (settings);
    auto v = juce::JSON::parse (settings);
    check (linked && v["hooks"]["Stop"].size() == 2 && v["hooks"]["Stop"][0]["hooks"][0]["command"].toString() == "mine" && v["statusLine"].isObject() && v["theme"].toString() == "dark", "Claude Code is linked once, next to the user's own hooks");
    check (claude::disconnect (settings, error) && juce::JSON::toString (juce::JSON::parse (settings)) == juce::JSON::toString (juce::JSON::parse (mine)) && ! claude::isConnected (settings), "And unlinked without a trace");
    const auto hooks = folder.getChildFile ("codex/hooks.json");
    hooks.getParentDirectory().deleteRecursively();
    check (! claude::connect (hooks, bridge, error, claude::Program::codex) && ! hooks.exists(), "No Codex, nothing written");
    hooks.getParentDirectory().createDirectory();
    const bool both = claude::connect (hooks, bridge, error, claude::Program::codex) && claude::connect (hooks, bridge, error, claude::Program::codex) && claude::isConnected (hooks);
    v = juce::JSON::parse (hooks);
    check (both && v["hooks"]["Stop"].size() == 1 && v["hooks"]["Stop"][0]["hooks"][0]["command"].toString() == "\"" + bridge.getFullPathName() + "\" --hook codex" && v["statusLine"].isVoid()
           && v["hooks"]["StopFailure"].isVoid() && claude::disconnect (hooks, error) && ! claude::isConnected (hooks), "Codex too");
    check (news::fromHook (juce::JSON::parse (R"({"session_id":"c","hook_event_name":"PermissionRequest","cwd":"C:/a"})"), "CODEX")["from"].toString() == "CODEX", "With its own name");
    settings.replaceWithText ("{ broken");
    check (! claude::connect (settings, bridge, error) && settings.loadFileAsString() == "{ broken", "Broken settings are not touched");

    // Opened after Claude has spoken: the last numbers are there, and get old as usual
    {
        const auto place = lastNews::folder();
        const double t = (double) juce::Time::currentTimeMillis() / 1000;
        auto say = [&] (const juce::String& rest, double at) { lastNews::keep (place, juce::JSON::parse ("{\"session\":\"k\",\"at\":" + juce::String (at, 3) + rest + "}")); };
        auto show = [&]
        {
            AiBoard b;
            const auto v = lastNews::read (lastNews::chatFile (place));
            b.tell (v, (double) v["at"]);
            return b.show (t);
        };
        lastNews::forget (place);
        say (",\"state\":\"working\",\"window\":1000,\"tokens\":400,\"cache_total\":3600,\"cache_until\":" + juce::String (t + 3000, 3), t - 600);
        say (",\"state\":\"done\"", t - 599);
        say (",\"state\":\"working\",\"helper\":true", t - 500);
        const auto a = show();
        check (a.chat == 40 && std::abs (a.cacheLeft - 3000) < 2 && a.state == AiShow::done && a.age > 590, "The last news are remembered with their age");
        say (",\"state\":\"off\",\"ended\":true", t - 1);
        check (show().chat < 0, "A closed chat is not remembered");
        say (",\"five_hours\":{\"percent\":30,\"resets\":" + juce::String (t + 900, 0) + "}", t);
        check ((int) lastNews::read (lastNews::limitsFile (place))["five_hours"]["percent"] == 30, "The limits too");
        lastNews::chatFile (place).replaceWithText ("{ broken");
        check (lastNews::read (lastNews::chatFile (place)).isVoid(), "A broken memory is ignored");
        lastNews::forget (place);
    }
    std::cout << (bad ? "REMOTE FAILED" : "REMOTE OK") << std::endl;
    return bad;
}
