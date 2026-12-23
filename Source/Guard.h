// Looks after the panel and the eyes. Every picture passes through here, whoever made it.
#pragma once
#include "Core.h"

namespace led
{
class Guard
{
public:
    static constexpr double mostLight = 0.35;              // of all LEDs in full white
    static constexpr double restAfter = 600;               // seconds with the same picture
    static constexpr int mostFlashes = 3;                  // per second, over the whole panel

    Frame process (const Frame&, double brightness, double now);   // brightness 0 to 1, now in seconds
    static double light (const Frame&);                    // 0 to 1
private:
    Frame same, last;
    double since = -1, rest = 1, before = -1;
    std::array<double, mostFlashes * 2> jumps { -9, -9, -9, -9, -9, -9 };   // times of the last big changes
};
} // namespace led
