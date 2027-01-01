// Turns the picture into a real Windows icon and draws it as the taskbar does, on a dark and on a light background.
#include <juce_gui_basics/juce_gui_basics.h>
#if JUCE_WINDOWS
#include <windows.h>
#endif
#include "../Source/TrayIcon.h"
#include <iostream>

#if JUCE_WINDOWS
namespace juce::IconConverters { HICON createHICONFromImage (const Image&, BOOL, int, int); }
#endif

int trayTests (const juce::File& file)
{
   #if JUCE_WINDOWS
    HICON icon = juce::IconConverters::createHICONFromImage (led::trayPicture(), TRUE, 0, 0);
    constexpr int size = 16;
    juce::Image sheet (juce::Image::RGB, size * 2, size, true, juce::SoftwareImageType());
    int coloured[2] {};
    for (int side = 0; side < 2; ++side)
    {
        BITMAPINFO info {};
        info.bmiHeader = { sizeof (BITMAPINFOHEADER), size, -size, 1, 32, BI_RGB, 0, 0, 0, 0, 0 };
        void* bits = nullptr;
        HDC dc = CreateCompatibleDC (nullptr);
        HBITMAP bitmap = CreateDIBSection (dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        auto old = SelectObject (dc, bitmap);
        RECT all { 0, 0, size, size };
        HBRUSH back = CreateSolidBrush (side == 0 ? RGB (28, 28, 28) : RGB (238, 238, 238));
        FillRect (dc, &all, back);
        DrawIconEx (dc, 0, 0, icon, size, size, 0, nullptr, DI_NORMAL);
        GdiFlush();
        for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x)
        {
            const juce::Colour c (static_cast<juce::uint32*> (bits)[y * size + x] | 0xff000000u);
            sheet.setPixelAt (side * size + x, y, c);
            if (c.getSaturation() > 0.5f && c.getBrightness() > 0.6f) ++coloured[side];
        }
        SelectObject (dc, old); DeleteObject (bitmap); DeleteObject (back); DeleteDC (dc);
    }
    DestroyIcon (icon);
    file.deleteFile();
    juce::FileOutputStream out (file);
    juce::PNGImageFormat().writeImageToStream (sheet.rescaled (size * 20, size * 10, juce::Graphics::lowResamplingQuality), out);
    const bool good = coloured[0] > 60 && coloured[1] > 60;
    std::cout << "coloured dots " << coloured[0] << " " << coloured[1] << (good ? "  TRAY OK" : "  FAIL") << std::endl;
    return good ? 0 : 1;
   #else
    juce::ignoreUnused (file);
    return 0;
   #endif
}
