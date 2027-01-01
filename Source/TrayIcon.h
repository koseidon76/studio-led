// The picture of the icon near the clock.
#pragma once
#include <juce_graphics/juce_graphics.h>

namespace led
{
// Three big bars without a background: the icon is tiny, and a dark tile looks black there.
// The picture is finished when it is returned: Windows must never copy it while it is still being drawn.
inline juce::Image trayPicture()
{
    juce::Image picture (juce::Image::ARGB, 32, 32, true, juce::SoftwareImageType());
    juce::Graphics g (picture);
    const int height[] { 2, 4, 3 };
    for (int x = 0; x < 3; ++x) for (int y = 0; y < height[x]; ++y)
    {
        g.setColour (juce::Colour (y == 3 ? 0xffff3b1f : y == 2 ? 0xffffbe00 : 0xff2fd48a));
        g.fillRect (1 + x * 11, 25 - y * 8, 8, 6);
    }
    return picture;
}
}
