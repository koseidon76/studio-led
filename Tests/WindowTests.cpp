// Opens the real window in every language, without showing it, and looks for texts that do not fit.
#include "../Source/Editor.h"
#include <set>
#include <cstdlib>
#include <iostream>

void setVariable (const char* name, const char* value)
{
   #if JUCE_WINDOWS
    _putenv_s (name, value);
   #else
    setenv (name, value, 1);
   #endif
}

using namespace led;
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

static float widthOf (const juce::Font& f, const juce::String& t) { return juce::GlyphArrangement::getStringWidth (f, t); }

int windowTests (const juce::File& folder)
{
    folder.createDirectory();
    setVariable ("STUDIO_LED_STATE", folder.getChildFile ("test.state").getFullPathName().toRawUTF8());   // never the user's settings
    int bad = 0;
    std::set<juce::String> said;
    auto complain = [&] (const juce::String& t) { if (said.insert (t).second) { ++bad; std::cout << "FAIL " << t << std::endl; } };
    juce::CriticalSection lock;
    juce::StringArray missing;
    missingWord = [&] (const juce::String& t) { if (! t.startsWithChar ('-')) { const juce::ScopedLock l (lock); missing.addIfNotAlreadyThere (t); } };
    auto turn = [] (int ms = 90) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };

    const auto wav = folder.getChildFile ("noise.wav");    // 30 seconds, enough to learn from
    {
        wav.deleteFile();
        juce::AudioBuffer<float> b (2, 44100 * 30);
        juce::Random rnd (3);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, rnd.nextFloat() * 0.4f - 0.2f);
        std::unique_ptr<juce::OutputStream> out = wav.createOutputStream();
        juce::WavAudioFormat format;
        if (auto w = format.createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (44100).withNumChannels (2).withBitsPerSample (16)))
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }

    for (const bool app : { true, false })
        for (int lang = 0; lang < languageNames().size(); ++lang)
        {
            folder.getChildFile ("targets.json").deleteFile();
            folder.getChildFile ("presets.json").deleteFile();
            Processor p (app);
            p.chooseLanguage (lang);
            Editor e (p);
            auto set = [&] (const char* id, int v) { auto* q = p.params.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 ((float) v)); };
            juce::Button* gear = nullptr;
            for (auto* c : e.getChildren()) if (auto* g = dynamic_cast<Gear*> (c)) gear = g;

            auto inspect = [&] (const juce::String& where)
            {
                turn();
                const auto at = languageCode() + (app ? " app " : " vst ") + where + ": ";
                for (auto* c : e.getChildren())
                {
                    if (! c->isVisible()) continue;
                    if (! e.getLocalBounds().contains (c->getBounds())) complain (at + "outside the window: " + c->getTitle());
                    const auto w = (float) c->getWidth();
                    if (auto* l = dynamic_cast<juce::Label*> (c); l && widthOf (l->getFont(), l->getText()) * 0.8f > w) complain (at + l->getText());
                    if (auto* b = dynamic_cast<juce::TextButton*> (c); b && widthOf (juce::FontOptions (18.0f, juce::Font::bold), b->getButtonText()) > w - 12) complain (at + b->getButtonText());
                    if (auto* b = dynamic_cast<juce::ComboBox*> (c); b && b->getText().isEmpty()) complain (at + "empty list: " + b->getTitle());
                    if (auto* b = dynamic_cast<juce::ComboBox*> (c))
                        for (int i = 0; i < b->getNumItems(); ++i)
                            if (widthOf (juce::FontOptions (19.0f), b->getItemText (i)) * 0.8f > w - 42) complain (at + b->getItemText (i));
                }
                if (where.startsWithChar ('*'))
                {
                    const auto file = folder.getChildFile (languageCode() + (app ? "-app-" : "-vst-") + where.substring (1) + ".png");
                    file.deleteFile();
                    juce::FileOutputStream out (file);
                    juce::PNGImageFormat().writeImageToStream (e.createComponentSnapshot (e.getLocalBounds()), out);
                }
            };

            for (int v = 0; v < numViews; ++v) { set ("viewA", v); inspect (v == (int) View::stereo ? "*stereo" : v == (int) View::vu ? "*vu" : v == (int) View::console ? "*console" : v == (int) View::printer ? "*printer" : "view " + juce::String (v)); }
            if (gear) gear->setToggleState (true, juce::dontSendNotification); else complain ("no gear");
            set ("viewA", (int) View::balance);
            inspect ("*settings");
            set ("viewA", (int) View::numbers);
            set ("viewB", (int) View::countdown);
            set ("split", 1);
            inspect ("*split");
            set ("split", 0);
            using Bar = Editor::Bar;
            juce::String error;
            p.presets.saveMine ("Mine", p.currentLook());
            p.presets.saveAi ("Drawn", p.currentLook(), error);
            if (e.presetMenu().getNumItems() < 15) complain ("preset menu");
            for (auto [b, title] : { std::pair { Bar::savePreset, "*save" }, std::pair { Bar::deleteAi, "*delete" }, std::pair { Bar::deleted, "*undo" } }) { e.open (b); inspect (title); }
            e.open (Bar::controls);
            for (auto* t : { "Could not write the file", "This is not a Studio LED preset" }) if (widthOf (juce::FontOptions (16.0f), tr (t)) > 452) complain (languageCode() + t);
            if (! app) continue;
            for (auto* t : { "For Anycubic Kobra X, LAN mode on. Kobra S1: not tried yet", "Printers need the Windows app" }) if (widthOf (juce::FontOptions (16.0f), tr (t)) > 452) complain (languageCode() + t);
            for (auto* t : { "Connected, %1 s ago", "Type its address", "Printer not found", "LAN mode is off", "The printer refuses", "Reconnecting...", "Connecting..." }) if (widthOf (juce::FontOptions (16.0f), tr (t).replace ("%1", "45")) * 0.8f > 176) complain (languageCode() + t);
            for (auto* t : { "Open Studio LED", "Quit", "Still running here. Right click to quit." }) if (lang > 0 && tr (t) == t) complain (languageCode() + t);

            set ("viewA", (int) View::balance);
            p.learnByListening();
            inspect ("*listening");
            p.learnFromFiles ({});
            inspect ("failed");
            for (const bool again : { false, true })
            {
                p.learnFromFiles ({ wav });
                inspect ("files");
                for (int i = 0; i < 100 && p.learnState() == Processor::Learn::files; ++i) turn (50);
                if (p.learnState() != Processor::Learn::ready) complain ("learning from a file");
                inspect (again ? "*again" : "ready");
                p.learnSave (p.targetName(), again);
            }
            inspect ("yours");
            set ("viewA", (int) View::clock);
            for (int next : { 0, lang }) { p.chooseLanguage (next); turn(); }   // changing with the window open
            inspect ("changed");
        }
    for (auto& m : missing) complain ("not translated: " + m);
    std::cout << (bad ? "WINDOW FAILED" : "WINDOW OK") << std::endl;
    return bad;
}
