#include "Processor.h"
#include "LastNews.h"
#include "Editor.h"

namespace led
{
static double steadySeconds() { return juce::Time::getMillisecondCounterHiRes() / 1000; }

static juce::AudioProcessorValueTreeState::ParameterLayout layout (bool isApp)
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout p;
    const StringArray views { "Balance", "Meter L/R", "Spectrum", "Vintage Amber", "Vintage Ice", "Dancers", "Crowd", "Metal", "Text", "Hologram",
                              "Levels", "On Air", "Clock", "Timer", "Countdown", "Stereo", "Correlator", "VU Meter", "Stage lights", "DJ", "LUFS", "Weather", "Console", "Animation",
                              "AI Status", "AI Chat", "AI Cache", "AI Usage", "Printer" };
    auto choice = [&] (const char* id, const char* name, const StringArray& items, int def)
    { p.add (std::make_unique<AudioParameterChoice> (ParameterID (id, 1), name, items, def)); };
    auto toggle = [&] (const char* id, const char* name, bool on = false)
    { p.add (std::make_unique<AudioParameterBool> (ParameterID (id, 1), name, on)); };

    toggle ("split", "Split screen");
    choice ("viewA", "View", views, 0);
    choice ("viewB", "Right view", views, 1);
    choice ("speed", "Balance speed", { "Fast", "Medium", "Slow" }, 1);
    p.add (std::make_unique<AudioParameterInt> (ParameterID ("bright", 1), "LED brightness", 5, 100, 65));
    p.add (std::make_unique<AudioParameterFloat> (ParameterID ("gain", 1), "Spectrum gain", NormalisableRange<float> (-18, 18, 1), 0.0f));
    toggle ("dark", "Screen off");
    choice ("textColour", "Text colour", { "Rainbow", "White", "Red", "Orange", "Yellow", "Green", "Cyan", "Blue", "Violet" }, 0);
    choice ("textMove", "Text motion", { "Scroll", "Still" }, 0);
    p.add (std::make_unique<AudioParameterInt> (ParameterID ("textSpeed", 1), "Text speed", 1, 10, 4));
    toggle ("turned", "Hologram upside down");
    choice ("lufs", "LUFS over", { "Last 3 seconds", "Whole track" }, 0);
    choice ("sign", "Sign", { "On Air", "Recording", "Do Not Disturb" }, 0);
    choice ("vuZero", "Needle at 0 VU", { "-18 dBFS", "-16 dBFS", "-14 dBFS", "-12 dBFS", "-10 dBFS", "-8 dBFS", "-6 dBFS", "-4 dBFS" }, isApp ? 5 : 0);   // a mix has headroom, finished music has none
    choice ("tint", "Colours", { "Original", "Red", "Orange", "Yellow", "Green", "Cyan", "Blue", "Violet" }, 0);
    choice ("motion", "Motion speed", { "Half", "Normal", "Double" }, 1);
    choice ("forecast", "Forecast", { "Now", "Next hours", "Week" }, 0);
    toggle ("clip", "Clip alert", true);
    toggle ("airAuto", "On Air while recording");
    return p;
}

static juce::File ownFolder()
{
    const auto test = juce::SystemStats::getEnvironmentVariable ("STUDIO_LED_STATE", {});   // see App.cpp
    return test.isNotEmpty() ? juce::File (test).getParentDirectory()
                             : settingsFolder();
}

Processor::Processor (bool isApp)
    : juce::AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                             .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      juce::Thread ("Studio LED engine"), app (isApp), params (*this, nullptr, "StudioLED", layout (isApp)),
      store (ownFolder().getChildFile ("targets.json")), presets (ownFolder().getChildFile ("presets.json")),
      ai ([self = juce::WeakReference<Processor> (this)] (const juce::var& v) { return self != nullptr ? self->remote (v) : juce::var(); })
{
    if (app) loopback = std::make_unique<Loopback> (sound);
    restoreExtras();

    juce::PropertiesFile::Options o;
    o.applicationName = "Studio LED";
    o.folderName = "Studio LED";
    o.filenameSuffix = ".settings";
    ownSettings = std::make_unique<juce::PropertiesFile> (ownFolder().getChildFile ("Studio LED.settings"), o);
    setLanguage (ownSettings->getValue ("language"));
    weather.setCity (city(), languageCode());
    if (app && ! onMac) printer.setAddress (printerAddress());
    alerts = ownSettings->getBoolValue ("aiAlerts", false);
    for (auto& f : { lastNews::chatFile (lastNews::folder()), lastNews::limitsFile (lastNews::folder()) })
        if (const auto last = lastNews::read (f); last.isObject())     // as if heard back then, so that it gets old as usual
            board.tell (last, juce::jmin ((double) last["at"], (double) juce::Time::currentTimeMillis() / 1000));
    ownAiName = AiBoard::forPanel (aiName());
    panelChoice = (std::uint64_t) ownSettings->getValue ("panel").getHexValue64();
    panel.setPreferred (panelChoice);
}

Processor::~Processor()
{
    ai.stop();
    if (loopback) loopback->stop();
    stopThread (3000);
}

void Processor::startEngine()
{
    panel.start();
    if (loopback) loopback->start();
    if (! isThreadRunning()) startThread();
    if (aiAllowed()) ai.start();
}

void Processor::setConnect (bool on)
{
    if (on)
    {
        ownSettings->reload();                                // the other Studio LED may have chosen the panel
        panelChoice = (std::uint64_t) ownSettings->getValue ("panel").getHexValue64();
        panel.setPreferred (panelChoice);
        startEngine();
    }
    panel.setEnabled (on);
}

void Processor::choosePanel (std::uint64_t a)
{
    panelChoice = a;
    ownSettings->reload();
    ownSettings->setValue ("panel", juce::String::toHexString ((juce::int64) a));
    ownSettings->saveIfNeeded();
    panel.setPreferred (a);
}

void Processor::chooseLanguage (int index)
{
    setLanguage (index);
    ownSettings->reload();
    ownSettings->setValue ("language", languageCode());
    ownSettings->saveIfNeeded();
}

void Processor::keep (const char* key, const juce::var& v)
{
    ownSettings->reload();
    ownSettings->setValue (key, v);
    ownSettings->saveIfNeeded();
}

void Processor::setAiAlerts (bool on) { alerts = on; keep ("aiAlerts", on); }
void Processor::rememberBridge (const juce::String& path) { keep ("bridge", path); }
void Processor::setAiName (const juce::String& name)
{
    keep ("aiName", name.trim());
    const juce::ScopedLock l (showLock);
    ownAiName = AiBoard::forPanel (name);
}

AiShow Processor::aiShow() const
{
    AiShow s;
    {
        const juce::ScopedLock l (showLock);
        s = board.show ((double) juce::Time::currentTimeMillis() / 1000);
        if (ownAiName.isNotEmpty()) s.name = ownAiName;
    }
    s.turnText = tr ("YOUR TURN");
    s.doneText = tr ("DONE");
    s.limitText = tr ("LIMIT");
    s.errorText = tr ("ERROR");
    s.compactText = tr ("SUMMARY");
    s.fullText = tr ("CHAT FULL");
    s.pendingText = tr ("PENDING");
    s.taskText = tr ("TASK");
    s.tasksText = tr ("TASKS");
    return s;
}

void Processor::setCity (const juce::String& name)
{
    ownSettings->reload();
    ownSettings->setValue ("city", name.trim());
    ownSettings->saveIfNeeded();
    weather.setCity (name, languageCode());
}

void Processor::setPrinter (const juce::String& address)
{
    keep ("printer", PrinterService::cleanAddress (address));
    if (app && ! onMac) printer.setAddress (address);
}

bool Processor::firstHide()
{
    if (ownSettings->getBoolValue ("trayTold", false)) return false;
    keep ("trayTold", true);
    return true;
}

PrintShow Processor::printShow() const
{
    auto s = printer.latest();
    s.project = AiBoard::forPanel (s.project);
    s.nameText = tr ("PRINTER");
    s.readyText = tr ("READY");
    s.prepareText = tr ("PREPARING");
    s.pausedText = tr ("PAUSED");
    s.doneText = tr ("DONE");
    s.stoppedText = tr ("STOPPED");
    s.errorText = tr ("ERROR");
    return s;
}

juce::String Processor::correlationText (int band) const
{
    auto one = [] (float c) { return c > 1 ? juce::String ("--") : (c < 0 ? "-" : "+") + juce::String (std::abs (c), 2); };
    return tr ("%1   lowest %2").replace ("%1", one (correlation[(size_t) band])).replace ("%2", one (lowest[(size_t) band]));
}

juce::String Processor::peakText() const
{
    auto one = [] (float db) { return db < -90 ? juce::String ("--") : juce::String (db, 1); };
    return "L " + one (peaks[0]) + "   R " + one (peaks[1]);
}

bool Processor::isBusesLayoutSupported (const BusesLayout& b) const
{
    const auto in = b.getMainInputChannelSet();
    return in == b.getMainOutputChannelSet() && (in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono());
}

void Processor::prepareToPlay (double sr, int)
{
    sound.rate = sr;
    startEngine();
}

void Processor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)
{
    // The sound passes through untouched: only a copy goes to the analysis thread.
    if (const int c = juce::jmin (2, getTotalNumInputChannels(), b.getNumChannels()); c > 0)
        sound.push (b.getReadPointer (0), b.getReadPointer (c - 1), b.getNumSamples());

    if (auto* head = getPlayHead())
        if (const auto pos = head->getPosition())
            if (const juce::SpinLock::ScopedTryLockType l (clockLock); l.isLocked())
            {
                const auto ppq = pos->getPpqPosition();
                const auto bpm = pos->getBpm();
                clock = { ppq.orFallback (0), bpm.orFallback (0), juce::Time::getMillisecondCounterHiRes(),
                          pos->getIsPlaying() && ppq.hasValue() && bpm.hasValue(), pos->getIsRecording() };
            }
}

// The host clock is exact, but a song dropped in a set may ignore the grid. So the kick in the
// sound has the last word: after two seconds of disagreement the scenes follow the kick.
Beat Processor::beatNow (const BeatTracker& t, double now, double lastAudio, double dt)
{
    Clock c;
    { const juce::SpinLock::ScopedLockType l (clockLock); c = clock; }
    const bool host = c.playing && c.bpm > 20 && now - c.at < 400;
    const bool trusted = t.confidence() > 0.3 && t.hasKick();
    const double heardBeats = t.beats() + juce::jmin (200.0, now - lastAudio) / 60000 * t.bpm();
    const double hostBeats = c.beats + (now - c.at) / 60000 * c.bpm;

    if (host && trusted)
    {
        double off = heardBeats - hostBeats;
        off -= std::round (off);
        const bool same = std::abs (t.bpm() / c.bpm - 1) < 0.03 && std::abs (off) < 0.2;
        disagree = juce::jlimit (0.0, 2.0, disagree + (same ? -dt : dt));
        if (disagree >= 2) followHost = false;
        if (disagree <= 0) followHost = true;
    }
    const bool silent = now - lastAudio > 400 || ! audible;
    const double goal = silent ? 0.0 : t.hasKick() ? 1.0 : 0.35;
    amount += (goal - amount) * juce::jmin (1.0, dt * (goal > amount ? 12 : 3));

    Beat b;
    const bool useHost = host && (followHost || t.confidence() < 0.15);
    b.bpm = useHost ? c.bpm : t.bpm();
    b.beats = (useHost ? hostBeats : heardBeats) + 0.07 * b.bpm / 60;       // the picture needs time to reach the panel
    b.amount = amount;
    return b;
}

void Processor::run()
{
    Analyzer analyzer;
    BeatTracker tracker;
    Loudness loudness;
    StereoField field;
    double clipUntil = 0, digitsAt = 0, soundAt = juce::Time::getMillisecondCounterHiRes();
    Numbers digits;
    Guard guard;
    float userBright = -1;
    ViewRenderer left, right;
    std::vector<float> l, r;
    auto last = juce::Time::getMillisecondCounterHiRes(), heardAt = last;

    while (! threadShouldExit())
    {
        const auto now = juce::Time::getMillisecondCounterHiRes();
        const double dt = juce::jlimit (0.0, 0.2, (now - last) / 1000);
        last = now;

        const int n = sound.pull (l, r);
        if (const double sr = sound.rate; sr > 0 && ! juce::approximatelyEqual (sr, analyzer.rate())) { analyzer.prepare (sr); tracker.prepare (sr); loudness.prepare (sr); field.prepare (sr); }
        const double speeds[] { 1.0, 3.0, 10.0 };
        analyzer.setBalanceSeconds (speeds[juce::jlimit (0, 2, (int) value ("speed"))]);
        if (n > 0) { analyzer.process (l.data(), r.data(), n); tracker.process (l.data(), r.data(), n); loudness.process (l.data(), r.data(), n); field.process (l.data(), r.data(), n); heardAt = now; }
        else if (now - heardAt > 350) { analyzer.silence(); loudness.silence(); field.silence(); }
        for (size_t b = 0; b < 2; ++b) correlation[b] = field.hears ((int) b) ? (float) field.correlation ((int) b) : 9.0f;
        if (wantReset.exchange (false)) { loudness.reset(); field.resetMarks(); digitsAt = 0; }
        for (size_t b = 0; b < 2; ++b) { lowest[b] = field.lowest ((int) b) > 1 ? 9.0f : (float) field.lowest ((int) b); peaks[b] = (float) field.peakDb ((int) b); }
        if (loudness.takeOver()) clipUntil = now + 1000;

        if (const auto blocks = analyzer.takeBlocks(); listening && ! blocks.empty())
        {
            const juce::ScopedLock k (heardLock);
            heard.insert (heard.end(), blocks.begin(), blocks.end());
        }

        audible = now - heardAt < 500 && juce::jmax (analyzer.holdDb (0), analyzer.holdDb (1)) > -70;
        if (audible) soundAt = now;
        const bool quiet = now - soundAt > quietAfter * 1000;   // nobody listens: let the LEDs rest

        Show show;
        Genre genre;
        std::shared_ptr<const Animation> drawn;
        {
            const juce::ScopedLock k (showLock);
            drawn = animation;
            genre = target;
            show.text = mask;
            show.timer = timer.seconds (now / 1000);
            show.timing = timer.running;
            show.total = countdownTotal;
            show.left = countdownTotal - countdown.seconds (now / 1000);
            show.counting = countdown.running;
        }
        if (now - digitsAt > 330) { digits = loudness.numbers (value ("lufs") > 0.5f); digitsAt = now; }   // slow enough to read
        show.numbers = digits;
        show.sign = (int) value ("sign");
        const auto t = juce::Time::getCurrentTime();
        const auto weekdays = tr ("SUN MON TUE WED THU FRI SAT");
        show.now = { t.getHours(), t.getMinutes(), t.getSeconds(), t.getDayOfWeek(), t.getDayOfMonth(), t.getMonth(),
                     juce::StringArray::fromTokens (weekdays, false)[t.getDayOfWeek()],
                     juce::StringArray::fromTokens (tr ("JAN FEB MAR APR MAY JUN JUL AUG SEP OCT NOV DEC"), false)[t.getMonth()] };
        const double references[] { -18, -16, -14, -12, -10, -8, -6, -4 }, motions[] { 0.5, 1, 2 };
        show.stereo = &field;
        const auto onPanel = [this] (View v) { return value ("dark") < 0.5f && ((View) (int) value ("viewA") == v || (value ("split") > 0.5f && (View) (int) value ("viewB") == v)); };
        const bool seen = onPanel (View::weather);
        weather.setWanted (seen);
        if (seen) show.weather = weather.latest();
        const bool prints = onPanel (View::printer);
        printer.setWanted (prints);
        if (prints) show.printer = printShow();
        show.forecast = (int) value ("forecast");
        show.weekdays = weekdays;
        show.clock = now / 1000;
        show.vuReference = references[juce::jlimit (0, 7, (int) value ("vuZero"))];
        field.setReference (show.vuReference);
        show.tint = (int) value ("tint");
        show.motion = motions[juce::jlimit (0, 2, (int) value ("motion"))];
        show.animation = drawn.get();
        show.beat = beatNow (tracker, now, heardAt, dt);
        show.colour = (int) value ("textColour");
        show.scroll = value ("textMove") < 0.5f;
        show.speed = value ("textSpeed");
        show.turned = value ("turned") > 0.5f;
        show.ai = aiShow();

        Frame f;
        bool recording;
        { const juce::SpinLock::ScopedLockType k (clockLock); recording = clock.recording && now - clock.at < 400; }
        const auto learnNow = learnShow (now);
        if (value ("dark") > 0.5f) {}
        else if (learnNow.phase != LearnShow::none)               drawLearn (f, learnNow);
        else if (recording && value ("airAuto") > 0.5f)           drawSign (f, 0, W, 0);
        else
        {
            const auto a = (View) (int) value ("viewA"), b = (View) (int) value ("viewB");
            const float gain = value ("gain");
            const bool split = value ("split") > 0.5f && a != b;
            auto draw = [&] (ViewRenderer& r, int x0, int w, View v) { if (! (quiet && needsSound (v))) r.draw (f, x0, w, v, analyzer, genre, gain, dt, show); };
            if (split && b == View::hologram)             draw (left, 0, W, b);
            else if (! split || a == View::hologram)      draw (left, 0, W, a);
            else
            {
                draw (left, 0, W / 2, a);
                draw (right, W / 2, W / 2, b);
                if (a == View::meter) for (int y = 0; y < H; ++y) f.set (W / 2 - 1, y, {});
            }
            // Alerts cover the music, but never a recording, and not when the AI is already on the panel.
            const bool watched = isAi (a) || (split && isAi (b));
            if (alerts && ! recording && ! watched && drawAiAlert (f, show.ai, show.clock)) {}
            else
            if (now < clipUntil && value ("clip") > 0.5f && (isMix (a) || (split && isMix (b)))) drawClip (f);
        }
        { const juce::ScopedLock k (pictureLock); shown = f; }
        if (const float b = value ("bright"); ! juce::approximatelyEqual (b, userBright)) { if (userBright >= 0) aiBright = 100; userBright = b; }   // the user's hand wins
        panel.setFrame (guard.process (f, juce::jmin (userBright, (float) aiBright) / 100, now / 1000));
        wait (25);
    }
}

//==============================================================================
void Processor::setTarget (const juce::String& name)
{
    auto pick = genres().front();
    for (auto& g : genres()) if (g.name.equalsIgnoreCase (name)) pick = g;
    // A target that is not built in travels with the project, so nothing breaks if it is deleted.
    if (const auto* own = store.find (name)) { pick = own->genre; embedTarget (pick); }
    else if (const auto kept = juce::JSON::parse (params.state.getProperty ("targetData").toString()); kept["name"].toString().equalsIgnoreCase (name) && kept["levels"].size() == 4 && kept["widths"].size() == 4)
    {
        pick.name = kept["name"];
        for (int i = 0; i < 4; ++i)
        {
            pick.target[(size_t) i] = juce::jlimit (-60.0f, 30.0f, (float) kept["levels"][i]);
            pick.tolerance[(size_t) i] = juce::jlimit (0.5f, 6.0f, (float) kept["widths"][i]);
        }
    }
    else params.state.removeProperty ("targetData", nullptr);
    params.state.setProperty ("target", pick.name, nullptr);
    const juce::ScopedLock l (showLock);
    target = pick;
}

void Processor::embedTarget (const Genre& g)
{
    auto* o = new juce::DynamicObject();
    juce::Array<juce::var> levels, widths;
    for (size_t i = 0; i < 4; ++i) { levels.add (g.target[i]); widths.add (g.tolerance[i]); }
    o->setProperty ("name", g.name);
    o->setProperty ("levels", levels);
    o->setProperty ("widths", widths);
    params.state.setProperty ("targetData", juce::JSON::toString (juce::var (o), true), nullptr);
}

void Processor::setText (const juce::String& t)
{
    params.state.setProperty ("text", t, nullptr);
    auto m = makeText (t);
    const juce::ScopedLock l (showLock);
    mask = std::move (m);
}

void Processor::setCountdownText (const juce::String& t)
{
    params.state.setProperty ("countdown", t, nullptr);
    const juce::ScopedLock l (showLock);
    if (countdown.running || countdown.before > 0) return;
    if (const double s = parseCountdown (t, juce::Time::getCurrentTime().getHours() * 3600 + juce::Time::getCurrentTime().getMinutes() * 60 + juce::Time::getCurrentTime().getSeconds()); s > 0)
        countdownTotal = s;
}

bool Processor::countdownStartPause()
{
    const juce::ScopedLock l (showLock);
    const double now = steadySeconds();
    if (countdown.running) { countdown.pause (now); return true; }
    if (countdown.before <= 0)
    {
        const auto t = juce::Time::getCurrentTime();
        const double s = parseCountdown (countdownText(), t.getHours() * 3600 + t.getMinutes() * 60 + t.getSeconds());
        if (s <= 0) return false;
        countdownTotal = s;
    }
    countdown.start (now);
    return true;
}

void Processor::countdownReset()
{
    { const juce::ScopedLock l (showLock); countdown.reset(); }
    setCountdownText (countdownText());
}

void Processor::timerStartPause()
{
    const juce::ScopedLock l (showLock);
    if (timer.running) timer.pause (steadySeconds()); else timer.start (steadySeconds());
}
void Processor::timerReset() { const juce::ScopedLock l (showLock); timer.reset(); }

void Processor::restoreExtras() { setTarget (targetName()); setAnimation (juce::JSON::parse (params.state.getProperty ("animation").toString())); setText (text()); setCountdownText (countdownText()); }

//==============================================================================
void Processor::setLearn (Learn l)
{
    learning = l;
    learnSince = juce::Time::getMillisecondCounterHiRes();
    learnPhase = (int) l;
}

LearnShow Processor::learnShow (double now) const
{
    constexpr LearnShow::Phase phases[] { LearnShow::none, LearnShow::files, LearnShow::listening, LearnShow::ready, LearnShow::failed };
    LearnShow s;
    s.phase = phases[juce::jlimit (0, 4, learnPhase.load())];
    if (s.phase == LearnShow::none) return s;
    s.age = juce::jmax (0.0, now - learnSince) / 1000;
    s.seconds = learnSeconds();
    s.done = learner.done();
    s.total = learner.total();
    s.quiet = s.phase == LearnShow::listening && ! audible;
    return s;
}

Processor::Learn Processor::learnState()
{
    if (learning == Learn::files && ! learner.isBusy() && learner.done() >= learner.total())
    {
        learned = learner.result();
        setLearn (learned.empty() ? Learn::failed : Learn::ready);
    }
    return learning;
}

void Processor::learnFromFiles (const juce::Array<juce::File>& files)
{
    learnCancel();
    if (files.isEmpty()) { setLearn (Learn::failed); return; }
    learner.start (files);
    setLearn (Learn::files);
}

void Processor::learnByListening()
{
    learnCancel();
    { const juce::ScopedLock l (heardLock); heard.clear(); }
    listening = true;
    setLearn (Learn::listening);
}

void Processor::learnStopListening()
{
    listening = false;
    learned.clear();
    std::vector<Bands> all;
    { const juce::ScopedLock l (heardLock); all = heard; }
    // Every minute counts as one track, so a playlist also teaches how wide the target is.
    for (size_t i = 0; i < all.size(); i += 60)
        if (const auto end = juce::jmin (all.size(), i + 60); end - i >= 20)
            if (const auto p = trackProfile ({ all.begin() + (long long) i, all.begin() + (long long) end })) learned.push_back (*p);
    setLearn (learned.empty() ? Learn::failed : Learn::ready);
}

void Processor::learnSave (const juce::String& wanted, bool addToOld)
{
    auto name = wanted.trim().substring (0, 40);
    if (name.isEmpty()) return;
    for (auto& g : genres()) if (g.name.equalsIgnoreCase (name)) name = g.name;    // takes the place of the built-in one
    if (const auto* old = store.find (name)) name = old->genre.name;
    store.save (name, learned, addToOld);
    setTarget (name);
    setLearn (Learn::idle);
}

void Processor::learnCancel()
{
    listening = false;
    learner.cancel();
    setLearn (Learn::idle);
}

//==============================================================================
void Processor::getStateInformation (juce::MemoryBlock& out)
{
    auto s = params.copyState();
    s.setProperty ("connect", panel.isEnabled(), nullptr);
    if (auto xml = s.createXml()) copyXmlToBinary (*xml, out);
}

void Processor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (params.state.getType())) return;
    const auto s = juce::ValueTree::fromXml (*xml);
    params.replaceState (s);
    restoreExtras();
    setConnect ((bool) s.getProperty ("connect", false));
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
} // namespace led

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new led::Processor(); }
