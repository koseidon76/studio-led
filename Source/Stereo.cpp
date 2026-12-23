// Stereo width, mono check and VU meter.
#include "Core.h"
#include <cmath>

namespace led
{
void StereoField::prepare (double sampleRate)
{
    const double keep = reference;
    *this = {};
    reference = keep;
    sr = sampleRate;
    decayEvery = juce::roundToInt (sr / 100);
}

void StereoField::silence()
{
    low = {};
    sums = {};
    average = {};
    cloud = {};
    loudest = 0;
    quick = {};
    for (auto& m : low3) m = { 1, 0, 0, m.ever };
    top = {};
}

void StereoField::resetMarks()
{
    low3 = {};
    top = {};
    peak = {};
}

double StereoField::peakDb (int ch) const { return juce::jmax (-100.0, 20 * std::log10 (peak[(size_t) ch] + 1e-9)); }

// Phase can fail for a moment only: a quick reading catches it and its mark stays long enough to be seen.
void StereoField::marks (double dt)
{
    for (size_t b = 0; b < 2; ++b)
    {
        auto& m = low3[b];
        const auto& s = quick[b];
        m.age += dt;
        m.alarm -= dt;
        if (s[1] + s[2] > 2e-5)                            // very quiet sound says nothing about phase
        {
            const double c = juce::jlimit (-1.0, 1.0, s[0] / std::sqrt (s[1] * s[2] + 1e-20));
            if (c <= m.value) { m.value = c; m.age = 0; }
            if (c < 0) m.alarm = 3;
            m.ever = juce::jmin (m.ever, c);
        }
        if (m.age > 3) m.value = juce::jmin (juce::jmax (m.value, correlation ((int) b)), m.value + 0.6 * dt);
    }
    for (size_t c = 0; c < 3; ++c)
    {
        auto& m = top[c];
        const double v = vuDb ((int) c);
        m.age += dt;
        m.lamp -= dt;
        if (v >= m.value) { m.value = v; m.age = 0; }
        else if (m.age > 2) m.value = juce::jmax (v, m.value - 6 * dt);
        if (v > reference) m.lamp = 2;
    }
}

void StereoField::process (const float* left, const float* right, int n)
{
    if (sr <= 0) return;
    const double slow = 1 - std::exp (-1 / (0.3 * sr)), needle = 1 - std::exp (-1 / (0.065 * sr));
    const double fast[] { 1 - std::exp (-1 / (0.05 * sr)), 1 - std::exp (-1 / (0.1 * sr)) };
    const double cut = 1 - std::exp (-juce::MathConstants<double>::twoPi * 200 / sr), weight = 48000 / sr;
    for (int i = 0; i < n; ++i)
    {
        const double l = std::isfinite (left[i]) ? left[i] : 0.0, r = std::isfinite (right[i]) ? right[i] : 0.0;
        const double in[] { l, r };
        for (size_t c = 0; c < 2; ++c)
        {
            low[c] += cut * (in[c] - low[c]);
            low[c + 2] += cut * (low[c] - low[c + 2]);
            average[c] += needle * (std::abs (in[c]) - average[c]);
            peak[c] = juce::jmax (peak[c], std::abs (in[c]));
        }
        const double pairs[2][2] { { l, r }, { low[2], low[3] } };
        for (size_t b = 0; b < 2; ++b)
        {
            const double x = pairs[b][0], y = pairs[b][1];
            sums[b][0] += slow * (x * y - sums[b][0]);
            sums[b][1] += slow * (x * x - sums[b][1]);
            sums[b][2] += slow * (y * y - sums[b][2]);
            quick[b][0] += fast[b] * (x * y - quick[b][0]);
            quick[b][1] += fast[b] * (x * x - quick[b][1]);
            quick[b][2] += fast[b] * (y * y - quick[b][2]);
        }

        // The cloud: up is what both sides share, sideways is what they do not.
        const double mid = (l + r) / 2, side = (r - l) / 2, size = std::sqrt (mid * mid + side * side);
        loudest = juce::jmax (loudest, size);
        if (size > 1e-4)
        {
            const int x = juce::roundToInt (25 + (mid < 0 ? -side : side) / loudest * 24), y = juce::roundToInt (15 - std::abs (mid) / loudest * 15);
            cloud[(size_t) (juce::jlimit (0, 15, y) * columns + juce::jlimit (0, columns - 1, x))] += (float) weight;
        }
        if (++sinceDecay >= decayEvery)
        {
            sinceDecay = 0;
            for (auto& v : cloud) v *= 0.96f;
            loudest *= 0.9962;
            marks (decayEvery / sr);
        }
    }
}

double StereoField::correlation (int band) const
{
    const auto& s = sums[(size_t) band];
    return juce::jlimit (-1.0, 1.0, s[0] / std::sqrt (s[1] * s[2] + 1e-20));
}

bool StereoField::hears (int band) const { return sums[(size_t) band][1] + sums[(size_t) band][2] > 1e-7; }

double StereoField::vuDb (int ch) const
{
    // Average of the rectified signal, scaled so that a sine shows its peak level.
    const double v = ch < 2 ? average[(size_t) ch] : (average[0] + average[1]) / 2;
    return juce::jmax (-100.0, 20 * std::log10 (v * juce::MathConstants<double>::halfPi + 1e-9));
}

//==============================================================================
namespace
{
const Rgb white { 255, 255, 255 };
Rgb judge (double c) { return c > 0.3 ? Rgb { 0, 215, 95 } : c >= 0 ? Rgb { 255, 200, 0 } : Rgb { 255, 30, 10 }; }
std::uint8_t byte (double v) { return (std::uint8_t) juce::jlimit (0, 255, juce::roundToInt (v)); }
}

// Only strong colours below: on the real panel dark LEDs look switched off.
void drawStereo (Frame& f, int x0, int w, const StereoField& s)
{
    const int cols = w >= W ? StereoField::columns : 31, centre = (cols - 1) / 2;
    auto dot = [&] (int x, int y, Rgb c) { if (x >= 0 && x < cols) f.set (x0 + x, y, c); };
    const Rgb guide { 255, 190, 0 };

    for (int y = 0; y < H; ++y)
    {
        std::array<double, 51> row {};
        for (int x = 0; x < StereoField::columns; ++x) row[(size_t) juce::roundToInt (x * (cols - 1) / 50.0)] += s.density (x, y);
        for (int x = 0; x < cols; ++x)
        {
            const double v = std::pow (std::log1p (row[(size_t) x]) / 5.2, 1.3);
            if (v > 0.18) dot (x, y, v > 0.72 ? Rgb { 210, 250, 255 } : v > 0.42 ? Rgb { 0, 170, 255 } : Rgb { 0, 70, 190 });
        }
    }
    for (int i = 0; i <= 90; ++i)                          // the edge
    {
        const double a = juce::degreesToRadians (i * 2.0);
        dot (juce::roundToInt (centre + centre * std::cos (a)), juce::roundToInt (15 - 15 * std::sin (a)), { 90, 100, 150 });
    }
    for (int y = 0; y < H; ++y) if (y % 4 < 2) dot (centre, y, guide);     // mono
    for (int h = 3; h < 11; ++h)                           // left only, right only
    {
        const int side = juce::roundToInt (h * (centre - 1) / 15.0);
        dot (centre - side, 15 - h, guide);
        dot (centre + side, 15 - h, guide);
    }
    if (w < W) return;

    for (int i = 0; i < 15; ++i)
    {
        if ("100100100100111"[i] == '1') dot (i % 3, i / 3, white);
        if ("110101110101101"[i] == '1') dot (48 + i % 3, i / 3, white);
    }
    for (int b = 0; b < 2; ++b)                            // correlation: everything, then the lows
    {
        const int x = x0 + 54 + b * 6;
        if (s.hears (b))
        {
            const double c = s.correlation (b), end = 8 - c * 8;
            for (int y = juce::roundToInt (juce::jmin (8.0, end)); y <= juce::jmin (15, juce::roundToInt (juce::jmax (8.0, end))); ++y) f.hline (x, y, 4, judge (c));
        }
        f.hline (x, 8, 4, white);
        if (s.hears (b)) f.hline (x, juce::jlimit (0, 15, juce::roundToInt (8 - s.worst (b) * 8)), 4, { 255, 190, 0 });
    }
}

void drawCorrelator (Frame& f, int x0, int w, const StereoField& s)
{
    const char* words[2][3] { { "010101111101101", "100100100100111", "100100100100111" }, { "100100100100111", "111101101101111", "101101111111101" } };
    const bool wide = w >= W;
    const int left = wide ? 14 : 0, right = w - 1, middle = (left + right + 1) / 2;
    const double reach = right - middle - 1;
    for (int b = 0; b < 2; ++b)
    {
        const int y = b * 9;
        for (int x = left; x <= right; ++x)
        {
            const double v = (x - middle) / reach;
            for (int j = 2; j < 5; ++j) f.set (x0 + x, y + j, v < 0 ? Rgb { 130, 0, 0 } : Rgb { 0, 100, 30 });
        }
        for (int j = 1; j < 6; ++j) f.set (x0 + middle, y + j, white);
        if (wide)
        {
            if (s.alarm (b)) for (int j = 0; j < 7; ++j) f.hline (x0, y + j, 13, { 255, 20, 10 });
            for (int n = 0; n < 3; ++n)
                for (int i = 0; i < 15; ++i) if (words[b][n][i] == '1') f.set (x0 + 1 + n * 4 + i % 3, y + 1 + i / 3, white);
        }
        if (! s.hears (b)) continue;
        const double c = s.correlation (b);
        const int at = juce::jlimit (left + 1, right - 1, juce::roundToInt (middle + c * reach));
        for (int j = 0; j < 7; ++j) f.hline (x0 + at - 1, y + j, 3, judge (c));
        const int low = juce::jlimit (left, right, juce::roundToInt (middle + s.worst (b) * reach));
        for (int j = 0; j < 7; ++j) f.set (x0 + low, y + j, { 255, 190, 0 });
    }
}

static void dial (Frame& f, int x0, const StereoField& s, int channel, double reference)
{
    // The true VU scale: the needle follows the voltage, so 0 VU sits at 71 %.
    auto place = [] (double v) { return juce::jlimit (0.0, 1.02, std::pow (10.0, (v - 3) / 20)); };
    auto dot = [&] (double p, double r, Rgb c, int more = 0)
    {
        const double a = juce::degreesToRadians (155 - 130 * p);
        const int x = juce::roundToInt (15 + std::cos (a) * r * 1.02) + more, y = juce::roundToInt (15.4 - std::sin (a) * r);
        if (x >= 0 && x < 31 && y >= 0 && y < H) f.set (x0 + x, y, c);
    };
    const Rgb red { 255, 20, 10 }, yellow { 255, 190, 0 };
    const double zero = place (0), now = place (s.vuDb (channel) - reference), high = place (s.vuTop (channel) - reference);
    for (int i = 0; i <= 200; ++i)                         // the arc lights up as far as the needle
    {
        const double p = i / 200.0;
        const Rgb c = p <= now ? (p > zero ? red : Rgb { 0, 220, 80 }) : p > zero ? Rgb { 110, 0, 0 } : Rgb { 0, 60, 110 };
        for (double r : { 13.4, 14.2, 15.0 }) dot (p, r, c);
    }
    for (double r : { 12.4, 13.4, 14.2, 15.0 }) dot (zero, r, white);
    for (int i = 0; i < 46; ++i) { dot (now, i * 0.25, white); dot (now, i * 0.25, white, 1); }
    if (s.vuTop (channel) > -90)
        for (double p : { high - 0.012, high + 0.012 }) for (double r : { 12.6, 13.4, 14.2, 15.0 }) dot (p, r, yellow);
    for (int y = 14; y < H; ++y) f.hline (x0 + 13, y, 6, yellow);
    if (s.lamp (channel)) for (int y = 12; y < H; ++y) f.hline (x0 + 27, y, 4, red);
    if (channel < 2)
        for (int i = 0; i < 15; ++i) if ((channel == 0 ? "100100100100111" : "110101110101101")[i] == '1') f.set (x0 + i % 3, 11 + i / 3, white);
}

void drawVU (Frame& f, int x0, int w, const StereoField& s, double reference)
{
    if (w < W) { dial (f, x0, s, 2, reference); return; }
    dial (f, x0, s, 0, reference);
    dial (f, x0 + 33, s, 1, reference);
}
} // namespace led
