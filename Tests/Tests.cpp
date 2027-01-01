#include "../Source/Core.h"
#include "../Source/Guard.h"
#include "../Source/Learn.h"
#include "../Source/PanelLink.h"
#include "../Source/Presets.h"
#include <juce_graphics/juce_graphics.h>
#include <iostream>

using namespace led;
static int failures = 0;
static void check (bool ok, const char* name) { std::cout << (ok ? "ok    " : "FAIL  ") << name << "\n"; failures += ! ok; }

struct Tone { double hz, db; };
static void feed (Analyzer& a, double sr, std::vector<Tone> tones, double seconds, float rightSign = 1)
{
    const int n = (int) (sr * seconds);
    std::vector<float> l ((size_t) n), r ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        double s = 0;
        for (auto& t : tones) s += std::pow (10.0, t.db / 20) * std::sin (juce::MathConstants<double>::twoPi * t.hz * i / sr);
        l[(size_t) i] = (float) s;
        r[(size_t) i] = rightSign * (float) s;
    }
    a.process (l.data(), r.data(), n);
}

static void tests()
{
    const auto& house = genres()[0];
    {
        Frame f;
        for (int i = 0; i < W * H; ++i) f.px[(size_t) i] = { (std::uint8_t) i, (std::uint8_t) (i * 7), (std::uint8_t) (i * 13) };
        const auto png = encodePng (f);
        const auto img = juce::ImageFileFormat::loadFrom (png.data(), png.size());
        bool same = img.getWidth() == W && img.getHeight() == H;
        for (int i = 0; same && i < W * H; ++i)
        {
            const auto c = img.getPixelAt (i % W, i / W);
            same = f.px[(size_t) i] == Rgb { c.getRed(), c.getGreen(), c.getBlue() };
        }
        check (same, "PNG round trip");
        const auto p = makePacket (f);
        check (p.size() == png.size() + 15 && (p[0] | p[1] << 8) == (int) p.size() && p[2] == 2 && p[14] == 101
               && (p[5] | p[6] << 8) == (int) png.size(), "Packet header");
    }
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        Analyzer a;
        a.prepare (sr);
        feed (a, sr, { { 1000, -12 } }, 1);
        const auto b = a.bandsDb (16);
        const auto top = (int) (std::max_element (b.begin(), b.end()) - b.begin());
        const auto expected = (int) (std::log (1000.0 / 25) / std::log (19600.0 / 25) * 16);
        check (top == expected && std::abs (b[(size_t) top] + 12) < 0.7, "1 kHz lands in the right band at the right level");
        check (std::abs (a.levelDb (0) + 12) < 0.2, "Peak meter reads -12 dBFS");
    }
    {
        Analyzer a;
        a.prepare (48000);
        feed (a, 48000, { { 1000, -12 } }, 1, -1);
        const auto b = a.bandsDb (16);
        check (*std::max_element (b.begin(), b.end()) > -16, "Opposite phase stays visible");
        a.silence();
        check (a.levelDb (0) < -90 && a.bandsDb (16)[8] < -100, "Silence clears meter and spectrum");
    }
    auto deviation = [&] (double volume, double highBoost)
    {
        Analyzer a;
        a.prepare (48000);
        const double hz[] { 80, 700, 4000, 11000 };
        std::vector<Tone> t;
        for (size_t i = 0; i < 4; ++i) t.push_back ({ hz[i], volume + house.target[i] + (i == 3 ? highBoost : 0) });
        feed (a, 48000, t, 4);
        return balanceDeviation (a.balanceDb(), house);
    };
    auto close = [] (std::array<double, 4> d, std::array<double, 4> e)
    { for (size_t i = 0; i < 4; ++i) if (std::abs (d[i] - e[i]) > 0.3) return false; return true; };
    check (close (deviation (-12, 0), {}), "Balance on target is centred");
    check (close (deviation (-32, 0), {}), "Balance ignores volume");
    check (close (deviation (-12, 8), { 0, 0, 0, 8 }), "Only the wrong band moves");
    {
        Analyzer a;
        a.prepare (48000);
        feed (a, 48000, { { 80, -6 } }, 1);
        const auto before = a.balanceDb();
        feed (a, 48000, {}, 3);
        check (close (before, a.balanceDb()), "Balance freezes in silence");
    }
}

// Kick, off-beat bass and hats, with an optional break without kick at the end.
static std::vector<float> loop (double bpm, double seconds, double offset, double kickUntil = 1e9)
{
    juce::Random rnd (1);
    std::vector<float> out ((size_t) (seconds * 48000));
    const double beat = 60 / bpm;
    for (size_t i = 0; i < out.size(); ++i)
    {
        const double t = i / 48000.0 - offset, b = t - beat * std::floor (t / beat), h = std::fmod (b, beat / 2);
        double v = 0.06 * (rnd.nextDouble() * 2 - 1) * std::exp (-60 * h);
        if (t < kickUntil) v += 0.8 * std::sin (2 * 3.14159265 * (50 * b + 6 * (1 - std::exp (-30 * b)))) * std::exp (-9 * b);
        v += 0.12 * std::sin (2 * 3.14159265 * 65 * t) * (b > beat / 2 ? 1 : 0);
        out[i] = (float) v;
    }
    return out;
}

static void beatTests()
{
    for (double bpm : { 90.0, 124.0, 128.0, 140.0, 150.0, 155.5, 174.0 })
    {
        const double offset = 0.137, seconds = 14;
        const auto x = loop (bpm, seconds, offset);
        BeatTracker t;
        t.prepare (48000);
        double worst = 0, signedSum = 0;
        int count = 0;
        for (size_t i = 0; i + 1200 <= x.size(); i += 1200)
        {
            t.process (x.data() + i, x.data() + i, 1200);
            const double now = (i + 1200) / 48000.0;
            if (now < 8) continue;
            double e = t.beats() - (now - offset) * bpm / 60;
            e -= std::round (e);
            worst = juce::jmax (worst, std::abs (e));
            signedSum += e;
            ++count;
        }
        std::cout << "      " << bpm << " BPM -> " << t.bpm() << ", worst error " << worst << " beats, average " << signedSum / count * 60000 / bpm << " ms\n";
        check (std::abs (t.bpm() / bpm - 1) < 0.01 && worst < 0.12 && t.hasKick(), "Beat found and followed");
    }
    const auto x = loop (150, 14, 0, 9);
    BeatTracker t;
    t.prepare (48000);
    t.process (x.data(), x.data(), (int) x.size());
    std::cout << "      break: kick " << t.hasKick() << ", " << t.bpm() << " BPM\n";
    check (! t.hasKick() && std::abs (t.bpm() - 150) < 2, "A break is recognised and keeps the tempo");
}

static void learnTests()
{
    const Bands full { 1, 0.1, 0.02, 0.005 }, quiet { 0.001, 0.1, 0.02, 0.005 };
    std::vector<Bands> song (40, quiet);
    song.insert (song.end(), 80, full);
    const auto p = trackProfile (song);
    check (p && std::abs (p->level[1] - p->level[0] + 10) < 0.01, "Intro and breaks are left out");
    check (! trackProfile ({ full, full }), "Too little music is refused");
    const auto g = makeTarget ({ { { 0, -10, -17, -21 } }, { { -20, -29, -37, -43 } }, { { 5, -6, -12, -14 } } });
    check (std::abs (g.target[1] + 10) < 0.01 && std::abs (g.target[2] + 17) < 0.01 && std::abs (g.target[3] + 21) < 0.01, "Target is the average, volume ignored");
    check (g.tolerance[3] > g.tolerance[0], "Where tracks differ the target is wider");

    std::vector<Bands> moving;
    for (int i = 0; i < 80; ++i) moving.push_back ({ 1, 0.1, 0.02, i / 8 % 2 ? 0.01 : 0.0025 });
    const auto one = makeTarget ({ *trackProfile (moving) });
    check (one.tolerance[3] > 2 && one.tolerance[1] < 1.2f, "With one track the width follows how much it moves");

    const auto f = juce::File::createTempFile (".json");
    const auto name = juce::String::fromUTF8 ("Così è");
    TargetStore a (f);
    a.save (name, { { { 0, -10, -17, -21 } } }, false);
    a.save (name, { { { 0, -12, -19, -25 } } }, true);
    TargetStore b (f);
    check (b.list().size() == 1 && b.list()[0].genre.name == name && b.list()[0].tracks.size() == 2
           && std::abs (b.list()[0].genre.target[2] + 18) < 0.02, "Learning again can add tracks");
    b.save (name, { { { 0, -5, -6, -7 } } }, false);
    check (b.find (name) != nullptr && b.find (name)->tracks.size() == 1 && std::abs (b.find (name)->genre.target[3] + 7) < 0.02, "Or start over");
    b.remove (name);
    check (TargetStore (f).list().empty(), "Targets can be deleted");
    f.deleteFile();
}

static Loudness measure (std::vector<std::pair<double, double>> parts, double sr)   // seconds and level of a 1 kHz tone
{
    Loudness l;
    l.prepare (sr);
    double phase = 0;
    for (auto [seconds, db] : parts)
    {
        std::vector<float> x ((size_t) (seconds * sr));
        for (auto& v : x) { v = (float) (std::pow (10.0, db / 20) * std::sin (phase)); phase += 2 * 3.14159265358979 * 997 / sr; }
        l.process (x.data(), x.data(), (int) x.size());
    }
    return l;
}

static void numberTests()
{
    auto near = [] (double a, double b, double e = 0.1) { return std::abs (a - b) <= e; };
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        const auto n = measure ({ { 5, -23 } }, sr).numbers (false);
        check (near (n.lufs, -23) && near (n.peak, -23) && near (n.rms, -26.01) && near (n.dynamics, 3.01), "Reference tone: LUFS, peak, RMS and dynamics");
    }
    // The gating cases of EBU Tech 3341, with a shorter middle part.
    check (near (measure ({ { 10, -36 }, { 30, -23 }, { 10, -36 } }, 48000).numbers (true).lufs, -23), "Whole track: quiet parts are left out");
    check (near (measure ({ { 5, -72 }, { 5, -36 }, { 30, -23 }, { 5, -36 }, { 5, -72 } }, 48000).numbers (true).lufs, -23), "Whole track: silence is left out");
    auto l = measure ({ { 1, -6 }, { 4, -20 } }, 48000);
    check (near (l.numbers (false).peak, -6) && near (l.numbers (false).lufs, -20) && ! l.takeOver(), "Highest peak stays, loudness follows");
    l.reset();
    check (l.numbers (false).peak < -100 && l.numbers (true).lufs < -100, "Reset starts again");
    auto hot = measure ({ { 1, 0.5 } }, 48000);
    check (hot.takeOver() && ! hot.takeOver(), "Above 0 dBFS is reported once");
    check (! measure ({ { 1, 0 } }, 48000).takeOver(), "Exactly full scale is not a clip");

    Stopwatch w;
    w.start (100);
    w.pause (110);
    w.start (200);
    check (near (w.seconds (205), 15, 1e-9) && clockText (15) == "0:15" && clockText (3845.9) == "1:04:05", "Timer pauses and goes on");
    const double evening = 20 * 3600;
    check (near (parseCountdown ("25", evening), 1500, 0) && near (parseCountdown ("1,5", evening), 90, 0) && near (parseCountdown ("21:30", evening), 5400, 0)
           && near (parseCountdown ("19:00", evening), 23 * 3600, 0), "Countdown reads minutes and times");
    bool refused = true;
    for (auto* bad : { "", "abc", "25:00", "12:7", "12:60", "-5", "0", ":30", "99999" }) refused = refused && parseCountdown (bad, evening) == 0;
    check (refused, "Countdown refuses nonsense");
}

static StereoField listen (double seconds, const std::function<std::pair<double, double> (double)>& sound, double sr = 48000)
{
    StereoField s;
    s.prepare (sr);
    std::vector<float> l ((size_t) (seconds * sr)), r (l.size());
    for (size_t i = 0; i < l.size(); ++i) { const auto [a, b] = sound ((double) i / sr); l[i] = (float) a; r[i] = (float) b; }
    s.process (l.data(), r.data(), (int) l.size());
    return s;
}

static void stereoTests()
{
    juce::Random rnd (7);
    auto tone = [] (double hz, double t) { return std::sin (2 * 3.14159265358979 * hz * t); };
    auto side = [] (const StereoField& s, int from, int to, int top, int bottom)
    { double n = 0; for (int y = top; y <= bottom; ++y) for (int x = from; x <= to; ++x) n += s.density (x, y); return n; };

    for (double sr : { 44100.0, 96000.0 })
    {
        const auto same = listen (2, [&] (double t) { const auto v = 0.3 * tone (300, t); return std::pair { v, v }; }, sr);
        check (same.correlation (0) > 0.99 && side (same, 24, 26, 0, 15) > 0.99 * side (same, 0, 50, 0, 15), "Mono: +1 and a line in the centre");
    }
    const auto flipped = listen (2, [&] (double t) { const auto v = 0.3 * tone (300, t); return std::pair { v, -v }; });
    check (flipped.correlation (0) < -0.99 && side (flipped, 0, 50, 14, 15) > 0.99 * side (flipped, 0, 50, 0, 15), "Out of phase: -1 and flat on the ground");
    const auto wide = listen (3, [&] (double) { return std::pair { rnd.nextDouble() - 0.5, rnd.nextDouble() - 0.5 }; });
    check (std::abs (wide.correlation (0)) < 0.1, "Unrelated sides: about 0");
    const auto left = listen (2, [&] (double t) { return std::pair { 0.3 * tone (300, t), 0.0 }; });
    check (side (left, 0, 24, 0, 14) > 0.9 * side (left, 0, 50, 0, 14), "Left stays on the left");
    const auto lows = listen (2, [&] (double t) { const auto v = 0.3 * tone (60, t), h = 0.5 * tone (3000, t); return std::pair { h + v, h - v }; });
    check (lows.correlation (1) < -0.8 && lows.correlation (0) > 0.3, "Lows out of phase are found under a mono top");
    const auto vu = listen (2, [&] (double t) { return std::pair { std::pow (10, -8 / 20.0) * tone (1000, t), 0.0 }; });
    check (std::abs (vu.vuDb (0) + 8) < 0.2 && vu.vuDb (1) < -90, "VU: a sine at -8 dBFS reads -8");
    const auto rise = listen (0.3, [&] (double t) { const auto v = tone (1000, t); return std::pair { v, v }; });
    check (std::abs (rise.vuDb (0)) < 0.2, "VU: the needle arrives within 300 ms");
}

static void markTests()
{
    auto tone = [] (double hz, double t) { return std::sin (2 * 3.14159265358979 * hz * t); };
    // The lows turn out of phase for 150 ms, one second in.
    auto dip = [&] (double seconds, double level) { return listen (seconds, [=] (double t) { const auto v = level * tone (90, t); return std::pair { v, t > 1 && t < 1.15 ? -v : v }; }); };
    const auto soon = dip (2.5, 0.3);
    check (soon.worst (0) < -0.5 && soon.alarm (0) && soon.correlation (0) > 0.9, "A short phase dip leaves its mark");
    check (soon.lowest (0) < -0.5 && soon.lowest (1) < soon.correlation (1) - 0.3, "The lowest correlation is remembered");
    const auto later = dip (9, 0.3);
    check (later.worst (0) > 0.9 && ! later.alarm (0) && later.lowest (0) < -0.5, "After three seconds the mark goes back");
    check (dip (2.5, 0.001).lowest (0) > 1, "Very quiet sound is ignored");
    auto hit = [&] (double seconds) { return listen (seconds, [&] (double t) { const auto v = (t < 0.5 ? 0.5 : 0.02) * tone (1000, t); return std::pair { v, v }; }); };
    const auto high = hit (2), low = hit (8);
    check (high.vuTop (0) > -7 && high.vuDb (0) < -30 && high.lamp (0), "VU: the highest needle stays and the lamp is on");
    check (low.vuTop (0) < -30 && ! low.lamp (0) && std::abs (low.peakDb (0) + 6.02) < 0.1, "VU: then it falls, the peak stays");
    auto reset = high;
    reset.resetMarks();
    check (reset.lowest (0) > 1 && reset.peakDb (0) < -90, "Reset clears the marks");
}

static void guardTests()
{
    Frame white, line, dark;
    white.px.fill ({ 255, 255, 255 });
    line.hline (0, 5, W, { 255, 0, 0 });
    check (std::abs (Guard::light (Guard().process (white, 1, 0)) - Guard::mostLight) < 0.01, "A white panel is held back");
    check (Guard().process (line, 1, 0) == line && Guard().process (line, 0.65, 0) == line.dimmed (65), "Normal pictures keep their brightness");
    Guard rest;
    for (int i = 0; i <= 590; ++i) rest.process (line, 1, i);
    const auto before = rest.process (line, 1, 595);
    for (int i = 596; i < 640; ++i) rest.process (line, 1, i);
    check (before == line && rest.process (line, 1, 640) == line.dimmed (50), "The same picture for ten minutes rests");
    check (rest.process (dark, 1, 641) == dark && rest.process (line, 1, 642) == line, "Any change wakes it");
    Guard eyes;
    int flashes = 0;
    Frame last;
    for (int i = 0; i < 400; ++i)                          // ten seconds, trying ten flashes a second
    {
        const auto f = eyes.process (i / 2 % 2 ? white : dark, 1, i * 0.025);
        if (std::abs (Guard::light (f) - Guard::light (last)) > 0.12 && Guard::light (f) > 0.12) ++flashes;
        last = f;
    }
    std::cout << "      flashes in ten seconds: " << flashes << "\n";
    check (flashes > 5 && flashes <= 31, "Never more than three flashes a second");
}

static void presetTests()
{
    const auto f = juce::File::createTempFile (".json");
    juce::String error;
    const auto look = juce::JSON::parse (R"({"viewA":3})"), other = juce::JSON::parse (R"({"viewA":5})");
    PresetStore a (f);
    check (a.saveMine ("Serata", look) == "Serata" && a.saveMine ("serata", other) == "serata" && a.list().size() == 1, "Your preset can be replaced by you");
    check (a.saveAi ("SERATA", look, error) == "SERATA 2" && (int) a.find ("Serata")->look["viewA"] == 5 && ! a.find ("Serata")->ai, "An AI cannot touch it: it gets a copy");
    check (a.saveAi ("serata 2", other, error) == "SERATA 2" && a.list().size() == 2, "An AI changes its own");
    for (int i = 0; i < 99; ++i) a.saveAi ("x" + juce::String (i), look, error);
    check (a.saveAi ("one more", look, error).isEmpty() && error.isNotEmpty() && a.list().size() == 101, "At most 100 by an AI");
    PresetStore b (f);
    check (b.list().size() == 101 && b.find ("Serata") != nullptr && ! b.find ("Serata")->ai, "Presets are read back");
    b.removeAi();
    check (PresetStore (f).list().size() == 1, "Only the AI presets are deleted together");
    f.replaceWithText ("[1,{\"name\":\"x\"},{\"look\":{}}]");
    check (PresetStore (f).list().empty(), "A broken file is harmless");
    f.deleteFile();

    juce::String row (juce::String::repeatedString ("R", 32) + juce::String::repeatedString (".", 32)), rows;
    for (int i = 0; i < H; ++i) rows << (i ? "," : "") << "\"" << row << "\"";
    const auto good = parseAnimation (juce::JSON::parse ("{\"palette\":{\"R\":\"#ff0080\"},\"frames\":[[" + rows + "]],\"seconds\":2}"), error);
    check (good && ! good->beats && good->frames[0].get (0, 0) == Rgb { 255, 0, 128 } && good->frames[0].get (32, 0) == Rgb {}, "A drawn animation is read");
    bool refused = true;
    for (auto& bad : { juce::String ("{}"), juce::String ("[]"), juce::String (R"({"palette":{"R":"red"},"frames":[[]]})"), juce::String (R"({"palette":{},"frames":[["x"]]})"),
                       "{\"palette\":{},\"frames\":[[" + rows + "]],\"beats\":0}" })
        refused = refused && ! parseAnimation (juce::JSON::parse (bad), error);
    check (refused, "Broken animations are refused");
}

static Weather sampleWeather (Sky sky, int temperature)
{
    Weather w;
    w.known = true;
    w.sky = sky;
    w.temperature = temperature;
    const Sky all[] { Sky::sun, Sky::partly, Sky::cloud, Sky::rain, Sky::storm, Sky::snow, Sky::fog };
    for (int i = 0; i < 6; ++i) w.hours[(size_t) i] = { (19 + i) % 24, 11 - 3 * i, i > 3 ? Sky::night : all[i] };
    for (int i = 0; i < 7; ++i) w.days[(size_t) i] = { (3 + i) % 7, 14 - 4 * i, all[i] };
    return w;
}

static void weatherTests()
{
    const juce::String good (R"({"current":{"temperature_2m":-0.6,"weather_code":3,"is_day":1,"wind_speed_10m":45.8},
        "hourly":{"time":["2026-12-23T18:00","2026-12-23T19:00","2026-12-23T20:00","2026-12-23T21:00","2026-12-23T22:00","2026-12-23T23:00","2026-12-24T00:00"],
                  "temperature_2m":[9,8.4,8.6,7,6,5,-4.5],"weather_code":[0,61,75,95,45,2,0],"is_day":[1,1,0,0,0,1,0]},
        "daily":{"time":["2026-12-23","2026-12-24","2026-12-25","2026-12-26","2026-12-27","2026-12-28","2026-12-29"],
                 "weather_code":[45,3,1,2,80,86,99],"temperature_2m_max":[14.3,13,12.9,14.4,12.6,12.9,13.4]}})");
    const auto w = parseForecast (good);
    check (w && w->temperature == -1 && w->sky == Sky::wind, "Weather now");
    check (w && w->hours[0].label == 19 && w->hours[0].temperature == 8 && w->hours[0].sky == Sky::rain && w->hours[1].sky == Sky::snow && w->hours[2].sky == Sky::storm
           && w->hours[3].sky == Sky::fog && w->hours[4].sky == Sky::partly && w->hours[5].label == 0 && w->hours[5].sky == Sky::night, "Weather in the next hours");
    check (w && w->days[0].label == 3 && w->days[4].label == 0 && w->days[2].sky == Sky::sun && w->days[4].sky == Sky::rain && w->days[5].sky == Sky::snow, "Weather of the week");
    bool refused = true;
    for (auto& bad : { juce::String(), juce::String ("<html>"), juce::String ("{}"), juce::String ("[1]"), good.replace ("\"daily\"", "\"x\""), good.replace ("[45,3,1,2,80,86,99]", "[45]") })
        refused = refused && ! parseForecast (bad);
    check (refused, "Broken weather answers are refused");

    const auto rome = parsePlace (R"({"results":[{"name":"Roma","latitude":41.89,"longitude":12.5,"country":"Italia"}]})");
    check (rome.exists && rome.name == "Roma, Italia" && rome.latitude > 41, "City found");
    const juce::String many (R"({"results":[{"name":"Romania","latitude":46.0,"longitude":25.0,"country":"Romania","feature_code":"PCLI"},
        {"name":"Milano","latitude":30.7,"longitude":-96.8,"country":"United States","country_code":"US","admin1":"Texas","feature_code":"PPL","population":421},
        {"name":"Milan","latitude":45.4,"longitude":9.1,"country":"Italy","country_code":"IT","feature_code":"PPLA","population":1371498}]})");
    check (parsePlace (many).name == "Milano, United States" && parsePlace (many, "texas").people == 421 && parsePlace (many, "it").name == "Milan, Italy"
           && ! parsePlace (many, "France").exists, "City with its country");
    const auto nowhere = parsePlace (R"({"generationtime_ms":0.3})");
    check (nowhere.understood && ! nowhere.exists, "Unknown city");
    bool safe = true;
    for (auto* bad : { "", "[]", "null", "{\"error\":true}", "<html>" }) safe = safe && ! parsePlace (bad).understood && ! parsePlace (bad).exists;
    for (auto* bad : { "{\"results\":[]}", "{\"results\":[1]}", "{\"results\":{}}", "{\"results\":[{}]}" }) safe = safe && ! parsePlace (bad).exists;
    check (safe, "Broken city answers are refused");

    bool inside = true, alive = true;                      // every sky, page and temperature stays in its half
    for (int sky = 0; sky < 9; ++sky)
        for (int page = 0; page < 3; ++page)
            for (int t : { -25, -5, 7, 38 })
                for (int i = 0; i < 40; ++i)
                {
                    Show show;
                    show.weather = sampleWeather ((Sky) sky, t);
                    show.forecast = page;
                    show.clock = 5000 + i * 0.09;
                    Frame f, g;
                    drawWeather (f, 32, 32, show);
                    drawWeather (g, 0, 64, show);
                    for (int y = 0; y < H; ++y) for (int x = 0; x < 32; ++x) if (! (f.get (x, y) == Rgb {})) inside = false;
                    alive = alive && ! (f == Frame {}) && ! (g == Frame {});
                }
    check (inside && alive, "Weather stays in its half");
}

static void sceneTests()
{
    Analyzer a;
    a.prepare (48000);
    Show show;
    show.text = makeText (juce::String::fromUTF8 ("Perché gÀ"));
    check (show.text.width > 40 && show.text.on.size() == (size_t) show.text.width * H, "Text becomes LEDs");
    check (makeText ("  ").width == 0, "Empty text is safe");
    bool inside = true, alive = true, moves = true;
    for (int v = 5; v < numViews; ++v)
        for (int left : { 0, 32 })
        {
            if (v == (int) View::hologram) continue;
            Frame first;
            bool changed = false;
            ViewRenderer r;
            StereoField field;
            field.prepare (48000);
            show.stereo = &field;
            for (int i = 0; i < 100; ++i)
            {
                Frame f;
                show.beat = { i * 0.13 - 3, 150, 1 };
                show.numbers = { -0.3 + i * 0.01, -14.2 + i, 7.8, -100.0 + i };
                std::vector<float> sl (1200), sr (1200);
                for (size_t k = 0; k < sl.size(); ++k) { sl[k] = 0.4f * std::sin (0.02f * (float) k); sr[k] = 0.4f * std::sin (0.02f * (float) k + 0.1f * (float) i); }
                field.process (sl.data(), sr.data(), 1200);
                show.clock = i * 0.05;
                show.weather = sampleWeather (Sky::rain, 9);
                show.sign = i % 3;
                show.now = { i % 24, i % 60, i % 60, i % 7, 1 + i % 31, i % 12, "MIE", "AGO" };
                show.timer = i * 100;
                show.timing = show.counting = true;
                show.left = 50 - i;
                show.total = 50;
                show.ai.state = (AiShow::State) (i / 10 % 8);
                show.ai.age = i * 0.3;
                show.ai.project = "STUDIO LED";
                show.ai.chat = i;
                show.ai.cacheLeft = 36.0 * (100 - i);
                show.ai.fiveHours = show.ai.sevenDays = { i, false, "21:30" };
                show.printer.state = (PrintData::State) (i / 10 % 8);
                show.printer.age = i * 0.3;
                show.printer.project = "VASE";
                show.printer.percent = i;
                show.printer.left = 700 - i * 7;
                show.printer.nozzle = 220;
                show.printer.bed = 60;
                r.draw (f, left, 32, (View) v, a, genres()[0], 0, 0.05, show);
                for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x)
                    if ((x < left || x >= left + 32) && ! (f.get (x, y) == Rgb {})) inside = false;
                if (i == 0) first = f; else changed = changed || ! (f == first);
                if (i == 50 && f == Frame {}) alive = false;
            }
            moves = moves && changed;
        }
    check (inside, "Scenes stay in their half");
    check (alive && moves, "Scenes are drawn and move");
}

static void printerTests()
{
    std::cout << "Printer" << std::endl;
    using P = PrintData;
    check (cleanProjectName ("/Flower_vase_2_plate(01)_PLA_0.2_2h33m.gcode") == "Flower vase 2" && cleanProjectName ("//dir/Vase.gcode.3mf") == "Vase", "Project name");
    check (printPercent (42, 1, 9) == 42 && std::abs (printPercent (0.42, 1, 9) - 42) < 1e-9 && printPercent (0, 0, 9) == 0 && printPercent (1, 172, 173) == 100 && printPercent (1, 2, 173) == 1, "Percent in both scales");
    const auto read = [] (const char* project, const char* last)
    {
        P d;
        check (parseKobra (juce::JSON::parse (juce::String (R"({"type":"info","data":{"state":"free","temp":{"curr_nozzle_temp":219,"curr_hotbed_temp":60},"project":)") + project + ",\"last_project\":" + last + "}}"), d), "An answer is understood");
        return d;
    };
    const auto d = read (R"({"filename":"/A_plate(01)_x.gcode","progress":37,"remain_time":95,"curr_layer":60,"total_layers":173,"state":"printing"})", "null");
    check (d.state == P::printing && d.percent == 37 && d.left == 95 && d.nozzle == 219 && d.bed == 60 && d.project == "A", "Printing");
    check (read (R"({"state":"nozzle_heating"})", "null").state == P::preparing && read (R"({"state":"paused"})", "null").state == P::paused && read (R"({"state":"failed"})", "null").state == P::failed, "Other states");
    check (read ("null", R"({"state":"finished","progress":1,"curr_layer":172,"total_layers":173})").state == P::finished && read ("null", R"({"state":"printing"})").state == P::idle && read ("null", "null").state == P::idle, "An old job is not running");
    P x;
    check (! parseKobra (juce::JSON::parse (R"({"type":"fan","data":{}})"), x) && ! parseKobra ({}, x), "Other messages");
    check (PrinterService::cleanAddress (" http://printer.local:80/x ") == "printer.local" && PrinterService::cleanAddress ("a\r\nHost: b") == "aHost", "Only an address goes out");
    PrinterService s;
    s.setWanted (true);
    check (s.status() == PrinterService::Status::noAddress && s.latest().state == P::offline, "No address, no questions");
}

// Reads a real printer for half a minute: --printer <address>
static int printerLive (const juce::String& address)
{
    PrinterService s;
    s.setAddress (address);
    for (int i = 0; i < 30; ++i)
    {
        s.setWanted (true);
        juce::Thread::sleep (1000);
        if (i % 5 != 4) continue;
        const auto p = s.latest();
        std::cout << "status " << (int) s.status() << ", state " << (int) p.state << ", " << p.percent << "%, left " << p.left << ", nozzle " << p.nozzle << ", bed " << p.bed << ", " << s.secondsOld() << " s old" << std::endl;
    }
    return s.status() == PrinterService::Status::ready ? 0 : 1;
}

static void aiTests()
{
    std::cout << "AI" << std::endl;
    AiBoard b;
    double t = 1800000000;
    Frame f0;
    auto say = [&] (const juce::String& json) { return b.tell (juce::JSON::parse (json), t); };
    check (b.show (t).state == AiShow::none && b.show (t).chat < 0 && b.show (t).cacheLeft < 0 && b.show (t).fiveHours.percent < 0, "Nobody works, nothing is made up");
    check (! say (R"({"state":"working"})") && ! say (R"({"session":"a","state":"dancing"})") && ! say ("[]"), "Nonsense is refused");
    say (R"({"session":"a","from":"Claude","project":"studio-led","state":"working","new":true,"tokens":600000,"window":1000000})");
    t += 100;
    say (R"({"session":"a","state":"working"})");
    auto s = b.show (t);
    check (s.state == AiShow::working && std::abs (s.age - 100) < 0.1 && s.name == "CLAUDE" && s.project == "STUDIO LED" && s.chat == 60, "Working time, name, folder and chat");
    say (R"({"session":"b","from":"Codex","state":"waiting"})");
    t += 1;
    say (R"({"session":"a","state":"working"})");
    check (b.show (t).state == AiShow::waiting && b.show (t).name == "CODEX", "Who waits for the user comes first");
    check (b.show (t).chat < 0, "Never the chat of another AI");
    say (R"({"session":"b","state":"working"})");
    say (R"({"session":"b","state":"off"})");
    say (R"({"session":"a","state":"done"})");
    check (b.show (t).state == AiShow::done, "Done");
    say (R"({"session":"a","state":"working","helper":true})");
    check (b.show (t).state == AiShow::done, "A helper does not bring the work back");
    t += 601;
    check (b.show (t).state == AiShow::none, "Rest after ten minutes");
    say (R"({"session":"a","state":"working","new":true})");
    t += 1801;
    check (b.show (t).state == AiShow::none, "A crash does not work forever");
    say (R"({"session":"a","state":"waiting","at":1800009000})");
    say (R"({"session":"a","state":"working","at":1800008000})");
    check (b.show (t).state == AiShow::waiting, "Late news do not count");
    b.tell (juce::JSON::parse (R"({"session":"a","cache_total":3600,"cache_until":)" + juce::String ((juce::int64) t + 1200) + "}"), t);
    check (std::abs (b.show (t).cacheLeft - 1200) < 2 && b.show (t + 5000).cacheLeft == 0, "The cache runs out by itself");
    say (R"({"session":"a","tokens":890000})");
    check (b.show (t).chatFullAge < 0, "Not full yet");
    say (R"({"session":"a","tokens":910000})");
    t += 2;
    say (R"({"session":"a","tokens":920000})");
    check (std::abs (b.show (t).chatFullAge - 2) < 0.1, "The full chat is told once");
    b.tell (juce::JSON::parse (R"({"session":"a","five_hours":{"percent":41.6,"resets":)" + juce::String ((juce::int64) t + 900) + "}}"), t);
    check (b.show (t).fiveHours.percent == 42 && ! b.show (t).fiveHours.old && b.show (t + 700).fiveHours.old && b.show (t + 901).fiveHours.percent < 0, "Limits get old and start again");
    say (R"({"session":"a","state":"off","ended":true,"at":1800009500})");
    check (b.show (t).chat < 0, "A closed chat has no size");
    say (R"({"session":"p","state":"working","new":true})");
    t += 60;
    say (R"({"session":"p","state":"pending"})");
    check (b.show (t).state == AiShow::pending && ! drawAiAlert (f0, b.show (t), 0), "Answered, but something still runs: no alert");
    check (b.show (t).tasks == 0, "Number of tasks not known");
    say (R"({"session":"p","state":"pending","tasks":2})");
    check (b.show (t).tasks == 2, "Number of tasks");
    t += 1700;
    say (R"({"session":"p","state":"working","helper":true})");
    check (b.show (t).tasks == 2, "A helper does not change the number");
    check (b.show (t + 200).state == AiShow::pending && b.show (t + 1801).state == AiShow::none, "A helper keeps it pending, silence ends it");
    say (R"({"session":"p","state":"working"})");
    check (std::abs (b.show (t).age - 1760) < 1, "The time goes on when it wakes up");
    say (R"({"session":"p","state":"done"})");
    check (b.show (t).state == AiShow::done && drawAiAlert (f0, b.show (t), 0), "Then really done");
    for (int i = 0; i < 200; ++i) say ("{\"session\":\"x" + juce::String (i) + "\",\"state\":\"done\"}");
    check (b.show (t).state == AiShow::done, "Many sessions");
    Frame f;
    AiShow quiet;
    quiet.state = AiShow::working;
    check (! drawAiAlert (f, quiet, 0), "Working is no alert");
    quiet.state = AiShow::waiting;
    check (drawAiAlert (f, quiet, 0) && ! (f == Frame {}), "Waiting is");
}

// Pictures of every view, for the README and for a visual check.
static void render (const juce::File& file)
{
    const auto& g = genres()[0];
    Analyzer a;
    a.prepare (48000);
    juce::Random rnd (4);
    std::vector<float> l (96000), r (96000);
    float lp[2] {}, lp2[2] {};
    for (size_t i = 0; i < l.size(); ++i)
    {
        const auto t = (double) i / 48000;
        const auto kick = 0.45 * std::sin (juce::MathConstants<double>::twoPi * 55 * t) * std::exp (-6 * std::fmod (t, 0.48));
        float* out[] { &l[i], &r[i] };
        for (int c = 0; c < 2; ++c)
        {
            const float n = rnd.nextFloat() * 2 - 1;
            lp[c] += 0.05f * (n - lp[c]);
            lp2[c] += 0.4f * (n - lp2[c]);
            *out[c] = (float) kick + 0.5f * lp[c] + (c ? 0.05f : 0.08f) * lp2[c] + 0.03f * n;
        }
    }
    a.process (l.data(), r.data(), (int) l.size());
    Show show;
    show.beat = { 4.5, 150, 1 };
    show.text = makeText ("TECHNO");
    show.scroll = false;
    StereoField field;
    field.prepare (48000);
    field.process (l.data(), r.data(), (int) l.size());
    show.stereo = &field;
    show.numbers = { -0.3, -8.1, 7.8, -14.2 };
    show.now = { 21, 48, 40, 3, 23, 11 };
    show.timer = 3845;
    show.timing = show.counting = true;
    show.left = 272;
    show.weather = sampleWeather (Sky::partly, 15);
    show.clock = 1.7;
    show.ai = { AiShow::working, 227, "CLAUDE", "STUDIO LED", 60, 1440, 3600, { 60, false, "21:30" }, { 36, false, "09:00" } };
    static_cast<PrintData&> (show.printer) = { PrintData::printing, "VASE", 45, 80, 220, 60 };
    std::vector<Frame> frames;
    for (int v = 0; v < numViews; ++v)
    {
        Frame f;
        ViewRenderer().draw (f, 0, W, (View) v, a, g, 0, 0.03, show);
        frames.push_back (f);
    }
    for (auto [x, y] : { std::pair { View::balance, View::meter }, { View::balance, View::spectrum }, { View::amber, View::ice } })
    {
        Frame f;
        ViewRenderer().draw (f, 0, W / 2, x, a, g, 0, 0.03);
        ViewRenderer().draw (f, W / 2, W / 2, y, a, g, 0, 0.03);
        frames.push_back (f);
    }
    for (int v : { 10, 11, 12, 13, 6, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28 })
    {
        Frame f;
        auto half = show;
        half.timer = 754;
        ViewRenderer().draw (f, 0, W / 2, (View) v, a, g, 0, 0.03, half);
        half.sign = 2;
        ViewRenderer().draw (f, W / 2, W / 2, v == 11 ? View::onAir : v > 14 || v == 6 ? (View) v : View::countdown, a, g, 0, 0.03, half);
        frames.push_back (f);
    }
    for (int sky = 0; sky < 9; ++sky)
    {
        Frame f;
        show.weather = sampleWeather ((Sky) sky, sky * 6 - 12);
        drawWeather (f, 0, W, show);
        frames.push_back (f);
    }
    for (int page : { 1, 2 }) for (int w : { 64, 32 }) { Frame f; show.forecast = page; drawWeather (f, 0, w, show); if (w == 32) drawWeather (f, 32, 32, show); frames.push_back (f); }
    for (int sign : { 1, 2 }) { Frame f; drawSign (f, 0, W, sign); frames.push_back (f); }
    for (int state = 0; state < 8; ++state)
        for (int w : { 64, 32 })
        {
            Frame f;
            auto s = show.ai;
            s.state = (AiShow::State) state;
            s.age = 2;
            drawAiStatus (f, 0, w, s, 1.7);
            if (w == 32) { s.turnText = "TOCCA A TE"; s.doneText = "FATTO"; s.errorText = "ERRORE"; s.limitText = "LIMITE"; s.compactText = "RIASSUMO"; s.pendingText = "IN ATTESA"; drawAiStatus (f, 32, 32, s, 1.7); }
            frames.push_back (f);
        }
    for (auto [state, age, left] : { std::tuple { 0, 1.0, 0 }, { 1, 1.0, 0 }, { 1, 6.0, 0 }, { 2, 1.0, 0 }, { 2, 5.0, 0 }, { 3, 8.0, 754 }, { 3, 15.0, 80 }, { 3, 20.0, 80 }, { 4, 1.0, 0 }, { 4, 5.0, 0 }, { 5, 1.0, 0 }, { 6, 1.0, 0 }, { 7, 1.0, 0 } })
        for (int w : { 64, 32 })
        {
            Frame f;
            auto s = show.printer;
            s.state = (PrintData::State) state;
            s.age = age;
            s.left = left;
            drawPrinter (f, 0, w, s, 1.7);
            if (w == 32) { s.nameText = "STAMPANTE"; s.readyText = "PRONTA"; s.prepareText = "PREPARO"; s.pausedText = "IN PAUSA"; s.doneText = "FATTO"; s.stoppedText = "FERMATA"; s.errorText = "ERRORE"; s.percent = 100; drawPrinter (f, 32, 32, s, 1.7); }
            frames.push_back (f);
        }
    for (int n : { 1, 2, 12 })
        for (int w : { 64, 32 })
        {
            Frame f;
            auto s = show.ai;
            s.state = AiShow::pending;
            s.tasks = n;
            s.pendingText = "IN ATTESA"; s.taskText = "LAVORO"; s.tasksText = "LAVORI";
            drawAiStatus (f, 0, w, s, 1.7);
            if (w == 32) { s.pendingText = "PENDING"; s.taskText = "TASK"; s.tasksText = "TASKS"; drawAiStatus (f, 32, 32, s, 3); }
            frames.push_back (f);
        }
    for (auto* name : { "CHATGPT", "PERPLEXITY", "GEMINI" }) { Frame f; auto s = show.ai; s.name = name; s.age = 754; drawAiStatus (f, 0, W, s, 4); frames.push_back (f); }
    { Frame f; AiShow s; drawAiUsage (f, 0, W, s); frames.push_back (f); f = {}; drawAiChat (f, 0, 32, s); drawAiCache (f, 32, 32, s, 0); frames.push_back (f); }
    { Frame f; auto s = show.ai; s.chatFullAge = 1; s.fullText = "CHAT PIENA"; drawAiAlert (f, s, 0); frames.push_back (f); f = {}; s = show.ai; s.fiveHours.percent = 100; s.sevenDays = { 75, true, "09:00" }; drawAiUsage (f, 0, W, s); frames.push_back (f); }
    for (LearnShow step : { LearnShow { LearnShow::listening, 0.1 }, LearnShow { LearnShow::listening, 9, 12 }, LearnShow { LearnShow::listening, 90, 84 },
                         LearnShow { LearnShow::files, 9, 0, 2, 10 }, LearnShow { LearnShow::ready, 1 }, LearnShow { LearnShow::failed, 1 } })
    { Frame f; drawLearn (f, step); frames.push_back (f); }
    { auto f = frames[0]; drawClip (f); frames.push_back (f); }
    const int s = 9, gap = 18, cols = 3, rows = ((int) frames.size() + cols - 1) / cols;
    juce::Image img (juce::Image::RGB, cols * (W * s + gap) + gap, rows * (H * s + gap) + gap, true, juce::SoftwareImageType());
    juce::Graphics gr (img);
    gr.fillAll (juce::Colour (0xff15191e));
    for (size_t i = 0; i < frames.size(); ++i)
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
            {
                const auto c = frames[i].get (x, y);
                gr.setColour (c == Rgb {} ? juce::Colour (0xff0c1013) : juce::Colour (c.r, c.g, c.b));
                gr.fillRect (gap + ((int) i % cols) * (W * s + gap) + x * s, gap + ((int) i / cols) * (H * s + gap) + y * s, s - 1, s - 1);
            }
    file.deleteFile();
    juce::FileOutputStream os (file);
    juce::PNGImageFormat().writeImageToStream (img, os);
}

// Raw RGB pictures of every view at 150 BPM, 25 per second: used to make the animation in the README.
static void demo (const juce::File& file)
{
    const auto x = loop (150, 12, 0);
    Analyzer a;
    a.prepare (48000);
    std::vector<ViewRenderer> r ((size_t) numViews);
    Show show;
    show.text = makeText ("STUDIO LED");
    Loudness loud;
    loud.prepare (48000);
    StereoField field;
    field.prepare (48000);
    field.setReference (show.vuReference);
    show.stereo = &field;
    juce::Random rnd (9);
    file.deleteFile();
    juce::FileOutputStream out (file);
    for (int i = 0; i < 280; ++i)
    {
        a.process (x.data() + i * 1920, x.data() + i * 1920, 1920);
        show.beat = { i * 0.04 * 150 / 60, 150, 1 };
        loud.process (x.data() + i * 1920, x.data() + i * 1920, 1920);
        show.numbers = loud.numbers (false);
        std::vector<float> sl (1920), sr (1920);
        for (size_t k = 0; k < sl.size(); ++k)
        {
            const float v = x[(size_t) i * 1920 + k], m = 0.25f * (rnd.nextFloat() - 0.5f), s = 0.3f * (rnd.nextFloat() - 0.5f);
            sl[k] = v + m + s;
            sr[k] = v + m - s;
        }
        field.process (sl.data(), sr.data(), 1920);
        show.clock = i * 0.04;
        show.weather = sampleWeather (Sky::rain, 9);
        show.now = { 21, 48, 30 + i / 25 % 30, 3, 23, 11 };
        show.left = 16 - i * 0.04;
        show.total = 20;
        show.counting = true;
        for (int v = 0; v < numViews; ++v)
        {
            Frame f;
            r[(size_t) v].draw (f, 0, W, (View) v, a, genres()[0], 0, 0.04, show);
            if (i >= 80) out.write (f.px.data(), sizeof (f.px));
        }
    }
}

// The same for the AI views: one question from start to end, ten pictures per second. Status, chat, cache and usage in turn.
static void demoAi (const juce::File& file)
{
    file.deleteFile();
    juce::FileOutputStream out (file);
    for (int i = 0; i < 170; ++i)
    {
        const double t = i / 10.0;
        AiShow s;
        s.name = "CLAUDE";
        auto now = [&] (AiShow::State state, double since, int tasks = 0) { s.state = state; s.age = t - since; s.tasks = tasks; };
        if (t < 4)         now (AiShow::working, -221);
        else if (t < 6.5)  now (AiShow::waiting, 4);
        else if (t < 9)    now (AiShow::working, -221);
        else if (t < 11.5) now (AiShow::pending, 9, 2);
        else if (t < 14)   now (AiShow::pending, 9, 1);
        else               now (AiShow::done, 14);
        s.chat = 62 + (int) (t * 0.7);
        s.cacheLeft = 3300 - t;
        s.fiveHours = { 41 + (int) (t / 6), false, "21:30" };
        s.sevenDays = { 23, false, "09:00" };
        for (int v = 0; v < 4; ++v)
        {
            Frame f;
            if (v == 0) drawAiStatus (f, 0, W, s, t); else if (v == 1) drawAiChat (f, 0, W, s); else if (v == 2) drawAiCache (f, 0, W, s, t); else drawAiUsage (f, 0, W, s);
            out.write (f.px.data(), sizeof (f.px));
        }
    }
}

// The Printer view for the README: one whole print, made up.
static void demoPrinter (const juce::File& file)
{
    file.deleteFile();
    juce::FileOutputStream out (file);
    for (int i = 0; i < 230; ++i)
    {
        const double t = i / 10.0;
        PrintShow s;
        s.project = "VASE";
        s.nozzle = 220;
        s.bed = 60;
        s.percent = 45;
        s.left = 80;
        if (t < 3)         { s.state = PrintData::preparing; s.age = t; }
        else if (t < 7)    { s.state = PrintData::printing; s.age = t - 3; }
        else if (t < 16.2) { s.state = PrintData::printing; s.age = 14 + t - 7; }
        else if (t < 19)   { s.state = PrintData::paused; s.age = t - 16.2; }
        else               { s.state = PrintData::finished; s.age = t - 19; }
        Frame f;
        drawPrinter (f, 0, W, s, t);
        out.write (f.px.data(), sizeof (f.px));
    }
}

// Needs a real panel: draws a moving bar for a few seconds.
static void panel (int seconds)
{
    PanelLink link;
    link.start();
    link.setEnabled (true);
    const auto end = juce::Time::getMillisecondCounter() + (std::uint32_t) seconds * 1000u;
    auto last = PanelStatus::off;
    for (int i = 0; juce::Time::getMillisecondCounter() < end; ++i)
    {
        Frame f;
        for (int y = 0; y < H; ++y) f.hline (i % W, y, 4, { 0, 90, 50 });
        link.setFrame (f);
        if (link.status() == PanelStatus::chooseOne && ! link.devices().empty()) link.setPreferred (link.devices().front().address);
        if (link.status() != last) { last = link.status(); std::cout << "status " << (int) last << " " << link.lastError() << std::endl; }
        juce::Thread::sleep (30);
    }
    std::cout << "frames confirmed: " << link.framesSent() << std::endl;
}

int windowTests (const juce::File& folder);

int remoteTests (const juce::File& folder);
int trayTests (const juce::File&);

int main (int argc, char** argv)
{
    const juce::String mode (argc > 1 ? argv[1] : "");
    const auto file = [&] { return juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[2])); };
    if (mode == "--render" && argc > 2) { render (file()); return 0; }
    if (mode == "--window" && argc > 2) { juce::ScopedJuceInitialiser_GUI gui; return windowTests (file()); }
    if (mode == "--tray" && argc > 2) { juce::ScopedJuceInitialiser_GUI gui; return trayTests (file()); }
    if (mode == "--remote" && argc > 2) { juce::ScopedJuceInitialiser_GUI gui; return remoteTests (file()); }
    if (mode == "--weather" && argc > 2)                   // asks the real service, to see that it still answers the same way
    {
        WeatherService s;
        s.setCity (juce::URL::removeEscapeChars (argv[2]), "en");
        s.setWanted (true);
        for (int i = 0; i < 200 && s.status() == WeatherService::Status::loading; ++i) juce::Thread::sleep (100);
        const auto w = s.latest();
        std::cout << (int) s.status() << " " << s.place() << " " << w.temperature << " sky " << (int) w.sky << " next " << w.hours[0].label << "h " << w.hours[0].temperature << std::endl;
        return w.known ? 0 : 1;
    }
    if (mode == "--printer" && argc > 2) return printerLive (argv[2]);
    if (mode == "--demo" && argc > 2) { demo (file()); return 0; }
    if (mode == "--demo-printer" && argc > 2) { demoPrinter (file()); return 0; }
    if (mode == "--demo-ai" && argc > 2) { demoAi (file()); return 0; }
    if (mode == "--beat" && argc > 2)                      // follows a real track, one line every ten seconds
    {
        juce::AudioFormatManager m;
        m.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (m.createReaderFor (file()));
        if (r == nullptr) return 1;
        BeatTracker t;
        t.prepare (r->sampleRate);
        const int step = (int) r->sampleRate / 40;
        juce::AudioBuffer<float> b (2, step);
        for (int i = 0; (juce::int64) i * step < r->lengthInSamples; ++i)
        {
            r->read (&b, 0, step, (juce::int64) i * step, true, true);
            t.process (b.getReadPointer (0), b.getReadPointer (1), step);
            if (i % 400 == 399) std::cout << i / 40 + 1 << " " << t.bpm() << " " << t.beats() << " " << t.confidence() << " " << t.hasKick() << "\n";
        }
        return 0;
    }
    if (mode == "--panel") { panel (argc > 2 ? juce::String (argv[2]).getIntValue() : 20); return 0; }
    if (mode == "--learn" && argc > 2)                     // prints the target of a file or folder
    {
        FileLearner l;
        l.start (FileLearner::audioFiles ({ file().getFullPathName() }));
        while (l.isBusy()) juce::Thread::sleep (50);
        const auto g = makeTarget (l.result());
        std::cout << l.result().size() << " of " << l.total() << " tracks:";
        for (size_t i = 0; i < 4; ++i) std::cout << "  " << g.target[i] << " +-" << g.tolerance[i];
        std::cout << "\n";
        return 0;
    }
    tests();
    beatTests();
    learnTests();
    numberTests();
    stereoTests();
    markTests();
    guardTests();
    presetTests();
    weatherTests();
    sceneTests();
    aiTests();
    printerTests();
    std::cout << (failures ? "FAILED\n" : "ALL OK\n");
    return failures;
}
