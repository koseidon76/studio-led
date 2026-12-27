// The views with letters and digits: numbers, signs, clock, timers and the Learn screen.
#include "Core.h"
#include <cmath>

namespace led
{
namespace
{
const Rgb white { 255, 255, 255 }, grey { 150, 170, 200 }, red { 255, 30, 10 }, yellow { 255, 200, 0 }, green { 0, 215, 95 }, cyan { 0, 200, 235 };

const char* small (char c)                                 // 3 x 5
{
    static const char* letters[] { "010101111101101", "110101110101110", "011100100100011", "110101101101110", "111100110100111", "111100110100100",
        "011100101101011", "101101111101101", "111010010010111", "001001001101010", "101101110101101", "100100100100111", "101111111101101",
        "110101101101101", "010101101101010", "110101110100100", "010101101110011", "110101110101101", "011100010001110", "111010010010010",
        "101101101101111", "101101101101010", "101101111111101", "101101010101101", "101101010010010", "111001010100111" };
    static const char* digits[] { "111101101101111", "010110010010111", "111001111100111", "111001111001111", "101101111001001",
        "111100111001111", "111100111101111", "111001001001001", "111101111101111", "111101111001111" };
    if (c >= 'A' && c <= 'Z') return letters[c - 'A'];
    if (c >= '0' && c <= '9') return digits[c - '0'];
    return c == '-' ? "000000111000000" : c == '+' ? "000010111010000" : c == '/' ? "001001010100100" : "000000000000000";
}
bool narrow (char c) { return c == ':' || c == '.'; }

int smallWidth (const juce::String& s, int k = 1)
{
    int w = 0;
    for (auto c : s) w += (narrow ((char) c) ? 2 : 4) * k;
    return juce::jmax (0, w - k);
}

const std::uint8_t font[36][5] {
    { 0x7E,0x11,0x11,0x11,0x7E }, { 0x7F,0x49,0x49,0x49,0x36 }, { 0x3E,0x41,0x41,0x41,0x22 }, { 0x7F,0x41,0x41,0x22,0x1C }, { 0x7F,0x49,0x49,0x49,0x41 },
    { 0x7F,0x09,0x09,0x09,0x01 }, { 0x3E,0x41,0x49,0x49,0x7A }, { 0x7F,0x08,0x08,0x08,0x7F }, { 0x00,0x41,0x7F,0x41,0x00 }, { 0x20,0x40,0x41,0x3F,0x01 },
    { 0x7F,0x08,0x14,0x22,0x41 }, { 0x7F,0x40,0x40,0x40,0x40 }, { 0x7F,0x02,0x0C,0x02,0x7F }, { 0x7F,0x04,0x08,0x10,0x7F }, { 0x3E,0x41,0x41,0x41,0x3E },
    { 0x7F,0x09,0x09,0x09,0x06 }, { 0x3E,0x41,0x51,0x21,0x5E }, { 0x7F,0x09,0x19,0x29,0x46 }, { 0x46,0x49,0x49,0x49,0x31 }, { 0x01,0x01,0x7F,0x01,0x01 },
    { 0x3F,0x40,0x40,0x40,0x3F }, { 0x1F,0x20,0x40,0x20,0x1F }, { 0x3F,0x40,0x38,0x40,0x3F }, { 0x63,0x14,0x08,0x14,0x63 }, { 0x07,0x08,0x70,0x08,0x07 },
    { 0x61,0x51,0x49,0x45,0x43 },
    { 0x3E,0x41,0x41,0x41,0x3E }, { 0x00,0x42,0x7F,0x40,0x00 }, { 0x62,0x51,0x49,0x49,0x46 }, { 0x22,0x41,0x49,0x49,0x36 }, { 0x18,0x14,0x12,0x7F,0x10 },
    { 0x2F,0x49,0x49,0x49,0x31 }, { 0x3E,0x49,0x49,0x49,0x32 }, { 0x01,0x71,0x09,0x05,0x03 }, { 0x36,0x49,0x49,0x49,0x36 }, { 0x26,0x49,0x49,0x49,0x3E } };

struct Area                                                // draws only inside its own part of the panel
{
    Frame& f;
    int x0, w;
    void dot (int x, int y, Rgb c) { if (x >= 0 && x < w) f.set (x0 + x, y, c); }
    void box (int x, int y, int bw, int bh, Rgb c) { for (int j = 0; j < bh; ++j) for (int i = 0; i < bw; ++i) dot (x + i, y + j, c); }

    void text (int x, int y, const juce::String& s, Rgb c, int k = 1)
    {
        for (auto ch : s)
        {
            const auto t = (char) ch;
            if (narrow (t))
            {
                if (t == ':') box (x, y + k, k, k, c);
                box (x, y + (t == ':' ? 3 : 4) * k, k, k, c);
                x += 2 * k;
                continue;
            }
            const auto* g = small (t);
            for (int i = 0; i < 15; ++i) if (g[i] == '1') box (x + i % 3 * k, y + i / 3 * k, k, k, c);
            x += 4 * k;
        }
    }
    void centred (int y, const juce::String& s, Rgb c, int k = 1) { text ((w - smallWidth (s, k)) / 2, y, s, c, k); }

    // 5 x 7 letters. "tall" makes them bold and 14 LEDs high.
    int big (int x, int y, const juce::String& s, Rgb c, bool tall, bool draw = true)
    {
        const int start = x, ky = tall ? 2 : 1, kx = tall ? 2 : 1;
        for (auto ch : s)
        {
            const auto t = (char) ch;
            if (t == ' ') { x += 3; continue; }
            if (t == ':')
            {
                if (draw) { box (x, y + 2 * ky, kx, ky, c); box (x, y + 4 * ky, kx, ky, c); }
                x += kx + 1;
                continue;
            }
            const int n = t >= '0' && t <= '9' ? 26 + t - '0' : t - 'A';
            if (n < 0 || n >= 36) continue;
            if (draw)
                for (int i = 0; i < 5; ++i)
                    for (int j = 0; j < 7; ++j)
                        if (font[n][i] >> j & 1) box (x + i, y + j * ky, kx, ky, c);
            x += 5 + kx;
        }
        return x - start - 1;
    }
    void bigCentred (int y, const juce::String& s, Rgb c, bool tall) { big ((w - big (0, 0, s, c, tall, false)) / 2, y, s, c, tall); }

    // The same letters, k times larger, with - + . and the degree sign. Returns the width.
    int value (int x, int y, const juce::String& s, Rgb c, int k, bool draw = true)
    {
        const int start = x;
        for (auto ch : s)
        {
            int columns = 5;
            if (ch == '-' || ch == '+')
            {
                columns = 3;
                if (draw) { box (x, y + 3 * k, 3 * k, k, c); if (ch == '+') box (x + k, y + 2 * k, k, 3 * k, c); }
            }
            else if (ch == '.')     { columns = 1; if (draw) box (x, y + 6 * k, k, k, c); }
            else if (ch == 0xb0)    { columns = 0; if (draw) for (int i = 0; i < 9; ++i) if (i != 4) dot (x + i % 3, y + i / 3, c); x += 3; }
            else
            {
                const int n = ch >= '0' && ch <= '9' ? 26 + (int) (ch - '0') : (int) ch - 'A';
                if (n < 0 || n >= 36) continue;
                if (draw) for (int i = 0; i < 5; ++i) for (int j = 0; j < 7; ++j) if (font[n][i] >> j & 1) box (x + i * k, y + j * k, k, k, c);
            }
            x += columns * k + 1;
        }
        return x - start - 1;
    }
    void valueRight (int y, const juce::String& s, Rgb c, int k) { value (w - value (0, 0, s, c, k, false), y, s, c, k); }

    void time (int y, const juce::String& s, Rgb c)        // as large as it fits
    {
        if (big (0, 0, s, c, true, false) <= w) bigCentred (y, s, c, true);
        else centred (y + 4, s, c);
    }
};

juce::String two (int v) { return juce::String (v).paddedLeft ('0', 2); }
}

juce::String clockText (double seconds)
{
    const int s = juce::jmax (0, (int) seconds), h = s / 3600;
    return h > 0 ? juce::String (h) + ":" + two (s / 60 % 60) + ":" + two (s % 60) : juce::String (s / 60) + ":" + two (s % 60);
}

double parseCountdown (const juce::String& text, double secondsOfDay)
{
    const auto t = text.trim().replaceCharacter (',', '.');
    if (t.isEmpty()) return 0;
    if (t.containsChar (':'))
    {
        const auto h = t.upToFirstOccurrenceOf (":", false, false).trim(), m = t.fromFirstOccurrenceOf (":", false, false).trim();
        if (h.isEmpty() || m.length() != 2 || ! h.containsOnly ("0123456789") || ! m.containsOnly ("0123456789")
            || h.length() > 2 || h.getIntValue() > 23 || m.getIntValue() > 59) return 0;
        double left = h.getIntValue() * 3600 + m.getIntValue() * 60 - secondsOfDay;
        return left <= 0 ? left + 86400 : left;
    }
    if (! t.containsOnly ("0123456789.")) return 0;
    const double minutes = t.getDoubleValue();
    return minutes > 0 && minutes <= 1440 ? minutes * 60 : 0;
}

//==============================================================================
static juce::String oneDecimal (double v, bool plus = false)
{
    const double shown = std::round (v * 10) / 10;
    return v < -99 ? juce::String ("--") : (plus && shown > 0 ? "+" : "") + juce::String (shown == 0 ? 0.0 : shown, 1);
}

void drawNumbers (Frame& f, int x0, int w, const Numbers& n)
{
    Area a { f, x0, w };
    if (w >= W) { a.value (0, 0, "PEAK", white, 1); a.value (0, 9, "DYN", white, 1); }
    else        { a.text (0, 1, "PK", white); a.text (0, 10, "DYN", white); }
    a.valueRight (0, oneDecimal (n.peak, true), n.peak > 0 ? red : n.peak > -1 ? yellow : green, 1);
    a.valueRight (9, n.peak < -99 ? juce::String ("--") : oneDecimal (n.dynamics), yellow, 1);
}

void drawLufs (Frame& f, int x0, int w, const Numbers& n)
{
    Area a { f, x0, w };
    const auto s = oneDecimal (n.lufs);
    if (w >= W) 
    {
        const int label = smallWidth ("LUFS"), at = juce::jmax (0, (w - label - 6 - a.value (0, 0, s, cyan, 2, false)) / 2);
        a.text (at, 5, "LUFS", white);
        a.value (juce::jmin (at + label + 6, w - a.value (0, 0, s, cyan, 2, false)), 1, s, cyan, 2);
    }
    else        { a.centred (0, "LUFS", white); a.value ((w - a.value (0, 0, s, cyan, 1, false)) / 2, 8, s, cyan, 1); }
}

//==============================================================================
namespace
{
const Rgb sunny { 255, 190, 0 }, cloudy { 170, 180, 200 }, wet { 20, 80, 255 };
Rgb warmth (int t) { return t < 8 ? cyan : t < 25 ? sunny : Rgb { 255, 90, 0 }; }

void disc (Area& a, double cx, double cy, double r, Rgb c)
{
    for (int y = 0; y < H; ++y) for (int x = 0; x < 28; ++x) if (std::hypot (x - cx, y - cy) <= r) a.dot (x, y, c);
}
void cloudAt (Area& a, int x, int y, Rgb c)
{
    disc (a, x + 4, y + 4, 3.4, c);
    disc (a, x + 9, y + 3, 4, c);
    disc (a, x + 14, y + 4.5, 3.2, c);
}
void sunAt (Area& a, int x, int y, double t, double r)
{
    disc (a, x, y, r, sunny);
    for (int i = 0; i < 8; ++i)
        for (int q : { 6, 7 })
        {
            const double turn = i * juce::MathConstants<double>::pi / 4 + t * 0.9;
            const int px = juce::roundToInt (x + std::cos (turn) * q), py = juce::roundToInt (y + std::sin (turn) * q);
            if (py >= 0 && py < H) a.dot (px, py, { 255, 110, 0 });
        }
}
void skyBig (Area& a, Sky sky, double t)                   // 23 x 16, always moving
{
    switch (sky)
    {
        case Sky::sun:    sunAt (a, 11, 8, t, 4.3); break;
        case Sky::partly: sunAt (a, 15, 5, t, 3.6); cloudAt (a, 2 + juce::roundToInt (2 * std::sin (t * 0.9)), 7, cloudy); break;
        case Sky::cloud:
            cloudAt (a, 4 - juce::roundToInt (2 * std::sin (t * 0.7)), 0, { 90, 100, 140 });
            cloudAt (a, 2 + juce::roundToInt (2 * std::sin (t * 0.7)), 7, cloudy);
            break;
        case Sky::night:
        {
            for (int y = 0; y < H; ++y) for (int x = 0; x < 20; ++x) if (std::hypot (x - 10, y - 8) <= 6 && std::hypot (x - 13.5, y - 6) > 5) a.dot (x, y, { 255, 230, 120 });
            const int stars[4][2] { { 18, 2 }, { 20, 9 }, { 17, 13 }, { 1, 2 } };
            for (int i = 0; i < 4; ++i) if (((int) (t * 2.5) + i) % 3) a.dot (stars[i][0], stars[i][1], white);
            break;
        }
        case Sky::rain:
        case Sky::storm:
        case Sky::snow:
            cloudAt (a, 2, 0, sky == Sky::storm ? Rgb { 90, 100, 140 } : cloudy);
            for (int i = 0; i < 9; ++i)
            {
                const int y = 8 + (int) std::fmod (i * 37 % 8 + t * (sky == Sky::snow ? 4 : 13), 8.0), x = 3 + i * 2;
                if (sky == Sky::snow) a.dot (x + juce::roundToInt (std::sin (t * 2 + i)), y, white);
                else { a.dot (x, y, wet); if (y < 15) a.dot (x, y + 1, cyan); }
            }
            if (sky == Sky::storm && std::fmod (t, 1.6) < 0.4)
                for (int i = 0; i < 8; ++i) a.box ("CBAABBA@"[i] - '@' + 9, 7 + i - (i > 1 ? 1 : 0), 2, 1, sunny);
            break;
        case Sky::fog:
            for (int i = 0; i < 5; ++i) a.box (3 + juce::roundToInt (3 * std::sin (t * 1.1 + i)), 1 + i * 3, 15, 2, i % 2 ? Rgb { 110, 125, 160 } : cloudy);
            break;
        case Sky::wind:
        {
            const int y[] { 2, 7, 12 }, length[] { 12, 16, 10 };
            for (int i = 0; i < 3; ++i)
            {
                const int from = (int) std::fmod (t * 13 + i * 11, 34.0) - 12;
                for (int x = juce::jmax (0, from); x < juce::jmin (22, from + length[i]); ++x) a.box (x, y[i], 1, 2, cyan);
            }
            break;
        }
    }
}
void art (Area& a, int x, int y, std::initializer_list<const char*> rows, Rgb c)
{
    for (auto* r : rows) { for (int i = 0; r[i] != 0; ++i) if (r[i] == '#') a.dot (x + i, y, c); ++y; }
}
void skySmall (Area& a, int x, int y, Sky sky, double t)   // 10 x 12, moving
{
    const Rgb ray { 255, 110, 0 }, storm { 90, 100, 140 };
    const bool beat = std::fmod (t, 1.2) < 0.6;
    auto cloud = [&] (int top, Rgb c) { art (a, x, y + top, { "...###....", "..#####.#.", ".#########", "##########", "##########", ".########." }, c); };
    switch (sky)
    {
        case Sky::sun:
            art (a, x + 2, y + 3, { ".####.", "######", "######", "######", "######", ".####." }, sunny);
            if (beat) { a.box (x + 4, y, 2, 2, ray); a.box (x + 4, y + 10, 2, 2, ray); a.box (x, y + 5, 1, 2, ray); a.box (x + 9, y + 5, 1, 2, ray); }
            else for (int i : { 0, 9 }) for (int j : { 1, 10 }) { a.dot (x + i, y + j, ray); a.dot (x + (i ? 8 : 1), y + (j == 1 ? 2 : 9), ray); }
            break;
        case Sky::night:
            art (a, x + 1, y + 1, { "..####..", ".###....", "###.....", "###.....", "###.....", "###.....", "####...#", ".######.", "..####.." }, { 255, 230, 120 });
            if (beat) a.dot (x + 7, y + 3, white);
            break;
        case Sky::partly:
            art (a, x + 3, y, { "..##..", ".####.", "######", "######", "######" }, sunny);
            if (beat) { a.dot (x + 2, y, ray); a.dot (x + 9, y, ray); } else a.dot (x + 1, y + 2, ray);
            cloud (6, cloudy);
            break;
        case Sky::cloud: cloud (beat ? 3 : 2, cloudy); break;
        case Sky::rain:
        case Sky::snow:
            cloud (0, cloudy);
            for (int i = 0; i < 4; ++i)
            {
                const int drop = (int) std::fmod (i * 3 + t * (sky == Sky::rain ? 8 : 3), 5.0), px = x + 1 + i * 5 / 2;
                a.dot (px, y + 7 + drop, sky == Sky::rain ? cyan : white);
                if (sky == Sky::rain && drop > 0) a.dot (px, y + 6 + drop, wet);
            }
            break;
        case Sky::storm:
            cloud (0, storm);
            if (std::fmod (t, 1.5) < 1) art (a, x + 3, y + 6, { "..##", ".##.", "####", "..#.", ".#.." }, sunny);
            break;
        case Sky::fog:
            for (int i = 0; i < 3; ++i) a.box (x + (beat == (i % 2 == 0) ? 1 : 0), y + 1 + i * 4, 9, 2, cloudy);
            break;
        case Sky::wind:
            for (int i = 0; i < 3; ++i) a.box (x + (beat ? i % 2 : 1 - i % 2) * 2, y + 1 + i * 4, 8, 2, cyan);
            break;
    }
}
}

void drawWeather (Frame& f, int x0, int w, const Show& show)
{
    Area a { f, x0, w };
    const auto& now = show.weather;
    const bool wide = w >= W;
    if (! now.known || show.forecast == 0)
    {
        const auto digits = now.known ? juce::String (now.temperature) : juce::String ("--");
        const auto s = digits + juce::String::charToString (0xb0);
        const auto c = now.known ? warmth (now.temperature) : grey;
        if (wide)                                          // symbol and temperature as one group in the centre
        {
            const int width = a.value (0, 0, s, c, 2, false), at = (w - 22 - 6 - width) / 2;
            Area sky { f, x0 + at, w - at };
            skyBig (sky, now.known ? now.sky : Sky::partly, show.clock);
            a.value (at + 28, 1, s, c, 2);
            return;
        }
        skyBig (a, now.known ? now.sky : Sky::partly, show.clock);
        a.box (w - 12, 7, 12, 9, {});                      // room for the digits
        if (a.value (0, 0, digits, c, 1, false) <= 11) a.valueRight (8, digits, c, 1);
        else a.text (w - smallWidth (digits), 9, digits, c);
        return;
    }
    const bool week = show.forecast == 2;
    // Three at a time, large enough to be read from a distance, then the next three. In a half: one at a time.
    const int n = wide ? 3 : 1, first = wide ? (int) std::fmod (show.clock / 4, 2.0) * 3 : (int) std::fmod (show.clock / 2.5, 6.0);
    const auto names = juce::StringArray::fromTokens (show.weekdays, false);
    for (int i = 0; i < n; ++i)
    {
        const auto slot = week ? now.days[(size_t) (first + i)] : now.hours[(size_t) (first + i)];
        const int x = wide ? i * 22 : 6;
        skySmall (a, x, 2, slot.sky, show.clock);
        a.text (x + 12, 2, week ? names[slot.label].substring (0, 2) : juce::String (slot.label), white);
        const bool minus = slot.temperature < 0;
        const auto c = warmth (slot.temperature);
        a.text (x + (minus ? 13 : 12), 9, juce::String (std::abs (slot.temperature)), c);
        if (minus) a.box (x + 10, 11, 2, 1, c);
    }
}

//==============================================================================
namespace
{
const Rgb hot { 255, 90, 0 };

void heat (Area& a, int x, int y, bool bed, int degrees)   // a small nozzle or a warm plate, then the number
{
    if (bed) { a.box (x, y + 5, 7, 2, cloudy); for (int i = 0; i < 3; ++i) a.box (x + 1 + i * 2, y + (i % 2), 1, 4, hot); }
    else     { a.box (x + 1, y, 5, 3, cloudy); a.box (x + 2, y + 3, 3, 2, cloudy); a.box (x + 3, y + 5, 1, 2, hot); }
    a.value (x + 9, y, juce::String (degrees) + juce::String::charToString (0xb0), white, 1);
}
void heats (Area& a, const PrintData& s)
{
    if (a.w >= W) { heat (a, 1, 4, false, s.nozzle); heat (a, 34, 4, true, s.bed); }
    else          { heat (a, 1, 0, false, s.nozzle); heat (a, 1, 8, true, s.bed); }
}

constexpr double walk = 22;                                // LEDs per second
double walkTime (Area& a, const juce::String& s) { return (a.w + a.big (0, 0, s, white, true, false)) / walk; }
void walkBy (Area& a, const juce::String& s, Rgb c, double t) { a.big (a.w - (int) (t * walk), 0, s, c, true); }

void word (Area& a, const juce::String& s, Rgb c, double t)   // as large as it fits
{
    if (a.big (0, 0, s, c, true, false) <= a.w)       a.bigCentred (0, s, c, true);
    else if (a.big (0, 0, s, c, false, false) <= a.w) a.bigCentred (4, s, c, false);
    else if (smallWidth (s) <= a.w)                   a.centred (5, s, c);
    else                                              walkBy (a, s, c, std::fmod (t, walkTime (a, s)));
}
juce::String leftText (int minutes)
{
    const int m = juce::jmin (minutes, 99 * 60 + 59);
    return m >= 60 ? juce::String (m / 60) + "H" + two (m % 60) : juce::String (m) + "M";
}
}

void drawPrinter (Frame& f, int x0, int w, const PrintShow& s, double clock)
{
    Area a { f, x0, w };
    const bool wide = w >= W;
    const int percent = juce::jlimit (0, 100, (int) s.percent);
    auto progress = [&] (Rgb c, Rgb rest) { a.box (0, 15, w, 1, rest); a.box (0, 15, juce::jmax (1, percent * w / 100), 1, c); };
    auto number = [&] (int x, Rgb c)
    {
        const auto d = juce::String (percent);
        x += a.value (x, 0, d, c, 2);
        if (percent < 100)
        {
            for (int i = 0; i < 5; ++i) a.dot (x + 6 - i, 9 + i, c);
            a.box (x + 2, 8, 2, 2, c);
            a.box (x + 5, 12, 2, 2, c);
        }
    };
    const int numberWidth = a.value (0, 0, juce::String (percent), white, 2, false) + (percent < 100 ? 7 : 0);

    // Half an hour after the end the news is old: the printer is simply ready.
    switch (s.state == PrintData::finished && s.age > 1800 ? PrintData::idle : s.state)
    {
        case PrintData::offline: word (a, s.nameText, grey, clock); if (std::fmod (clock, 2.0) < 1) a.box (w / 2 - 1, 15, 2, 1, grey); break;
        case PrintData::idle:
            if (std::fmod (s.age, 8.0) < 5) word (a, s.readyText, green, clock); else heats (a, s);
            a.box ((int) std::fmod (clock * 6, (double) w), 15, 2, 1, green);
            break;
        case PrintData::preparing:
        {
            if (std::fmod (s.age, 7.0) < 3) word (a, s.prepareText, sunny, clock); else heats (a, s);
            const int way = w - 8, at = (int) std::fmod (clock * 16, 2.0 * way);
            a.box (at < way ? at : 2 * way - at, 15, 8, 1, hot);
            break;
        }
        case PrintData::printing:
        {
            const bool known = s.left > 0 || percent >= 95;
            const double first = wide ? 14 : 7, second = wide || ! known ? 0 : 5, warm = 4, name = s.project.isEmpty() ? 0 : walkTime (a, s.project);
            double t = std::fmod (s.age, first + second + warm + name);
            progress (green, { 0, 55, 25 });
            if (t < first)
            {
                if (! wide || ! known) number ((w - numberWidth) / 2, white);
                else { number (1, white); a.valueRight (4, leftText (s.left), cyan, 1); }
            }
            else if ((t -= first) < second) { const auto l = leftText (s.left); a.value ((w - a.value (0, 0, l, cyan, 1, false)) / 2, 4, l, cyan, 1); }
            else if ((t -= second) < warm)  heats (a, s);
            else                            walkBy (a, s.project, sunny, t - warm);
            break;
        }
        case PrintData::paused:
            if (std::fmod (s.age, 7.0) < 4) word (a, s.pausedText, yellow, clock); else number ((w - numberWidth) / 2, yellow);
            if (std::fmod (clock, 1.0) < 0.6) progress (yellow, {});
            break;
        case PrintData::finished:
        {
            word (a, s.doneText, cyan, clock);
            const Rgb party[] { cyan, white, green, sunny };
            for (int i = 0; i < w / 4; ++i) a.dot ((i * 4 + (int) (clock * 8)) % w, 15, party[i % 4]);
            const int room = (w - a.big (0, 0, s.doneText, cyan, true, false)) / 2 - 2;
            for (int i = 0; i < 8 && room > 3; ++i)        // confetti beside the word
                a.dot (i % 2 ? (i * 5) % room : w - 1 - (i * 5) % room, (int) std::fmod (clock * (4 + i % 3) + i * 5, 14.0), party[i % 4]);
            break;
        }
        case PrintData::stopped: word (a, s.stoppedText, hot, clock); progress (hot, {}); break;
        case PrintData::failed:
            word (a, s.errorText, red, clock);
            if (std::fmod (clock, 1.0) < 0.6) a.box (0, 15, w, 1, red);
            break;
    }
}

void drawSign (Frame& f, int x0, int w, int sign)
{
    Area a { f, x0, w };
    const Rgb back { 200, 0, 0 };
    const bool wide = w >= W;
    a.box (0, 0, w, H, back);
    if (sign == 0)
    {
        if (wide) a.bigCentred (1, "ON AIR", white, true);
        else { a.bigCentred (0, "ON", white, false); a.bigCentred (8, "AIR", white, false); }
    }
    else if (sign == 1)
    {
        if (wide)
        {
            a.big (9, 4, "RECORDING", white, false);
            for (int y = 0; y < 5; ++y) for (int x = 0; x < 5; ++x) if ((x % 4 || y % 4)) a.dot (2 + x, 5 + y, white);
        }
        else a.bigCentred (1, "REC", white, true);
    }
    else if (wide) { a.bigCentred (0, "DO NOT", white, false); a.bigCentred (8, "DISTURB", white, false); }
    else           { a.centred (2, "DO NOT", white); a.centred (9, "DISTURB", white); }
}

void drawClock (Frame& f, int x0, int w, const Now& n)
{
    Area a { f, x0, w };
    const auto t = two (n.hour) + ":" + two (n.minute);
    if (w < W) a.time (0, t, white);
    else
    {
        a.big (1, 0, t, white, true);
        a.text (38, 2, n.weekdayName, cyan);
        a.text (38, 8, juce::String (n.day) + " " + n.monthName, grey);
    }
    a.box (0, 15, juce::roundToInt (n.second * w / 60.0), 1, { 0, 140, 190 });
}

void drawTimer (Frame& f, int x0, int w, double seconds, bool running)
{
    Area a { f, x0, w };
    a.time (0, clockText (seconds), running ? white : grey);
    if (running) a.box (0, 15, (int) (std::fmod (seconds, 60) * w / 60), 1, green);
}

void drawCountdown (Frame& f, int x0, int w, double left, double total, bool running)
{
    Area a { f, x0, w };
    if (running && left <= 0)                              // time is up: hard to miss
    {
        const bool on = std::fmod (-left, 0.8) < 0.4;
        if (on) a.box (0, 0, w, H, { 200, 0, 0 });
        a.time (1, "0:00", on ? white : red);
        return;
    }
    const auto c = ! running ? grey : left <= 10 ? red : left <= 60 ? yellow : white;
    a.time (0, clockText (std::ceil (left)), c);
    if (total > 0) a.box (0, 15, (int) std::ceil (left / total * w), 1, running ? (left <= 10 ? red : green) : grey);
}

void drawLearn (Frame& f, const LearnShow& s)
{
    f = {};
    Area a { f, 0, W };
    if (s.phase == LearnShow::ready)  { a.bigCentred (1, "OK", green, true); return; }
    if (s.phase == LearnShow::failed) { a.bigCentred (4, "TRY AGAIN", red, false); return; }
    if (s.age < 1.6)                                       // it has started
    {
        const bool on = std::fmod (s.age, 0.4) < 0.25;
        if (on) a.box (0, 0, W, H, { 0, 120, 60 });
        a.bigCentred (1, "LEARN", on ? white : green, true);
        return;
    }
    const bool files = s.phase == LearnShow::files;
    const auto t = files ? juce::String (juce::jmin (s.done + 1, s.total)) + "/" + juce::String (s.total) : clockText (s.seconds);
    const double part = files ? (s.total > 0 ? (double) s.done / s.total : 0.0) : s.seconds / 180.0;
    const auto c = files || s.seconds >= 180 ? green : s.seconds >= 20 ? yellow : red;
    const bool blink = s.quiet && std::fmod (s.age, 1.0) < 0.5;
    a.text (2, 3, "LEARN", green);
    a.text (62 - smallWidth (t, 2), 1, t, s.quiet ? grey : white, 2);
    a.box (2, 13, 60, 2, { 30, 36, 42 });
    if (! blink) a.box (2, 13, juce::jlimit (1, 60, juce::roundToInt (part * 60)), 2, c);
}

void drawClip (Frame& f)
{
    for (auto& p : f.px) if (p.r + p.g + p.b < 90) p = { 150, 0, 0 };
}
} // namespace led
