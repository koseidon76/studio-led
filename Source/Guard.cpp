#include "Guard.h"
#include <algorithm>
#include <cmath>

namespace led
{
double Guard::light (const Frame& f)
{
    double sum = 0;
    for (auto& c : f.px) sum += c.r + c.g + c.b;
    return sum / (765.0 * W * H);
}

Frame Guard::process (const Frame& in, double brightness, double now)
{
    const double dt = before < 0 ? 0 : juce::jlimit (0.0, 1.0, now - before);
    before = now;
    if (since < 0 || ! (in == same)) { same = in; since = now; rest = 1; }
    else if (now - since > restAfter) rest = juce::jmax (0.5, rest - dt / 10);

    double level = juce::jlimit (0.0, 1.0, brightness) * rest;
    if (const double l = light (in) * level; l > mostLight) level *= mostLight / l;
    const auto out = in.dimmed (juce::roundToInt (level * 100));

    // Fast flashes over the whole panel are hard on the eyes: keep the picture until there is room for the next one.
    if (std::abs (light (out) - light (last)) > 0.12)
    {
        if (now - jumps[0] < 1) return last;
        std::rotate (jumps.begin(), jumps.begin() + 1, jumps.end());
        jumps.back() = now;
    }
    last = out;
    return out;
}
} // namespace led
