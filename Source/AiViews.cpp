// The views about AI programs. Each has its own shape: moving blocks, a speech bubble, an hourglass, two bars.
#include "Core.h"
#include <cmath>
#include <cstring>

namespace led
{
namespace
{
const Rgb white { 255, 255, 255 }, grey { 130, 145, 170 }, empty { 60, 66, 78 }, blue { 0, 120, 255 }, resting { 0, 60, 170 }, cyan { 0, 200, 255 },
          violet { 180, 50, 255 }, orange { 255, 160, 0 }, deep { 255, 80, 0 }, red { 255, 40, 20 }, yellow { 255, 200, 0 }, green { 0, 255, 80 };

// 7 rows, strokes two LEDs wide: easy to read from across the room.
const char* bold (char c)
{
    static const char* letters[] { "01110110111101111111110111101111011", "11110110111101111110110111101111110", "01111110001100011000110001100001111", "11110110111101111011110111101111110",
        "11111110001100011110110001100011111", "11111110001100011110110001100011000", "01111110001100011011110111101101111", "11011110111101111111110111101111011", "11111111111111",
        "00011000110001100011000111101101110", "11011110111011011100101101101111011", "11000110001100011000110001100011111", "10001110111111110101100011000110001", "11001111011110111111101111011110011",
        "01110110111101111011110111101101110", "11110110111101111110110001100011000", "01110110111101111011110111011001101", "11110110111101111110111101101111011", "01111110001100001110000110001111110",
        "11111001000010000100001000010000100", "11011110111101111011110111101101110", "11011110111101111011110110111000100", "10001100011000110101111111101110001", "11011110110111000100011101101111011",
        "11011110110111000100001000010000100", "11111000110011000100011001100011111" };
    static const char* digits[] { "01110110111101111011110111101101110", "0110111001100110011001101111", "11110000110001101110110001100011111", "11110000110001101110000110001111110", "11011110111101111111000110001100011",
        "11111110001111000011000110001111110", "01110110001100011110110111101101110", "11111000110001100110001100110001100", "01110110111101101110110111101101110", "01110110111101101111000110001101110" };
    if (c >= 'A' && c <= 'Z') return letters[c - 'A'];
    if (c >= '0' && c <= '9') return digits[c - '0'];
    return c == '%' ? "11001110010001000100010001001110011" : c == ':' ? "0110110" : c == '-' ? "000000000000111000000" : "00000000000000";
}
const char* tiny (char c)                                  // 3 x 5
{
    static const char* letters[] { "010101111101101", "110101110101110", "011100100100011", "110101101101110", "111100110100111", "111100110100100", "011100101101011", "101101111101101", "111010010010111",
        "001001001101010", "101101110101101", "100100100100111", "101111111101101", "110101101101101", "010101101101010", "110101110100100", "010101101110011", "110101110101101", "011100010001110",
        "111010010010010", "101101101101111", "101101101101010", "101101111111101", "101101010101101", "101101010010010", "111001010100111" };
    static const char* digits[] { "111101101101111", "010110010010111", "111001111100111", "111001111001111", "101101111001001", "111100111001111", "111100111101111", "111001001001001", "111101111101111", "111101111001111" };
    if (c >= 'A' && c <= 'Z') return letters[c - 'A'];
    if (c >= '0' && c <= '9') return digits[c - '0'];
    return c == '%' ? "101001010100101" : c == ':' ? "01010" : c == '-' ? "000000111000000" : "0000000000";
}

struct Area                                                // draws only inside its own part of the panel
{
    Frame& f;
    int x0, w;
    void box (int x, int y, int bw, int bh, Rgb c) const
    {
        for (int j = 0; j < bh; ++j) for (int i = 0; i < bw; ++i) if (x + i >= 0 && x + i < w) f.set (x0 + x + i, y + j, c);
    }
    int text (int x, int y, const juce::String& s, Rgb c, bool small = false, bool draw = true) const   // returns the width
    {
        const int start = x, rows = small ? 5 : 7;
        for (auto ch : s)
        {
            const auto* g = small ? tiny ((char) ch) : bold ((char) ch);
            const int n = (int) std::strlen (g), columns = n / rows;
            if (draw) for (int i = 0; i < n; ++i) if (g[i] == '1') box (x + i % columns, y + i / columns, 1, 1, c);
            x += columns + 1;
        }
        return juce::jmax (0, x - start - 1);
    }
    int width (const juce::String& s, bool small = false) const { return text (0, 0, s, {}, small, false); }
    void centred (int y, const juce::String& s, Rgb c, bool small = false) const { text ((w - width (s, small)) / 2, y, s, c, small); }
    void right (int y, const juce::String& s, Rgb c, bool small = false) const { text (w - 1 - width (s, small), y, s, c, small); }

    // As large as it fits: one line, or small letters. "lines" may put two words one above the other.
    void message (const juce::String& s, Rgb c, bool lines) const
    {
        if (width (s) <= w) { centred (5, s, c); return; }
        const auto a = s.upToFirstOccurrenceOf (" ", false, false), b = s.fromFirstOccurrenceOf (" ", false, false);
        if (lines && b.isNotEmpty())
        {
            const bool sa = width (a) > w, sb = width (b) > w;
            centred (sa ? 1 : 0, a, c, sa);
            centred (sb ? 10 : 9, b, c, sb);
        }
        else centred (6, s, c, true);
    }
};

Rgb level (int percent) { return percent >= 90 ? red : percent >= 70 ? yellow : green; }
juce::String percentText (int p) { return p < 0 ? "--" : p >= 100 ? "100" : juce::String (p) + "%"; }

juce::String workTime (double seconds)                     // never wider than 12:34
{
    const int s = juce::jlimit (0, 99 * 3600, (int) seconds), h = s / 3600, m = s / 60 % 60;
    return h > 0 ? juce::String (h) + "H" + juce::String (m).paddedLeft ('0', 2) : juce::String (m) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
}

void scrolling (Area a, int y, const juce::String& s, Rgb c, double t)
{
    const int all = a.width (s) + 12, at = (int) std::fmod (juce::jmax (0.0, t - 1.5) * 9, (double) all);   // first a moment to read the beginning
    a.text (-at, y, s, c);
    a.text (all - at, y, s, c);
}

void nameAt (Area a, const juce::String& s, Rgb c, double t)
{
    if (a.width (s) <= a.w)            a.text (0, 1, s, c);
    else if (a.width (s, true) <= a.w) a.text (0, 2, s, c, true);
    else                               scrolling (a, 1, s, c, t);
}

void frameBars (const Area& a, Rgb c, double t)
{
    if (std::fmod (t, 2.0) < 1.2) { a.box (0, 0, a.w, 2, c); a.box (0, 14, a.w, 2, c); }
}

void drawBlocks (const Area& a, double t, bool moving)
{
    const int n = a.w >= W ? 9 : 4, from = a.w >= W ? 1 : 3, lit = (int) std::fmod (t * 4, (double) n);
    for (int i = 0; i < n; ++i) a.box (from + i * 7, 11, 5, 4, ! moving ? resting : i == lit ? white : blue);
}
}

void drawAiStatus (Frame& f, int x0, int w, const AiShow& s, double clock)
{
    const Area a { f, x0, w };
    const bool wide = w >= W;
    switch (s.state)
    {
        case AiShow::none:
        case AiShow::working:
        {
            const bool works = s.state == AiShow::working;
            const auto time = workTime (s.age);
            if (wide)
            {
                const int room = works ? w - 1 - a.width (time) - 3 : w - 1;
                nameAt ({ f, x0 + 1, room }, s.name, works ? cyan : grey, clock);
                if (works) a.right (1, time, white);
            }
            else if (works) a.centred (1, time, white);
            else if (a.width (s.name) <= w) a.centred (1, s.name, grey);
            else if (a.width (s.name, true) <= w) a.centred (2, s.name, grey, true);
            else a.centred (1, "AI", grey);
            drawBlocks (a, clock, works);
            break;
        }
        case AiShow::waiting:
        {
            const bool project = wide && s.project.isNotEmpty() && std::fmod (s.age, 7.0) >= 4;
            const auto c = ! wide && std::fmod (clock, 2.0) >= 1.2 ? deep : orange;
            if (wide) frameBars (a, deep, clock);
            if (project && a.width (s.project) > w && a.width (s.project, true) > w) scrolling (a, 5, s.project, orange, std::fmod (s.age, 7.0) - 4 + 1.0);
            else a.message (project ? s.project : s.turnText, c, ! project);
            break;
        }
        case AiShow::done:
        {
            const int steps = juce::jlimit (0, 8, (int) (s.age * 12)), text = a.width (s.doneText), all = 9 + 5 + text;
            const int x = wide ? juce::jmax (0, (w - all) / 2) : (w - 9) / 2, y = wide ? 4 : 0;
            const int rise[] { 3, 4, 5, 4, 3, 2, 1, 0 };
            for (int i = 0; i < steps; ++i) a.box (x + i, y + rise[i], 2, 2, green);
            if (wide) a.text (x + 14, 5, s.doneText, green);
            else a.centred (text <= w ? 9 : 10, s.doneText, green, text > w);
            break;
        }
        case AiShow::limit:
        case AiShow::error:
        {
            const auto word = s.state == AiShow::limit ? s.limitText : s.errorText;
            const auto when = s.state == AiShow::limit ? (s.sevenDays.percent >= 100 ? s.sevenDays : s.fiveHours).resets : juce::String();
            if (wide) frameBars (a, red, clock);
            const bool time = when.isNotEmpty() && std::fmod (s.age, 6.0) >= 3;     // when it works again
            a.message (time ? when : word, red, true);
            if (! wide) { a.box (0, 0, w, 2, red); a.box (0, 14, w, 2, red); }
            break;
        }
        case AiShow::pending:
        {
            const int top = s.tasks > 0 ? 0 : 1;
            if (a.width (s.pendingText) <= w) a.centred (top, s.pendingText, cyan);
            else if (a.width (s.pendingText, true) <= w) a.centred (top + 1, s.pendingText, cyan, true);
            else scrolling (a, top, s.pendingText, cyan, s.age);
            if (s.tasks <= 0) { drawBlocks (a, clock / 4, true); break; }
            const auto count = juce::String (s.tasks), words = count + " " + (s.tasks == 1 ? s.taskText : s.tasksText);
            a.centred (9, a.width (words, true) <= w ? words : count, yellow, true);   // the chat above, the background below
            if (wide)                                      // two wheels that turn
                for (int i = 0; i < 13; ++i)
                {
                    const int k = ((int) (clock * 12) + i) % 16, side = k / 4, n = k % 4;
                    const int x = side == 0 ? n : side == 1 ? 4 : side == 2 ? 4 - n : 0, y = side == 0 ? 0 : side == 1 ? n : side == 2 ? 4 : 4 - n;
                    a.box (3 + x, 9 + y, 1, 1, yellow);
                    a.box (w - 4 - x, 9 + y, 1, 1, yellow);
                }
            else
            {
                const int way = w - 6, at = (int) std::fmod (clock * 12, 2.0 * way);
                a.box (at < way ? at : 2 * way - at, 15, 6, 1, yellow);
            }
            break;
        }
        case AiShow::compacting:
        {
            if (a.width (s.compactText) <= w) a.centred (1, s.compactText, cyan); else a.centred (2, s.compactText, cyan, true);
            const int in = (int) std::fmod (clock * 5, 8.0) * (w / 2 - 2) / 7;
            a.box (in, 11, w - 2 * in, 4, blue);
            break;
        }
    }
}

void drawAiChat (Frame& f, int x0, int w, const AiShow& s)
{
    const Area a { f, x0, w };
    const auto c = s.chat < 0 ? grey : level (s.chat);
    const int full = s.chat <= 0 ? 0 : juce::jmax (1, juce::roundToInt (9 * s.chat / 100.0));
    a.box (1, 11 - full, 10, full, c);
    a.box (1, 1, 10, 1, violet);
    a.box (1, 11, 10, 1, violet);
    a.box (0, 2, 1, 9, violet);
    a.box (11, 2, 1, 9, violet);
    for (int i = 0; i < 3; ++i) a.box (2, 12 + i, 3 - i, 1, violet);
    if (w >= W) a.text (16, 5, "CHAT", white);
    a.right (5, percentText (s.chat), c);
}

void drawAiCache (Frame& f, int x0, int w, const AiShow& s, double clock)
{
    const Area a { f, x0, w };
    const bool known = s.cacheLeft > 0, soon = s.cacheLeft <= juce::jmin (300.0, s.cacheTotal / 4);
    const auto c = ! known ? grey : soon ? orange : cyan;
    const int sand = known ? juce::jlimit (1, 5, (int) std::ceil (5 * s.cacheLeft / s.cacheTotal)) : 0;
    a.box (0, 0, 11, 2, c);
    a.box (0, 14, 11, 2, c);
    for (int j = 0; j < 6; ++j)
    {
        const int top = juce::jmax (0, 4 - j), low = juce::jmax (0, j - 1);
        if (j >= 6 - sand) a.box (5 - top, 2 + j, 2 * top + 1, 1, white);
        else { a.box (5 - top, 2 + j, 1, 1, c); a.box (5 + top, 2 + j, 1, 1, c); }
        if (known && j >= 1 + sand) a.box (5 - low, 8 + j, 2 * low + 1, 1, white);
        else { a.box (5 - low, 8 + j, 1, 1, c); a.box (5 + low, 8 + j, 1, 1, c); }
    }
    if (known && std::fmod (clock, 1.0) < 0.5) a.box (5, 8, 1, 3, white);
    if (w >= W) a.text (14, 5, "CACHE", white);
    a.right (5, s.cacheLeft < 0 ? juce::String ("--") : ! known ? juce::String ("0M") : juce::String (juce::jmin (99, (int) std::ceil (s.cacheLeft / 60))) + "M", c);
}

void drawAiUsage (Frame& f, int x0, int w, const AiShow& s)
{
    const Area a { f, x0, w };
    const bool wide = w >= W;
    int y = 1;
    for (auto [label, l] : { std::pair<const char*, const AiLimit&> { "5H", s.fiveHours }, std::pair<const char*, const AiLimit&> { "7D", s.sevenDays } })
    {
        const auto c = l.percent < 0 || l.old ? grey : level (l.percent);
        const auto words = l.percent < 0 ? juce::String ("--") : l.percent >= 100 && l.resets.isNotEmpty() ? l.resets : percentText (l.percent);
        const int end = wide ? w - 20 : w;
        a.text (0, y, label, white, true);
        a.box (9, y, end - 9, 5, empty);
        if (l.percent > 0) a.box (9, y, juce::jmax (1, (end - 9) * l.percent / 100), 5, c);
        if (wide) a.right (y, words, c, true);
        y += 8;
    }
}

bool drawAiAlert (Frame& f, const AiShow& s, double clock)
{
    const bool news = s.state == AiShow::done || s.state == AiShow::limit || s.state == AiShow::error;
    const bool full = s.chatFullAge >= 0 && s.chatFullAge < AiBoard::fresh;
    if (s.state != AiShow::waiting && ! full && ! (news && s.age < AiBoard::fresh)) return false;
    f = {};
    if (s.state == AiShow::waiting || ! full) { drawAiStatus (f, 0, W, s, clock); return true; }
    const Area a { f, 0, W };
    frameBars (a, red, clock);
    a.message (s.fullText, red, false);
    return true;
}
} // namespace led
