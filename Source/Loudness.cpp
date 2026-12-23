// Peak, RMS, dynamics and LUFS. Loudness follows ITU-R BS.1770-4 and EBU R 128.
#include "Core.h"
#include <cmath>

namespace led
{
static double toDb (double power) { return power > 1e-12 ? 10 * std::log10 (power) : -120.0; }

void Loudness::prepare (double sampleRate)
{
    *this = {};
    sr = sampleRate;
    step = juce::roundToInt (sr / 10);

    // The two K-weighting filters, worked out for any sample rate.
    double k = std::tan (juce::MathConstants<double>::pi * 1681.974450955533 / sr);
    double q = 0.7071752369554196;
    const double vh = std::pow (10.0, 3.999843853973347 / 20), vb = std::pow (vh, 0.4996667741545416);
    double a0 = 1 + k / q + k * k;
    shelf = { (vh + vb * k / q + k * k) / a0, 2 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0 };
    k = std::tan (juce::MathConstants<double>::pi * 38.13547087602444 / sr);
    q = 0.5003270373238773;
    a0 = 1 + k / q + k * k;
    lowCut = { 1, -2, 1, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0 };
}

double Loudness::Filter::run (double x, std::array<double, 2>& z) const
{
    const double y = b0 * x + z[0];
    z[0] = b1 * x - a1 * y + z[1];
    z[1] = b2 * x - a2 * y;
    return y;
}

void Loudness::process (const float* left, const float* right, int n)
{
    if (sr <= 0) return;
    const float* in[] { left, right };
    for (int i = 0; i < n; ++i)
    {
        for (size_t c = 0; c < 2; ++c)
        {
            const double x = std::isfinite (in[c][i]) ? in[c][i] : 0.0;
            now.peak = juce::jmax (now.peak, std::abs (x));
            now.power += x * x / 2;
            const double y = lowCut.run (shelf.run (x, state[c]), state[c + 2]);
            now.weighted += y * y;
        }
        if (++inStep >= step) finishStep();
    }
}

void Loudness::finishStep()
{
    now.power /= step;
    now.weighted /= step;
    highest = juce::jmax (highest, now.peak);
    if (now.peak > 1.0) over = true;
    recent[(size_t) at] = now;
    at = (at + 1) % (int) recent.size();
    count = juce::jmin (count + 1, (int) recent.size());
    now = {};
    inStep = 0;

    // Whole track: blocks of 400 ms every 100 ms, sorted by loudness so that memory never grows.
    if (count < 4) return;
    double sum = 0;
    for (int i = 1; i <= 4; ++i) sum += recent[(size_t) ((at - i + 30) % 30)].weighted / 4;
    const double lufs = -0.691 + toDb (sum);
    if (lufs < -70) return;
    auto& b = bins[(size_t) juce::jlimit (0, (int) bins.size() - 1, (int) ((lufs + 70) * 10))];
    b.first += 1;
    b.second += sum;
}

void Loudness::silence()
{
    now = {};
    inStep = count = at = 0;
    state = {};
}

void Loudness::reset()
{
    highest = 0;
    bins = {};
}

Numbers Loudness::numbers (bool wholeTrack) const
{
    Numbers out;
    out.peak = juce::Decibels::gainToDecibels (highest, -120.0);
    double power = 0, weighted = 0, peak = 0;
    for (int i = 1; i <= count; ++i)
    {
        const auto& s = recent[(size_t) ((at - i + 30) % 30)];
        power += s.power / count;
        weighted += s.weighted / count;
        peak = juce::jmax (peak, s.peak);
    }
    out.rms = toDb (power);
    out.dynamics = out.rms > -70 ? juce::Decibels::gainToDecibels (peak, -120.0) - out.rms : -120.0;
    out.lufs = weighted > 0 ? -0.691 + toDb (weighted) : -120.0;
    if (! wholeTrack) return out;

    auto mean = [this] (double from)
    {
        double n = 0, e = 0;
        for (size_t i = 0; i < bins.size(); ++i)
            if (-70 + ((double) i + 0.5) / 10 >= from) { n += bins[i].first; e += bins[i].second; }
        return n > 0 ? e / n : 0.0;
    };
    const double first = mean (-70);
    out.lufs = first > 0 ? -0.691 + toDb (mean (-0.691 + toDb (first) - 10)) : -120.0;
    return out;
}
} // namespace led
