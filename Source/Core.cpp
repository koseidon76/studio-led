#include "Core.h"
#include "Presets.h"
#include <algorithm>
#include <cmath>

namespace led
{
Frame Frame::dimmed (int percent) const
{
    Frame out;
    auto f = [percent] (std::uint8_t v) { return (std::uint8_t) ((v * percent + 50) / 100); };
    for (size_t i = 0; i < px.size(); ++i) out.px[i] = { f (px[i].r), f (px[i].g), f (px[i].b) };
    return out;
}

//==============================================================================
static std::uint32_t crc32 (const std::uint8_t* d, size_t n)
{
    std::uint32_t c = 0xffffffffu;
    for (size_t i = 0; i < n; ++i)
    {
        c ^= d[i];
        for (int k = 0; k < 8; ++k) c = (c & 1u) ? 0xedb88320u ^ (c >> 1) : c >> 1;
    }
    return ~c;
}

using Bytes = std::vector<std::uint8_t>;
static void be32 (Bytes& o, std::uint32_t v) { for (int s = 24; s >= 0; s -= 8) o.push_back ((std::uint8_t) (v >> s)); }
static void le32 (Bytes& o, std::uint32_t v) { for (int s = 0; s < 32; s += 8) o.push_back ((std::uint8_t) (v >> s)); }

static void chunk (Bytes& out, const char* type, const Bytes& body)
{
    be32 (out, (std::uint32_t) body.size());
    const auto start = out.size();
    out.insert (out.end(), type, type + 4);
    out.insert (out.end(), body.begin(), body.end());
    be32 (out, crc32 (out.data() + start, out.size() - start));
}

Bytes encodePng (const Frame& f)
{
    juce::MemoryOutputStream packed;
    {
        juce::GZIPCompressorOutputStream z (packed, 9);
        for (int y = 0; y < H; ++y)
        {
            z.writeByte (0);
            for (int x = 0; x < W; ++x)
            {
                const auto c = f.get (x, y);
                const std::uint8_t rgb[] { c.r, c.g, c.b };
                z.write (rgb, 3);
            }
        }
    }
    Bytes out { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
    Bytes head;
    be32 (head, W);
    be32 (head, H);
    head.insert (head.end(), { 8, 2, 0, 0, 0 });
    chunk (out, "IHDR", head);
    auto* p = static_cast<const std::uint8_t*> (packed.getData());
    chunk (out, "IDAT", Bytes (p, p + packed.getDataSize()));
    chunk (out, "IEND", {});
    return out;
}

Bytes makePacket (const Frame& f)
{
    const auto png = encodePng (f);
    const auto total = (std::uint16_t) (15 + png.size());
    Bytes out { (std::uint8_t) total, (std::uint8_t) (total >> 8), 2, 0, 0 };
    le32 (out, (std::uint32_t) png.size());
    le32 (out, crc32 (png.data(), png.size()));
    out.push_back (0);
    out.push_back (101);
    out.insert (out.end(), png.begin(), png.end());
    return out;
}

//==============================================================================
// Provisional values: estimates, with the club genres corrected after listening side by side with
// another analyzer. "Learn" in the plugin replaces them with averages of real tracks.
const std::vector<Genre>& genres()
{
    static const std::vector<Genre> list {
        { "House",       { 0, -10.0f, -17.0f, -21.5f }, { 1.5f, 2.0f, 1.5f, 1.75f } },
        { "Tech House",  { 0, -11.0f, -17.0f, -21.0f }, { 1.5f, 2.0f, 1.5f, 1.75f } },
        { "Techno",      { 0, -11.5f, -19.0f, -23.5f }, { 1.5f, 2.0f, 2.0f, 2.0f } },
        { "EDM",         { 0,  -7.0f, -13.5f, -18.5f }, { 1.5f, 2.0f, 1.5f, 1.75f } },
        { "Drum & Bass", { 0,  -7.5f, -14.5f, -19.5f }, { 1.5f, 2.0f, 1.5f, 1.75f } },
        { "Dubstep",     { 0,  -6.0f, -13.0f, -19.0f }, { 1.75f, 2.0f, 1.75f, 1.75f } },
        { "Hard Techno", { 0,  -9.0f, -16.0f, -20.5f }, { 1.5f, 2.0f, 1.75f, 2.0f } },
        { "Schranz",     { 0,  -9.0f, -15.0f, -20.0f }, { 1.5f, 2.0f, 2.0f, 2.0f } },
        { "Hip Hop",     { 0,  -8.0f, -16.0f, -22.0f }, { 1.75f, 2.0f, 2.0f, 2.0f } },
        { "Trap",        { 0, -10.0f, -17.0f, -22.0f }, { 1.75f, 2.0f, 2.0f, 2.0f } },
        { "Pop",         { 0,  -4.0f, -11.5f, -19.0f }, { 1.5f, 1.75f, 1.75f, 2.0f } },
        { "Rock",        { 0,  -1.5f,  -9.0f, -18.0f }, { 1.75f, 1.75f, 1.75f, 2.25f } },
        { "Metal",       { 0,  -2.0f,  -8.0f, -17.0f }, { 1.75f, 1.75f, 1.75f, 2.25f } },
        { "Lo-Fi",       { 0,  -5.0f, -16.0f, -27.0f }, { 2.0f, 2.0f, 2.25f, 2.75f } },
    };
    return list;
}

//==============================================================================
void Analyzer::prepare (double sampleRate)
{
    sr = sampleRate;
    const int order = sr > 150000 ? 14 : sr > 75000 ? 13 : 12;
    size = 1 << order;
    hop = size / 4;
    fft = std::make_unique<juce::dsp::FFT> (order);
    window.resize ((size_t) size);
    windowSum = 0;
    for (int i = 0; i < size; ++i)
    {
        window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (size - 1));
        windowSum += window[(size_t) i];
    }
    work.assign ((size_t) size * 2, 0);
    for (auto& r : ring) r.assign ((size_t) size, 0);
    spec.assign ((size_t) size / 2 + 1, 0);
    pos = sinceLast = 0;
    silence();
    balanceValid = false;
    blocks.clear();
    block = {};
    inBlock = 0;
}

void Analyzer::silence()
{
    std::fill (spec.begin(), spec.end(), 0.0);
    for (auto& r : ring) std::fill (r.begin(), r.end(), 0.0f);
    level = hold = { -100, -100 };
    levelWait = holdWait = {};
}

void Analyzer::process (const float* left, const float* right, int n)
{
    if (sr <= 0) return;
    const float* in[] { left, right };

    // Meters: instant attack, short hold, then a steady fall. Work in small steps for smooth motion.
    for (int start = 0; start < n; start += 256)
    {
        const int len = juce::jmin (256, n - start);
        const double dt = len / sr;
        for (size_t c = 0; c < 2; ++c)
        {
            float top = 0;
            for (int i = 0; i < len; ++i)
            {
                const auto v = std::abs (in[c][start + i]);
                if (std::isfinite (v)) top = juce::jmax (top, v);
            }
            const auto db = juce::Decibels::gainToDecibels (top, -100.0f);
            if (db >= level[c]) { level[c] = db; levelWait[c] = 0.08; }
            else if ((levelWait[c] -= dt) < 0) level[c] = juce::jmax (db, level[c] - (float) (26 * dt));
            if (db >= hold[c]) { hold[c] = db; holdWait[c] = 2.0; }
            else if ((holdWait[c] -= dt) < 0) hold[c] = juce::jmax (level[c], hold[c] - (float) (20 * dt));
        }
    }

    for (int i = 0; i < n; ++i)
    {
        for (size_t c = 0; c < 2; ++c) ring[c][(size_t) pos] = std::isfinite (in[c][i]) ? in[c][i] : 0.0f;
        pos = (pos + 1) % size;
        if (++sinceLast >= hop) { sinceLast = 0; transform(); }
    }
}

void Analyzer::transform()
{
    // Power is averaged after the FFT, so opposite-phase stereo stays visible.
    std::fill (spec.begin(), spec.end(), 0.0);
    const double scale = 0.5 * 4.0 / (windowSum * windowSum * 1.5);
    for (auto& r : ring)
    {
        for (int i = 0; i < size; ++i)
            work[(size_t) i] = r[(size_t) ((pos + i) % size)] * window[(size_t) i];
        std::fill (work.begin() + size, work.end(), 0.0f);
        fft->performFrequencyOnlyForwardTransform (work.data(), true);
        for (size_t i = 0; i < spec.size(); ++i) spec[i] += (double) work[i] * work[i] * scale;
    }

    std::array<double, 4> now;
    double total = 0;
    for (size_t b = 0; b < 4; ++b) total += now[b] = energy (balanceEdges[b], balanceEdges[b + 1]);
    if (total < 1.0e-6) return;                            // below about -60 dB: keep the last picture
    const double k = balanceValid ? 1.0 - std::exp (-(hop / sr) / balanceSeconds) : 1.0;
    for (size_t b = 0; b < 4; ++b) average[b] += k * (now[b] - average[b]);
    balanceValid = true;

    for (size_t b = 0; b < 4; ++b) block[b] += now[b];
    if (++inBlock * hop >= sr)
    {
        if (blocks.size() < 7200) blocks.push_back (block);
        block = {};
        inBlock = 0;
    }
}

double Analyzer::energy (double lo, double hi) const
{
    const int last = size / 2 + 1;
    const int a = juce::jlimit (1, last - 1, juce::roundToInt (lo * size / sr));
    const int b = juce::jlimit (a + 1, last, juce::roundToInt (hi * size / sr));
    double sum = 0;
    for (int i = a; i < b; ++i) sum += spec[(size_t) i];
    return sum;
}

std::vector<double> Analyzer::bandsDb (int n) const
{
    std::vector<double> out ((size_t) n, -140.0);
    if (sr <= 0) return out;
    const double ratio = std::pow (19600.0 / 25.0, 1.0 / n);
    double lo = 25;
    for (auto& v : out) { v = 10 * std::log10 (energy (lo, lo * ratio) + 1e-14); lo *= ratio; }
    return out;
}

std::array<double, 4> Analyzer::balanceDb() const
{
    std::array<double, 4> out;
    for (size_t b = 0; b < 4; ++b) out[b] = 10 * std::log10 (average[b] + 1e-14);
    return out;
}

std::array<double, 4> balanceDeviation (const std::array<double, 4>& db, const Genre& g)
{
    std::array<double, 4> d;
    for (size_t b = 0; b < 4; ++b) d[b] = db[b] - g.target[b];
    auto s = d;
    std::sort (s.begin(), s.end());
    const double middle = (s[1] + s[2]) / 2;
    for (auto& v : d) v -= middle;
    return d;
}

//==============================================================================
void recolour (Frame& f, int x0, int w, Rgb to)
{
    for (int y = 0; y < H; ++y)
        for (int x = x0; x < x0 + w; ++x)
        {
            const auto c = f.get (x, y);
            const int high = juce::jmax (c.r, c.g, c.b), low = juce::jmin (c.r, c.g, c.b);
            auto mix = [&] (int t) { return (std::uint8_t) (low + (high - low) * t / 255); };
            f.set (x, y, { mix (to.r), mix (to.g), mix (to.b) });
        }
}

void ViewRenderer::draw (Frame& f, int x0, int w, View v, const Analyzer& a, const Genre& g, float gain, double dt, const Show& given)
{
    Show show = given;
    show.beat.beats *= show.motion;
    switch (v)
    {
        case View::balance: drawBalance (f, x0, w, a, g, show.clock); break;
        case View::meter:   drawMeter (f, x0, w, a); break;
        case View::dancers: drawDancers (f, x0, w, show.beat); break;
        case View::crowd:   drawCrowd (f, x0, w, show.beat); break;
        case View::metal:   drawMetal (f, x0, w, show.beat); break;
        case View::text:    drawText (f, x0, w, show, dt); break;
        case View::hologram: drawHologram (f, show.beat, show.turned); break;
        case View::numbers:   drawNumbers (f, x0, w, show.numbers); break;
        case View::onAir:     drawSign (f, x0, w, show.sign); break;
        case View::clock:     drawClock (f, x0, w, show.now); break;
        case View::timer:     drawTimer (f, x0, w, show.timer, show.timing); break;
        case View::countdown: drawCountdown (f, x0, w, show.left, show.total, show.counting); break;
        case View::lufs:      drawLufs (f, x0, w, show.numbers); break;
        case View::weather:   drawWeather (f, x0, w, show); break;
        case View::lights:    drawLights (f, x0, w, show.beat); break;
        case View::dj:        drawDJ (f, x0, w, show.beat); break;
        case View::console:   drawConsole (f, x0, w, show.beat); break;
        case View::animation: (show.animation ? *show.animation : heart()).draw (f, x0, w, show.beat.beats, show.clock * show.motion); break;
        case View::stereo:    if (show.stereo) drawStereo (f, x0, w, *show.stereo); break;
        case View::mono:      if (show.stereo) drawCorrelator (f, x0, w, *show.stereo); break;
        case View::vu:        if (show.stereo) drawVU (f, x0, w, *show.stereo, show.vuReference); break;
        case View::aiStatus:  drawAiStatus (f, x0, w, show.ai, show.clock); break;
        case View::aiChat:    drawAiChat (f, x0, w, show.ai); break;
        case View::aiCache:   drawAiCache (f, x0, w, show.ai, show.clock); break;
        case View::aiUsage:   drawAiUsage (f, x0, w, show.ai); break;
        case View::printer:   drawPrinter (f, x0, w, show.printer, show.clock); break;
        case View::spectrum:
        case View::amber:
        case View::ice:     drawBars (f, x0, w, v, a, gain, dt); break;
    }
    if (show.tint > 0 && hasTint (v)) recolour (f, x0, w, textColours[(size_t) juce::jlimit (1, 8, show.tint + 1)]);
}

void ViewRenderer::drawBalance (Frame& f, int x0, int w, const Analyzer& a, const Genre& g, double clock)
{
    const int block = w / 4;
    const auto dev = a.hasBalance() ? balanceDeviation (a.balanceDb(), g) : std::array<double, 4> {};
    auto row = [] (double db) { return juce::jlimit (0, H - 1, (int) std::floor (H / 2 - 2 * db)); };  // half a dB per LED

    for (int b = 0; b < 4; ++b)
    {
        const double tol = g.tolerance[(size_t) b];
        const int x = x0 + b * block, top = row (tol), bottom = row (-tol);
        for (int y = top; y <= bottom; ++y)
            f.hline (x, y, block - 1, y == top || y == bottom ? Rgb { 0, 190, 95 } : Rgb { 0, 85, 45 });
        if (! a.hasBalance()) continue;
        const double d = dev[(size_t) b];
        const Rgb c = d > tol ? Rgb { 255, 30, 10 } : d < -tol ? Rgb { 40, 90, 255 } : Rgb { 255, 255, 255 };
        if (std::abs (d) <= 4 || std::fmod (clock, 0.5) < 0.35) f.hline (x, row (d), block - 1, c);   // far off: it blinks
    }
}

void ViewRenderer::drawMeter (Frame& f, int x0, int w, const Analyzer& a)
{
    auto column = [w] (float db) { return juce::jlimit (0, w, juce::roundToInt ((db + 36.0f) / 36.0f * (float) w)); };
    const int yellow = column (-12.0f), red = column (-3.0f);
    for (int c = 0; c < 2; ++c)
    {
        const int y0 = c == 0 ? 1 : 9, n = column (a.levelDb (c)), p = column (a.holdDb (c));
        for (int x = 0; x < w; ++x)
        {
            Rgb col;
            if (x < n) col = x >= red ? Rgb { 255, 30, 5 } : x >= yellow ? Rgb { 255, 205, 0 } : Rgb { 0, 205, 65 };
            if (p > 1 && (x == p - 1 || x == p - 2) && x >= n) col = x >= red ? Rgb { 255, 90, 60 } : Rgb { 235, 255, 235 };
            for (int y = 0; y < 6; ++y) f.set (x0 + x, y0 + y, col);
        }
    }
}

void ViewRenderer::drawBars (Frame& f, int x0, int w, View v, const Analyzer& a, float gain, double dt)
{
    const int barW = v == View::amber || w <= 32 ? 2 : 4;
    const auto n = (size_t) (w / barW);
    if (bar.size() != n) { bar.assign (n, 0); peak.assign (n, 0); wait.assign (n, 0); }
    auto db = a.bandsDb ((int) n);
    for (size_t i = 0; i < n; ++i)                         // music falls towards the highs: 1.5 dB per octave evens it out
        db[i] += 1.5 * std::log2 (25 * std::pow (19600.0 / 25, (i + 0.5) / n) / 1000);

    for (size_t i = 0; i < n; ++i)
    {
        const double target = juce::jlimit (0.0, 16.0, (db[i] + 54 + gain) / 3);
        bar[i] = juce::jmax (target, bar[i] - dt * 29);
        if (target > 0 && target >= peak[i]) { peak[i] = target; wait[i] = 1.0; }
        else if ((wait[i] -= dt) < 0) peak[i] = juce::jmax (target, peak[i] - dt * 13);

        const int x = x0 + (int) i * barW, h = juce::roundToInt (bar[i]), p = juce::roundToInt (peak[i]);
        for (int j = 0; j < h; ++j)
        {
            Rgb c { 6, (std::uint8_t) (155 + j * 6), 214 };
            if (v == View::spectrum) c = j < 10 ? Rgb { 8, 214, 78 } : j < 13 ? Rgb { 255, 190, 0 } : Rgb { 255, 36, 6 };
            if (v == View::amber)    c = { 255, (std::uint8_t) (80 + j * 6), 5 };
            f.hline (x, H - 1 - j, barW - 1, c);
        }
        if (p > h)
            f.hline (x, H - p, barW - 1, v == View::spectrum ? Rgb { 238, 255, 140 } : v == View::amber ? Rgb { 255, 234, 80 } : Rgb { 220, 255, 255 });
    }
}
} // namespace led
