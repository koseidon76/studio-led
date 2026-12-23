#include "Core.h"
#include <algorithm>
#include <cmath>

namespace led
{
static constexpr double lateness = 4.5;                    // in frames of 10 ms

void BeatTracker::prepare (double sampleRate)
{
    *this = {};
    sr = sampleRate;
    hop = juce::roundToInt (sr / 100);
    rate = sr / hop;
}

void BeatTracker::process (const float* left, const float* right, int n)
{
    if (sr <= 0) return;
    const double k = 1 - std::exp (-juce::MathConstants<double>::twoPi * 120 / sr);
    for (int i = 0; i < n; ++i)
    {
        const double x = 0.5 * (left[i] + right[i]);
        low1 += k * ((std::isfinite (x) ? x : 0.0) - low1);
        low2 += k * (low1 - low2);
        sum += low2 * low2;
        if (++inHop >= hop) { frame (sum / hop); sum = 0; inHop = 0; }
    }
}

void BeatTracker::frame (double energy)
{
    // Growth over 40 ms: a kick climbs far more than a bass note, and the ripple of the wave is evened out.
    std::copy_backward (recent.begin(), recent.end() - 1, recent.end());
    recent[0] = energy;
    const double now = std::sqrt ((recent[0] + recent[1] + recent[2]) / 3), before = std::sqrt ((recent[4] + recent[5] + recent[6]) / 3);
    const double rise = juce::jmax (0.0, now - before);
    flux[(size_t) write] = rise * rise;
    write = (write + 1) % length;
    filled = juce::jmin (length, filled + 1);

    // The memory of a real kick lasts through a break, then fades in case the volume was turned down.
    strongest = juce::jmax (rise, strongest * std::exp (-1 / (rate * (sinceKick > 6 ? 8 : 60))));
    if (rise > 0.6 * strongest && strongest > 0.004) sinceKick = 0; else sinceKick += 1 / rate;

    count += tempo / 60 / rate;
    if (--untilEstimate <= 0 && filled > 250) { untilEstimate = 25; estimate(); }
}

void BeatTracker::estimate()
{
    const int n = filled;
    std::vector<double> x ((size_t) n);                    // oldest first, mean removed
    auto raw = [&] (int i) { return i < 0 || i >= n ? 0.0 : flux[(size_t) ((write - n + i + length) % length)]; };
    double mean = 0;                                       // softened, so that a beat may fall between two frames
    for (int i = 0; i < n; ++i) mean += x[(size_t) i] = (raw (i - 2) + 2 * raw (i - 1) + 3 * raw (i) + 2 * raw (i + 1) + raw (i + 2)) / 9;
    mean /= n;
    double power = 1e-9;
    for (auto& v : x) { v -= mean; power += v * v; }

    auto same = [&] (int lag)
    {
        if (lag >= n - 20) return 0.0;
        double s = 0;
        for (int i = lag; i < n; ++i) s += x[(size_t) i] * x[(size_t) (i - lag)];
        return s / power * n / (n - lag);
    };

    int best = 0;
    double score = 0, strength = 0;
    for (int lag = (int) (rate * 60 / 200); lag <= (int) (rate * 60 / 70); ++lag)
    {
        const double a = juce::jmax (same (lag - 1), same (lag), same (lag + 1));
        const double b = juce::jmax (same (2 * lag - 1), same (2 * lag), same (2 * lag + 1));
        const double octave = std::log2 (rate * 60 / lag / 140) / 0.6;
        const double s = (a + 0.5 * b) * std::exp (-0.5 * octave * octave);
        if (s > score) { score = s; best = lag; strength = a; }
    }
    trust += 0.4 * (juce::jlimit (0.0, 1.0, strength) - trust);
    if (best == 0 || strength < 0.15 || ! hasKick()) return;

    // Several beats apart the same error is several times smaller.
    double period = best;
    for (int far : { 1, 2, 4, 8 })
    {
        const int centre = juce::roundToInt (period * far);
        if (far > 1 && centre > n / 2 + 40) break;
        int at = centre;
        double top = -1;
        for (int lag = centre - 2; lag <= centre + 2; ++lag)
            if (const double v = same (lag); v > top) { top = v; at = lag; }
        const double l = same (at - 1), r = same (at + 1), curve = l - 2 * top + r;
        period = (at + (curve < 0 ? juce::jlimit (-0.5, 0.5, 0.5 * (l - r) / curve) : 0.0)) / far;
    }
    const double found = rate * 60 / period;
    if (locked && std::abs (found / tempo - 1) >= 0.04)    // a fill is not a new tempo: it has to last two seconds
    {
        votes = std::abs (found / juce::jmax (1.0, candidate) - 1) < 0.03 ? votes + 1 : 0;
        candidate = found;
        if (votes < 8) return;
        tempo = found;
    }
    else tempo = locked ? tempo + 0.3 * (found - tempo) : found;
    locked = true;
    votes = 0;

    double phase = 0, phaseScore = -1e9;
    for (double p = 0; p < period; p += 0.5)
    {
        double s = 0, w = 1;
        for (double i = n - 1 - p; i >= 1; i -= period, w *= 0.9)
        {
            const int j = (int) i;
            const double f = i - j;
            s += w * (x[(size_t) j] * (1 - f) + (j + 1 < n ? x[(size_t) j + 1] * f : 0));
        }
        if (s > phaseScore) { phaseScore = s; phase = p / period; }
    }
    phase += lateness / period;                            // the climb peaks a little after the kick starts
    double error = phase - (count - std::floor (count));
    error -= std::round (error);
    count += std::abs (error) > 0.25 ? error : 0.4 * error;
}
} // namespace led
