#include "Editor.h"
#include "ClaudeSetup.h"
#include <cmath>

namespace led
{
static const juce::Colour back (0xff15191e), field (0xff262d35), text (0xfff3f5ef), soft (0xffa5b0bc), accent (0xff2fd48a);

//==============================================================================
void LedScreen::paint (juce::Graphics& g)
{
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    const int size = juce::jlimit (4, 64, juce::roundToInt ((float) getWidth() / W * scale));
    const bool all = size != cell;
    if (all)
    {
        cell = size;
        picture = juce::Image (juce::Image::RGB, cell * W, cell * H, true, juce::SoftwareImageType());
        dot.resize ((size_t) (cell * cell));
        const float c = (float) cell / 2;
        for (int y = 0; y < cell; ++y)
            for (int x = 0; x < cell; ++x)
                dot[(size_t) (y * cell + x)] = juce::roundToInt (32 * juce::jlimit (0.0f, 1.0f, (c * 0.80f - std::hypot ((float) x + 0.5f - c, (float) y + 0.5f - c)) / (c * 0.20f)));
    }
    {
        const juce::Colour dark (0xff07090b), unlit (0xff171c21);
        juce::Image::BitmapData px (picture, juce::Image::BitmapData::readWrite);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
            {
                const auto c = frame.get (x, y);
                if (! all && c == drawn.get (x, y)) continue;
                const bool on = ! (c == Rgb {});
                const juce::Colour col (c.r, c.g, c.b);
                const auto around = on ? dark.interpolatedWith (col, 0.10f) : dark, middle = on ? col.brighter (0.15f) : unlit;
                std::array<juce::PixelRGB, 33> shade;      // every step from the surroundings to the LED
                for (int i = 0; i <= 32; ++i)
                {
                    const auto m = around.interpolatedWith (middle, (float) i / 32);
                    shade[(size_t) i].setARGB (255, m.getRed(), m.getGreen(), m.getBlue());
                }
                for (int j = 0; j < cell; ++j)
                {
                    auto* line = px.getPixelPointer (x * cell, y * cell + j);
                    for (int i = 0; i < cell; ++i, line += px.pixelStride)
                        *reinterpret_cast<juce::PixelRGB*> (line) = shade[(size_t) dot[(size_t) (j * cell + i)]];
                }
            }
    }
    drawn = frame;
    g.drawImage (picture, getLocalBounds().toFloat());
}

//==============================================================================
Look::Look()
{
    using namespace juce;
    setColour (ComboBox::backgroundColourId, field);
    setColour (ComboBox::textColourId, text);
    setColour (ComboBox::outlineColourId, Colour (0xff3a444f));
    setColour (ComboBox::arrowColourId, soft);
    setColour (PopupMenu::backgroundColourId, field);
    setColour (PopupMenu::textColourId, text);
    setColour (PopupMenu::highlightedBackgroundColourId, accent);
    setColour (PopupMenu::highlightedTextColourId, back);
    setColour (TextButton::buttonColourId, field);
    setColour (TextButton::buttonOnColourId, accent);
    setColour (TextButton::textColourOffId, text);
    setColour (TextButton::textColourOnId, back);
    setColour (Slider::thumbColourId, accent);
    setColour (Slider::trackColourId, accent.darker (0.5f));
    setColour (Slider::backgroundColourId, Colour (0xff374450));
    setColour (Label::textColourId, text);
    setColour (TextEditor::backgroundColourId, field);
    setColour (TextEditor::textColourId, text);
    setColour (TextEditor::outlineColourId, Colour (0xff3a444f));
    setColour (TextEditor::focusedOutlineColourId, accent);
    setColour (CaretComponent::caretColourId, accent);
}

static void plate (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fill, juce::Colour edge)
{
    r = r.reduced (0.5f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, 8);
    g.setColour (edge);
    g.drawRoundedRectangle (r, 8, 1);
}
static const juce::Colour edge (0xff3a444f);

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& c, bool over, bool down)
{
    auto fill = down ? c.brighter (0.25f) : over ? c.brighter (0.12f) : c;
    if (! b.isEnabled()) fill = fill.withMultipliedAlpha (0.45f);
    plate (g, b.getLocalBounds().toFloat(), fill, b.getToggleState() ? fill : edge);
}

void Look::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& b)
{
    plate (g, juce::Rectangle<int> (w, h).toFloat(), field, b.isPopupActive() ? accent : edge);
    juce::Path arrow;
    const auto x = (float) w - 22, y = (float) h / 2;
    arrow.startNewSubPath (x - 5, y - 2.5f);
    arrow.lineTo (x, y + 2.5f);
    arrow.lineTo (x + 5, y - 2.5f);
    g.setColour (soft);
    g.strokePath (arrow, juce::PathStrokeType (2));
}

void Look::positionComboBoxText (juce::ComboBox& b, juce::Label& l)
{
    l.setBounds (6, 1, b.getWidth() - 40, b.getHeight() - 2);
    l.setFont (getComboBoxFont (b));
}

void Look::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor&)
{
    g.setColour (field);
    g.fillRoundedRectangle (juce::Rectangle<int> (w, h).toFloat().reduced (0.5f), 8);
}

void Look::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& e)
{
    g.setColour (e.hasKeyboardFocus (true) ? accent : edge);
    g.drawRoundedRectangle (juce::Rectangle<int> (w, h).toFloat().reduced (0.5f), 8, 1);
}

void Gear::paintButton (juce::Graphics& g, bool over, bool down)
{
    const bool on = getToggleState();
    const auto base = on ? accent : field, fill = down ? base.brighter (0.25f) : over ? base.brighter (0.12f) : base;
    plate (g, getLocalBounds().toFloat(), fill, on ? fill : edge);
    juce::Path gear;
    const auto c = getLocalBounds().toFloat().getCentre();
    for (int i = 0; i < 8; ++i)
    {
        juce::Path tooth;
        tooth.addRoundedRectangle (-2.2f, -10.5f, 4.4f, 6.0f, 1.0f);
        gear.addPath (tooth, juce::AffineTransform::rotation ((float) i * juce::MathConstants<float>::pi / 4).translated (c));
    }
    g.setColour (on ? back : juce::Colour (0xfff3f5ef));
    g.fillPath (gear);
    g.drawEllipse (juce::Rectangle<float> (11, 11).withCentre (c), 4.0f);
}

//==============================================================================
struct ViewName { View view; const char* name; };
static const std::vector<std::pair<const char*, std::vector<ViewName>>> viewMenu {
    { "Mix",    { { View::balance, "Balance" }, { View::numbers, "Levels" }, { View::lufs, "LUFS" }, { View::meter, "Meter L/R" }, { View::spectrum, "Spectrum" },
                  { View::stereo, "Stereo" }, { View::mono, "Correlator" }, { View::vu, "VU Meter" },
                  { View::amber, "Vintage Amber" }, { View::ice, "Vintage Ice" } } },
    { "Studio", { { View::onAir, "On Air" }, { View::clock, "Clock" }, { View::timer, "Timer" }, { View::countdown, "Countdown" }, { View::weather, "Weather" }, { View::printer, "Printer" } } },
    { "AI",     { { View::aiStatus, "AI Status" }, { View::aiChat, "AI Chat" }, { View::aiCache, "AI Cache" }, { View::aiUsage, "AI Usage" } } },
    { "Fun",    { { View::dancers, "Dancers" }, { View::crowd, "Crowd" }, { View::metal, "Metal" }, { View::dj, "DJ" }, { View::console, "Console" }, { View::lights, "Stage lights" },
                  { View::animation, "Animation" }, { View::text, "Text" }, { View::hologram, "Hologram" } } } };

Editor::Editor (Processor& owner) : juce::AudioProcessorEditor (owner), p (owner)
{
    setLookAndFeel (&look);
    p.store.load();
    addAndMakeVisible (screen);
    addAndMakeVisible (gear);
    addAndMakeVisible (connect);
    words.push_back ([this] { connect.setButtonText (tr ("Connect")); gear.setTitle (tr ("Settings")); preset.setButtonText (tr ("Presets")); });
    addAndMakeVisible (preset);
    preset.onClick = [this]
    {
        presetMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (preset),
                                    [safe = juce::Component::SafePointer<Editor> (this)] (int id) { if (safe != nullptr) safe->presetChosen (id); });
    };
    connect.setToggleState (true, juce::dontSendNotification);
    connect.onClick = [this] { p.setConnect (true); };

    for (auto* l : { &status, &hint, &version, &author })
    {
        l->setFont (juce::FontOptions (l == &status ? 18.0f : 16.0f));
        l->setColour (juce::Label::textColourId, soft);
        l->setBorderSize ({});
        addAndMakeVisible (*l);
    }
    status.setJustificationType (juce::Justification::centredRight);
    hint.setJustificationType (juce::Justification::centred);
    version.setJustificationType (juce::Justification::centredRight);
    version.setText (STUDIO_LED_VERSION, juce::dontSendNotification);
    author.setText ("John Consalvo", juce::dontSendNotification);

    setup (viewA, nullptr, "View", {});
    setup (viewB, nullptr, "Right view", {});
    viewA.body.onChange = [this] { if (const int id = viewA.body.getSelectedId(); id > 0) choose ("viewA", id - 1); };
    viewB.body.onChange = [this] { if (const int id = viewB.body.getSelectedId(); id > 0) choose ("viewB", id - 1); };
    setup (split, "split", "Screen", "Split");
    split.body.onClick = [this]
    {
        if (! split.body.getToggleState()) return;
        if (choiceOf ("viewA") == (int) View::hologram) choose ("viewA", 0);
        if (choiceOf ("viewA") == choiceOf ("viewB") || choiceOf ("viewB") == (int) View::hologram) choose ("viewB", choiceOf ("viewA") == 1 ? 0 : 1);
    };

    setup (genre, nullptr, "Target", {});
    genre.body.onChange = [this] { if (genre.body.getSelectedId() > 0) { p.chooseTarget (genre.body.getText()); refreshTargets (true); } };
    setup (learn, "Your tracks", "Learn", [this] { learnMenu(); });

    setup (gain, "gain", "Spectrum gain", " dB");
    setup (lufs, "lufs", "LUFS over", { "Last 3 seconds", "Whole track" });
    setup (resetNumbers, "Start measuring again", "Reset", [this] { p.resetNumbers(); });

    for (auto* c : { &note, &phaseAll, &phaseLow, &peaks })
    {
        c->body.setFont (juce::FontOptions (19.0f));
        c->body.setBorderSize ({});
        c->body.setMinimumHorizontalScale (0.8f);
        addChildComponent (c->body);
    }
    label (phaseAll.title, "Correlation, everything");
    label (phaseLow.title, "Correlation, lows");
    label (peaks.title, "Highest peak, dBFS");
    setup (vuRef, "vuZero", "Needle at 0 VU", { "-18 dBFS", "-16 dBFS", "-14 dBFS", "-12 dBFS", "-10 dBFS", "-8 dBFS", "-6 dBFS", "-4 dBFS" });
    setup (tint, "tint", "Colours", { "Original", "Red", "Orange", "Yellow", "Green", "Cyan", "Blue", "Violet" });
    setup (motion, "motion", "Motion speed", { "Half", "Normal", "Double" });

    setup (sign, "sign", "Sign", { "On Air", "Recording", "Do Not Disturb" });
    setup (timerGo, "Timer", "Start", [this] { p.timerStartPause(); });
    setup (timerReset, "Back to zero", "Reset", [this] { p.timerReset(); });
    setup (countText, "Minutes, or a time (21:30)", 8);
    countText.body.setText (p.countdownText(), false);
    countText.body.onTextChange = [this] { complaint.clear(); p.setCountdownText (countText.body.getText()); };
    countText.body.onReturnKey = [this] { countGo.body.triggerClick(); };
    setup (countGo, "Countdown", "Start", [this] { complaint = p.countdownStartPause() ? juce::String() : tr ("Type minutes, like 25, or a time, like 21:30"); });
    setup (countReset, "Start again", "Reset", [this] { complaint.clear(); p.countdownReset(); });

    setup (city, "City", 60);
    city.body.setText (p.city(), false);
    city.body.onReturnKey = [this] { cityGo.body.triggerClick(); };
    setup (cityGo, "", "Show weather", [this] { p.setCity (city.body.getText()); });
    setup (forecast, "forecast", "Forecast", { "Now", "Next hours", "Week" });
    source.setFont (juce::FontOptions (16.0f), false, juce::Justification::centred);
    source.setColour (juce::HyperlinkButton::textColourId, accent);
    addChildComponent (source);

    setup (printerIp, "Anycubic Kobra, IP address", 60);
    printerIp.body.setText (p.printerAddress(), false);
    printerIp.body.onReturnKey = [this] { printerGo.body.triggerClick(); };
    setup (printerGo, "", "Show printer", [this] { p.setPrinter (printerIp.body.getText()); printerIp.body.setText (p.printerAddress(), false); });

    setup (text, "Text", 200);
    text.body.setText (p.text(), false);
    text.body.onTextChange = [this] { p.setText (text.body.getText()); };
    setup (textColour, "textColour", "Colour", { "Rainbow", "White", "Red", "Orange", "Yellow", "Green", "Cyan", "Blue", "Violet" });
    setup (textMove, "textMove", "Motion", { "Scrolling", "Still" });
    setup (textSpeed, "textSpeed", "Text speed", "");
    setup (turned, "turned", "Stand the panel upright", "Turn upside down");

    setup (bright, "bright", "LED brightness", "%");
    setup (speed, "speed", "Balance speed", { "Fast", "Medium", "Slow" });
    setup (clip, "clip", "Red flash above 0 dBFS", "Clip alert");
    setup (airAuto, "airAuto", "While recording", "Show On Air");
    setup (dark, "dark", "Panel", "LEDs off");
    setup (language, nullptr, "Language", {});
    language.body.addItemList (languageNames(), 1);
    language.body.onChange = [this] { if (const int i = language.body.getSelectedId() - 1; i >= 0 && i != languageIndex()) p.chooseLanguage (i); };
    setup (forget, "Another panel", "Change panel", [this] { p.choosePanel (0); p.setConnect (false); p.setConnect (true); });
    setup (disconnect, "Bluetooth", "Disconnect", [this] { p.setConnect (false); });

    setup (coffee, "Do you like it?", "Buy me a coffee", [] { juce::URL ("https://buymeacoffee.com/johnconsalvo").launchInDefaultBrowser(); });
    setup (aiOn, "Claude and other AI", "AI control", [this] { p.allowAi (aiOn.body.getToggleState()); });
    aiOn.body.setClickingTogglesState (true);
    aiOn.body.setToggleState (p.aiAllowed(), juce::dontSendNotification);

    setup (stay, "Closing the window", "Keep running", [this] { p.setStaysOpen (stay.body.getToggleState()); });
    stay.body.setClickingTogglesState (true);
    stay.body.setToggleState (p.staysOpen(), juce::dontSendNotification);

    setup (aiAlert, "Over the other views", "AI alerts", [this] { p.setAiAlerts (aiAlert.body.getToggleState()); });
    aiAlert.body.setClickingTogglesState (true);
    aiAlert.body.setToggleState (p.aiAlerts(), juce::dontSendNotification);
    setup (claudeLink, "Claude Code", "Connect", [this] { linkAi (false); });
    setup (codexLink, "Codex", "Connect", [this] { linkAi (true); });
    words.push_back ([this] { refreshAi(); });
    setup (aiName, "Name of the AI, empty = its own", 24);
    aiName.body.setText (p.aiName(), false);
    aiName.body.onTextChange = [this] { p.setAiName (aiName.body.getText()); };

    setup (presetName, "Name of the preset", 40);
    presetName.body.onReturnKey = [this] { ok.body.triggerClick(); };
    setup (found, nullptr, "Is this your panel?", {});
    setup (name, "Name of the target", 40);
    name.body.onReturnKey = [this] { ok.body.triggerClick(); };
    label (note.title, "Learn");
    setup (ok, "", "OK", [this]
    {
        if (bar == Bar::choosePanel)
        {
            const int i = found.body.getSelectedId() - 1;
            if (juce::isPositiveAndBelow (i, (int) listed.size())) p.choosePanel (listed[(size_t) i].address);
        }
        else if (bar == Bar::savePreset) { if (p.presets.saveMine (presetName.body.getText(), p.currentLook()).isNotEmpty()) open (Bar::controls); }
        else if (bar == Bar::deleteAi)   { gone = p.presets.removeAi(); open (Bar::deleted); }
        else if (bar == Bar::deleted)    { p.presets.restore (gone); open (Bar::controls); }
        else if (bar == Bar::listening) p.learnStopListening();
        else if (bar == Bar::ready)     { p.learnSave (name.body.getText(), false); refreshTargets (true); }
        else                            p.learnCancel();
    });
    ok.body.setToggleState (true, juce::dontSendNotification);
    setup (add, "Keep the old tracks too", "Add", [this] { p.learnSave (name.body.getText(), true); refreshTargets (true); });
    add.body.setToggleState (true, juce::dontSendNotification);
    setup (cancel, "Forget this", "Cancel", [this] { if (bar == Bar::choosePanel) p.setConnect (false); else if (bar >= Bar::savePreset) open (Bar::controls); else p.learnCancel(); });

    refreshLanguage();
    p.startEngine();
    if (p.app) setWantsKeyboardFocus (true);
    setSize (812, 400);
    timerCallback();
    startTimerHz (30);
}

Editor::~Editor() { stopTimer(); setLookAndFeel (nullptr); }

void Editor::label (juce::Label& l, const juce::String& t)
{
    words.push_back ([&l, t] { l.setText (tr (t), juce::dontSendNotification); });
    l.setFont (juce::FontOptions (16.0f));
    l.setColour (juce::Label::textColourId, soft);
    l.setBorderSize ({});
    l.setMinimumHorizontalScale (0.8f);
    addChildComponent (l);
}

void Editor::setup (Choice& c, const char* id, const juce::String& title, const juce::StringArray& items)
{
    label (c.title, title);
    c.body.addItemList (items, 1);
    words.push_back ([&c, title, items]
    {
        c.body.setTitle (tr (title));
        const int chosen = c.body.getSelectedId();         // ask first: a renamed item no longer counts as selected
        for (int i = 0; i < items.size(); ++i) c.body.changeItemText (i + 1, tr (items[i]));
        if (! items.isEmpty()) c.body.setSelectedId (chosen, juce::dontSendNotification);
    });
    addChildComponent (c.body);
    if (id != nullptr) c.link = std::make_unique<State::ComboBoxAttachment> (p.params, id, c.body);
}

void Editor::setup (Knob& k, const char* id, const juce::String& title, const juce::String& unit)
{
    label (k.title, title);
    k.body.setSliderStyle (juce::Slider::LinearHorizontal);
    k.body.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    k.body.onValueChange = [&k, title, unit]
    { k.title.setText (tr (title) + "   " + juce::String (juce::roundToInt (k.body.getValue())) + unit, juce::dontSendNotification); };
    addChildComponent (k.body);
    k.link = std::make_unique<State::SliderAttachment> (p.params, id, k.body);
    words.push_back ([&k, title] { k.body.setTitle (tr (title)); k.body.onValueChange(); });
}

void Editor::setup (Push& b, const juce::String& title, const juce::String& t, std::function<void()> click)
{
    label (b.title, title);
    words.push_back ([&b, t] { b.body.setButtonText (tr (t)); });
    b.body.onClick = std::move (click);
    addChildComponent (b.body);
}

void Editor::setup (Push& b, const char* id, const juce::String& title, const juce::String& t)
{
    setup (b, title, t, nullptr);
    b.body.setClickingTogglesState (true);
    b.link = std::make_unique<State::ButtonAttachment> (p.params, id, b.body);
}

void Editor::setup (Field& e, const juce::String& title, int length)
{
    label (e.title, title);
    words.push_back ([&e, title] { e.body.setTitle (tr (title)); });
    e.body.setFont (juce::FontOptions (19.0f));
    e.body.setIndents (10, 0);
    e.body.setJustification (juce::Justification::centredLeft);
    e.body.setInputRestrictions (length);
    addChildComponent (e.body);
}

void Editor::choose (const char* id, int index)
{
    if (choiceOf (id) == index) return;
    auto* param = p.params.getParameter (id);
    param->beginChangeGesture();
    param->setValueNotifyingHost (param->convertTo0to1 ((float) index));
    param->endChangeGesture();
}

bool Editor::shows (View v) const { return choiceOf ("viewA") == (int) v || (isSplit() && choiceOf ("viewB") == (int) v); }

//==============================================================================
void Editor::refreshLanguage()
{
    shownLanguage = languageIndex();
    for (auto& w : words) w();
    language.body.setSelectedId (shownLanguage + 1, juce::dontSendNotification);
    complaint.clear();
    listedViews = -1;
    refreshViews();
    refreshTargets (true);
    repaint();
}

void Editor::refreshViews()
{
    // Each side hides what the other side already shows. The hologram needs the whole panel.
    const bool two = isSplit();
    const int a = choiceOf ("viewA"), b = choiceOf ("viewB"), key = a + 100 * b + (two ? 10000 : 0);
    if (key == listedViews) return;
    listedViews = key;
    for (auto* c : { &viewA, &viewB })
    {
        const int mine = c == &viewA ? a : b, other = c == &viewA ? b : a;
        c->body.clear (juce::dontSendNotification);
        for (auto& [group, views] : viewMenu)
        {
            c->body.addSectionHeading (tr (group));
            for (auto& v : views)
                if (const int i = (int) v.view; v.view == View::printer && i != mine && (! p.app || onMac)) continue;   // only the Windows app reads printers
                else if (i == mine || ! two || (i != other && v.view != View::hologram)) c->body.addItem (tr (v.name), i + 1);
        }
        c->body.setSelectedId (mine + 1, juce::dontSendNotification);
    }
    viewA.title.setText (tr (two ? "Left view" : "View"), juce::dontSendNotification);
    viewA.body.setTitle (tr (two ? "Left view" : "View"));
}

void Editor::refreshTargets (bool force)
{
    const auto now = p.targetName();
    if (! force && genre.body.getNumItems() > 0 && genre.body.getText() == now) return;
    genre.body.clear (juce::dontSendNotification);
    int id = 1;
    if (! p.store.list().empty())
    {
        genre.body.addSectionHeading (tr ("Yours"));
        for (auto& s : p.store.list()) genre.body.addItem (s.genre.name, id++);
    }
    genre.body.addSectionHeading (tr ("Estimates"));
    for (auto& g : genres()) if (p.store.find (g.name) == nullptr) genre.body.addItem (g.name, id++);
    genre.body.setText (now, juce::dontSendNotification);
    genre.title.setText (tr (p.hasOwnTarget() ? "Target, yours" : "Target, estimate"), juce::dontSendNotification);
}

void Editor::refreshStatus()
{
    struct Text { const char* t; juce::Colour c; };
    const juce::Colour wait (0xffffc978), bad (0xffff7a66);
    const auto s = [&]() -> Text
    {
        if (bar == Bar::choosePanel) return { "Confirm your panel", wait };
        switch (p.panel.status())
        {
            case PanelStatus::off:         return { "Not connected", soft };
            case PanelStatus::scanning:    return { "Looking for the panel...", wait };
            case PanelStatus::notFound:    return { "Panel not found", bad };
            case PanelStatus::chooseOne:   return { "Confirm your panel", wait };
            case PanelStatus::busy:        return { "Used by another Studio LED", wait };
            case PanelStatus::noBluetooth: return { "Turn on Bluetooth", bad };
            case PanelStatus::connecting:  return { "Connecting...", wait };
            case PanelStatus::connected:   return { "Connected", accent };
            case PanelStatus::retrying:    return { "Reconnecting...", wait };
            case PanelStatus::notAllowed:  return { "Bluetooth not allowed", bad };
            case PanelStatus::hostBlocked: return { "No Bluetooth in this DAW", bad };
        }
        return { "", soft };
    }();
    status.setText (juce::String::fromUTF8 ("●  ") + tr (s.t), juce::dontSendNotification);
    status.setColour (juce::Label::textColourId, s.c);
    const bool off = ! p.panel.isEnabled();
    if (off != connect.isVisible()) { connect.setVisible (off); arrange(); }

    juce::String h = complaint;
    if (h.isEmpty() && ! p.hearsAudio() && (isMix ((View) choiceOf ("viewA")) || bar == Bar::listening))
        h = tr (p.app ? (onMac ? "On a Mac, music needs the plugin." : "No sound from the PC. Play something.") : "No sound here. Press play in your DAW.");
    if (h.isEmpty() && bar == Bar::controls && shows (View::printer))
        h = tr (p.app && ! onMac ? "For Anycubic Kobra X, LAN mode on. Kobra S1: not tried yet" : "Printers need the Windows app");
    hint.setText (h, juce::dontSendNotification);
    source.setVisible (h.isEmpty() && bar == Bar::controls && shows (View::weather));

    using S = WeatherService::Status;
    const auto w = p.weather.status();
    const auto place = p.weather.place();
    cityGo.title.setText (w == S::noCity ? tr ("Type your city") : w == S::notFound ? tr ("City not found") : w == S::offline ? tr ("No internet")
                          : place.isNotEmpty() ? place : tr ("Loading..."), juce::dontSendNotification);

    using P = PrinterService::Status;
    const auto print = p.printer.status();
    printerGo.title.setText (print == P::ready ? tr ("Connected, %1 s ago").replace ("%1", juce::String (p.printer.secondsOld()))
                             : tr (print == P::noAddress ? "Type its address" : print == P::notFound ? "Printer not found" : print == P::lanOff ? "LAN mode is off"
                                   : print == P::refused ? "The printer refuses" : print == P::lost ? "Reconnecting..." : "Connecting..."), juce::dontSendNotification);
}

void Editor::refreshBar()
{
    using L = Processor::Learn;
    const auto before = bar;
    switch (p.learnState())
    {
        case L::files:     bar = Bar::files; break;
        case L::listening: bar = Bar::listening; break;
        case L::ready:     bar = Bar::ready; break;
        case L::failed:    bar = Bar::failed; break;
        case L::idle:      bar = p.panel.isEnabled() && p.chosenPanel() == 0 && ! p.panel.devices().empty() ? Bar::choosePanel : own; break;
    }
    if (own == Bar::deleted && juce::Time::getMillisecondCounterHiRes() > goneUntil) open (Bar::controls);

    const int s = p.learnSeconds();
    juce::String t;
    if (bar == Bar::files)     t = tr ("Track %1 of %2").replace ("%1", juce::String (juce::jmin (p.learnDone() + 1, p.learnTotal()))).replace ("%2", juce::String (p.learnTotal()));
    if (bar == Bar::listening) t = tr (! p.hearsAudio() ? "Waiting for the music" : s < 20 ? "Keep playing" : s < 180 ? "Good. Best after 3:00" : "Great, you can finish");
    if (bar == Bar::failed)    t = tr ("Use finished tracks, longer than 20 seconds");
    if (bar == Bar::deleteAi)  t = tr ("Delete all presets made by an AI?");
    if (bar == Bar::deleted)   t = gone.size() == 1 ? gone.front().name : tr ("%1 presets").replace ("%1", juce::String ((int) gone.size()));
    note.body.setText (t, juce::dontSendNotification);
    note.title.setText (tr (bar == Bar::deleteAi ? "Yours stay" : bar == Bar::deleted ? "Deleted" : bar == Bar::failed ? "This did not work" : bar == Bar::listening ? "Listening, %1" : "Learning from files").replace ("%1", clockText (s)), juce::dontSendNotification);

    if (bar == Bar::choosePanel)
    {
        const auto now = p.panel.devices();
        const bool same = now.size() == listed.size() && std::equal (now.begin(), now.end(), listed.begin(), [] (auto& a, auto& b) { return a.address == b.address; });
        if (! same || found.body.getNumItems() == 0)
        {
            listed = now;
            found.body.clear (juce::dontSendNotification);
            for (size_t i = 0; i < listed.size(); ++i) found.body.addItem (listed[i].name, (int) i + 1);
            found.body.setSelectedId (1, juce::dontSendNotification);
        }
    }
    if (bar != before && bar == Bar::ready)
    {
        auto n = p.targetName();
        for (auto& g : genres()) if (g.name.equalsIgnoreCase (suggested)) n = g.name;     // a folder called Techno
        name.body.setText (n, false);
        name.body.selectAll();
    }
    const bool known = bar == Bar::ready && p.store.find (name.body.getText().trim()) != nullptr;
    const auto wanted = presetName.body.getText().trim();
    const bool same = bar == Bar::savePreset && std::any_of (p.presets.list().begin(), p.presets.list().end(), [&] (auto& x) { return x.name.equalsIgnoreCase (wanted); });
    ok.body.setEnabled (bar == Bar::savePreset ? wanted.isNotEmpty() : bar != Bar::listening || s >= 20);
    ok.body.setToggleState (! known, juce::dontSendNotification);
    ok.body.setButtonText (tr (bar == Bar::choosePanel ? "Yes, use it" : bar == Bar::listening ? (s < 20 ? "%1 s left" : "Finish")
                               : bar == Bar::ready ? (known ? "Replace" : "Save") : bar == Bar::savePreset ? (same ? "Replace" : "Save") : bar == Bar::deleteAi ? "Delete" : bar == Bar::deleted ? "Undo" : "OK").replace ("%1", juce::String (20 - s)));
    ok.title.setText (tr (bar == Bar::choosePanel ? "Only this one from now on" : bar == Bar::listening ? "Heard enough?" : known ? "Forget the old tracks" : bar == Bar::ready ? "Keep it" : bar == Bar::savePreset ? (same ? "This name exists" : "Keep it") : bar == Bar::deleted ? "Changed your mind?" : ""),
                      juce::dontSendNotification);
}

std::vector<Editor::Row> Editor::wantedRows()
{
    auto item = [] (auto& c, int width = 1) { return Item { &c.title, &c.body, width }; };
    switch (bar)
    {
        case Bar::choosePanel: return { { item (found, 2), item (ok), item (cancel) } };
        case Bar::files:       return { { item (note, 3), item (cancel) } };
        case Bar::listening:   return { { item (note, 2), item (ok), item (cancel) } };
        case Bar::failed:      return { { item (note, 3), item (ok) } };
        case Bar::ready:
            if (p.store.find (name.body.getText().trim()) != nullptr) return { { item (name), item (add), item (ok), item (cancel) } };
            return { { item (name, 2), item (ok), item (cancel) } };
        case Bar::savePreset:  return { { item (presetName, 2), item (ok), item (cancel) } };
        case Bar::deleteAi:    return { { item (note, 2), item (ok), item (cancel) } };
        case Bar::deleted:     return { { item (note, 3), item (ok) } };
        case Bar::controls: break;
    }

    std::vector<Row> out;
    Row first { item (viewA) }, more;
    if (isSplit()) first.push_back (item (viewB));
    auto want = [&] (std::initializer_list<Item> items) { more.insert (more.end(), items); };
    if (shows (View::balance))   want ({ item (genre), item (learn) });
    if (shows (View::lufs))      want ({ item (lufs) });
    if (shows (View::lufs) || shows (View::numbers)) want ({ item (resetNumbers) });
    if (shows (View::spectrum) || shows (View::amber) || shows (View::ice)) want ({ item (gain) });
    const bool numbers = shows (View::lufs) || shows (View::numbers);
    if (shows (View::stereo) || shows (View::mono)) want ({ item (phaseAll), item (phaseLow) });
    if (shows (View::vu))        want ({ item (vuRef), item (peaks) });
    if (! numbers && (shows (View::stereo) || shows (View::mono) || shows (View::vu))) want ({ item (resetNumbers) });
    auto any = [this] (bool (*is) (View)) { return is ((View) choiceOf ("viewA")) || (isSplit() && is ((View) choiceOf ("viewB"))); };
    if (any (hasTint)) want ({ item (tint) });
    if (any (isScene)) want ({ item (motion) });
    if (shows (View::onAir))     want ({ item (sign) });
    if (shows (View::timer))     want ({ item (timerGo), item (timerReset) });
    if (shows (View::countdown)) want ({ item (countText), item (countGo), item (countReset) });
    if (shows (View::weather))   want ({ item (city), item (cityGo), item (forecast) });
    if (shows (View::printer) && p.app && ! onMac) want ({ item (printerIp), item (printerGo) });
    if (shows (View::text))      want ({ item (text), item (textColour), item (textMove), item (textSpeed) });
    if (! gear.getToggleState() && any (isAi)) want ({ item (claudeLink), item (codexLink), item (aiAlert), item (aiName) });
    if (shows (View::hologram))  want ({ item (turned) });

    const bool together = first.size() + more.size() <= 3;
    if (together) first.insert (first.end(), more.begin(), more.end());
    first.push_back (item (split));
    out.push_back (first);
    auto spread = [&out] (const Row& r)                    // rows of equal length, four controls at most
    {
        const size_t lines = (r.size() + 3) / 4;
        for (size_t i = 0, at = 0; i < lines; ++i)
        {
            const size_t n = (r.size() - at + lines - i - 1) / (lines - i);
            out.emplace_back (r.begin() + (std::ptrdiff_t) at, r.begin() + (std::ptrdiff_t) (at + n));
            at += n;
        }
    };
    if (! together) spread (more);
    if (gear.getToggleState())
    {
        Row r { item (bright), item (speed), item (clip) };
        if (! p.app) r.push_back (item (airAuto));
        r.push_back (item (dark));
        r.push_back (item (language));
        if (p.panel.isEnabled()) { r.push_back (item (forget)); r.push_back (item (disconnect)); }
        if (p.app && ! onMac) r.push_back (item (stay));
        r.push_back (item (aiOn));
        for (auto i : { item (aiAlert), item (claudeLink), item (codexLink), item (aiName) }) r.push_back (i);
        r.push_back (item (coffee));
        spread (r);
    }
    return out;
}

void Editor::timerCallback()
{
    if (shownLanguage != languageIndex()) refreshLanguage();
    screen.show (p.picture());
    phaseAll.body.setText (p.correlationText (0), juce::dontSendNotification);
    phaseLow.body.setText (p.correlationText (1), juce::dontSendNotification);
    peaks.body.setText (p.peakText(), juce::dontSendNotification);
    refreshViews();
    refreshTargets();
    refreshBar();
    refreshStatus();
    if (! text.body.hasKeyboardFocus (true) && text.body.getText() != p.text()) text.body.setText (p.text(), false);
    if (! countText.body.hasKeyboardFocus (true) && countText.body.getText() != p.countdownText()) countText.body.setText (p.countdownText(), false);
    timerGo.body.setButtonText (tr (p.timerRuns() ? "Pause" : "Start"));
    countGo.body.setButtonText (tr (p.countdownRuns() ? "Pause" : "Start"));
    if (gear.isVisible() != (bar == Bar::controls)) { gear.setVisible (bar == Bar::controls); preset.setVisible (bar == Bar::controls); arrange(); }

    auto now = wantedRows();
    if (now == rows) return;
    for (auto& r : rows) for (auto& i : r) { i.title->setVisible (false); i.body->setVisible (false); }
    rows = std::move (now);
    for (auto& r : rows) for (auto& i : r) { i.title->setVisible (true); i.body->setVisible (true); }
    const int height = 274 + (int) rows.size() * 78 + 36;
    if (getHeight() == height) arrange(); else setSize (812, height);
}

//==============================================================================
void Editor::refreshAi()
{
    claudeLinked = claude::isConnected (claude::settingsFile());
    codexLinked = claude::isConnected (claude::settingsFile (claude::Program::codex));
    claudeLink.body.setButtonText (tr (claudeLinked ? "Disconnect" : "Connect"));
    codexLink.body.setButtonText (tr (codexLinked ? "Disconnect" : "Connect"));
}

void Editor::linkAi (bool codex)
{
    complaint.clear();
    if (codex ? codexLinked : claudeLinked)
    {
        juce::String error;
        if (! claude::disconnect (claude::settingsFile (codex ? claude::Program::codex : claude::Program::claudeCode), error)) complaint = tr (error);
        refreshAi();
        return;
    }
    if (const auto bridge = claude::findBridge (p.bridgePath()); bridge.existsAsFile()) { linkAi (codex, bridge); return; }
    chooser = std::make_unique<juce::FileChooser> (tr ("Where is StudioLEDMcp?"), juce::File::getSpecialLocation (juce::File::userHomeDirectory), "StudioLEDMcp*");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [codex, safe = juce::Component::SafePointer<Editor> (this)] (const juce::FileChooser& c)
                          { if (safe != nullptr && c.getResult().existsAsFile()) safe->linkAi (codex, c.getResult()); });
}

void Editor::linkAi (bool codex, const juce::File& bridge)
{
    const auto program = codex ? claude::Program::codex : claude::Program::claudeCode;
    juce::String error;
    if (! bridge.getFileName().startsWithIgnoreCase ("StudioLEDMcp")) error = "StudioLEDMcp not found";
    else if (claude::connect (claude::settingsFile (program), bridge, error, program)) p.rememberBridge (bridge.getFullPathName());
    if (error.isNotEmpty()) complaint = tr (error);
    else if (codex) complaint = tr ("Now allow it in Codex: type /hooks");
    refreshAi();
}

//==============================================================================
void Editor::learnMenu()
{
    juce::PopupMenu m;
    m.addItem (1, tr ("From audio files..."));
    m.addItem (2, tr ("From a folder..."));
    m.addItem (3, tr (p.app ? "By listening to the PC" : "By listening to this track"));
    const auto now = p.targetName();
    if (p.store.find (now) != nullptr) { m.addSeparator(); m.addItem (4, tr ("Delete my %1").replace ("%1", now)); }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (learn.body), [safe = juce::Component::SafePointer<Editor> (this), now] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1 || r == 2) safe->openFiles (r == 2);
        if (r == 3) { safe->suggested.clear(); safe->p.learnByListening(); }
        if (r == 4) { safe->p.store.remove (now); safe->p.chooseTarget (now); safe->refreshTargets (true); }
    });
}

void Editor::open (Bar b)
{
    own = b;
    if (b == Bar::deleted) goneUntil = juce::Time::getMillisecondCounterHiRes() + 8000;
    if (b == Bar::savePreset) { p.presets.load(); presetName.body.selectAll(); }
}

namespace { enum { menuSave = 1000, menuImport, menuExport, menuDeleteAi, menuDelete = 2000 }; }

juce::PopupMenu Editor::presetMenu()
{
    p.presets.load();
    menuNames.clear();
    juce::PopupMenu m, away;
    m.addSectionHeader ("Studio LED");
    for (auto& x : PresetStore::builtIn()) { menuNames.add (x.name); m.addItem (menuNames.size(), tr (x.name)); }
    bool ai = false;
    for (const bool byAi : { false, true })
    {
        bool first = true;
        for (auto& x : p.presets.list())
        {
            if (x.ai != byAi) continue;
            if (std::exchange (first, false)) m.addSectionHeader (tr (byAi ? "Made by an AI" : "Yours"));
            menuNames.add (x.name);
            m.addItem (menuNames.size(), x.name);
            away.addItem (menuDelete + menuNames.size(), x.name);
            ai = ai || byAi;
        }
    }
    m.addSeparator();
    m.addItem (menuSave, tr ("Save what you see..."));
    m.addItem (menuExport, tr ("Save as a file to share..."));
    m.addItem (menuImport, tr ("Open a file..."));
    if (ai) { away.addSeparator(); away.addItem (menuDeleteAi, tr ("All those made by an AI...")); }
    m.addSubMenu (tr ("Delete"), away, away.getNumItems() > 0);
    return m;
}

void Editor::presetChosen (int id)
{
    if (id == menuSave) open (Bar::savePreset);
    else if (id == menuExport || id == menuImport) sharePreset (id == menuExport);
    else if (id == menuDeleteAi) open (Bar::deleteAi);
    else if (id > menuDelete) { gone = p.presets.remove (menuNames[id - menuDelete - 1]); if (! gone.empty()) open (Bar::deleted); }
    else if (id > 0) if (const auto* x = p.presets.find (menuNames[id - 1]))
    {
        p.recall (*x);
        bool mine = false;
        for (auto& y : p.presets.list()) mine = mine || y.name == x->name;
        presetName.body.setText (mine ? x->name : tr (x->name), false);   // the name offered when saving
        refreshTargets (true);
    }
}

void Editor::sharePreset (bool save)
{
    using B = juce::FileBrowserComponent;
    const auto title = presetName.body.getText().trim().isEmpty() ? juce::String ("Studio LED") : presetName.body.getText().trim();
    chooser = std::make_unique<juce::FileChooser> (tr (save ? "Save as a file to share..." : "Open a file..."), juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                                       .getChildFile (save ? juce::File::createLegalFileName (title) + ".studioled.json" : ""), "*.json");
    chooser->launchAsync (save ? B::saveMode | B::canSelectFiles | B::warnAboutOverwriting : B::openMode | B::canSelectFiles,
                          [safe = juce::Component::SafePointer<Editor> (this), save, title] (const juce::FileChooser& c)
    {
        const auto f = c.getResult();
        if (safe == nullptr || f == juce::File()) return;
        auto& e = *safe;
        if (save)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("name", title);
            o->setProperty ("look", e.p.currentLook());
            if (! f.replaceWithText (juce::JSON::toString (juce::var (o)))) e.complaint = tr ("Could not write the file");
            return;
        }
        const auto v = f.getSize() < 4 << 20 ? juce::JSON::parse (f) : juce::var();
        if (! v["look"].isObject()) { e.complaint = tr ("This is not a Studio LED preset"); return; }
        e.complaint.clear();
        const auto got = e.p.presets.saveMine (e.p.presets.freeName (v["name"].toString().trim().isEmpty() ? f.getFileNameWithoutExtension() : v["name"].toString()), v["look"]);
        if (const auto* x = e.p.presets.find (got)) e.p.recall (*x);
        e.presetName.body.setText (got, false);
        e.refreshTargets (true);
    });
}

void Editor::openFiles (bool folder)
{
    using B = juce::FileBrowserComponent;
    chooser = std::make_unique<juce::FileChooser> (tr ("Choose finished tracks"), juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.m4a;*.wma");
    chooser->launchAsync (B::openMode | (folder ? B::canSelectDirectories : B::canSelectFiles | B::canSelectMultipleItems),
                          [safe = juce::Component::SafePointer<Editor> (this)] (const juce::FileChooser& c)
    {
        juce::StringArray paths;
        for (auto& f : c.getResults()) paths.add (f.getFullPathName());
        if (safe != nullptr && ! paths.isEmpty()) safe->filesDropped (paths, 0, 0);
    });
}

void Editor::filesDropped (const juce::StringArray& paths, int, int)
{
    dragging = false;
    repaint();
    const juce::File first (paths[0]);
    suggested = first.isDirectory() ? first.getFileName() : first.getParentDirectory().getFileName();
    p.learnFromFiles (FileLearner::audioFiles (paths));
}

bool Editor::keyPressed (const juce::KeyPress& k)
{
    const int n = k.getTextCharacter() - '1';
    if (! p.app || bar != Bar::controls || n < 0 || n >= 9) return false;
    if (! isSplit() || choiceOf ("viewB") != n) choose ("viewA", n);
    return true;
}

//==============================================================================
void Editor::paint (juce::Graphics& g)
{
    g.fillAll (back);
    g.setColour (juce::Colour (0xfff3f5ef));
    g.setFont (juce::FontOptions (30.0f, juce::Font::bold));
    g.drawText ("Studio LED", 22, 14, 170, 40, juce::Justification::centredLeft);
    g.setColour (juce::Colour (0xff2b333c));
    g.fillRect (22, getHeight() - 42, getWidth() - 44, 1);
}

void Editor::paintOverChildren (juce::Graphics& g)
{
    if (! dragging) return;
    g.setColour (back.withAlpha (0.88f));
    g.fillAll();
    g.setColour (accent);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (14), 14, 3);
    g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
    g.drawText (tr ("Drop finished tracks to learn a Balance target"), getLocalBounds(), juce::Justification::centred);
}

void Editor::arrange()
{
    gear.setBounds (752, 15, 38, 38);
    int right = gear.isVisible() ? 740 : 790;
    connect.setBounds (right - 110, 15, 110, 38);
    if (connect.isVisible()) right -= 122;
    preset.setBounds (196, 15, 130, 38);
    status.setBounds (338, 15, right - 340, 38);
    screen.setBounds (22, 68, 768, 192);

    int y = 274;
    for (auto& r : rows)
    {
        int parts = 0, at = 0;
        for (auto& i : r) parts += i.width;
        for (auto& i : r)                                  // always as wide as the panel, without holes
        {
            const int x = 22 + at * 780 / parts;
            at += i.width;
            const int w = 22 + at * 780 / parts - 12 - x;
            i.title->setBounds (x, y, w, 20);
            i.body->setBounds (x, y + 24, w, 38);
        }
        y += 78;
    }
    const int foot = getHeight() - 38;
    author.setBounds (22, foot, 150, 34);
    hint.setBounds (180, foot, 452, 34);
    source.setBounds (306, foot, 200, 34);
    version.setBounds (640, foot, 150, 34);
}
} // namespace led
