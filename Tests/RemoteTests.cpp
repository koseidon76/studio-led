// What an AI can and cannot do, and what the engine does with it.
#include "../Source/Processor.h"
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
    std::cout << (bad ? "REMOTE FAILED" : "REMOTE OK") << std::endl;
    return bad;
}
