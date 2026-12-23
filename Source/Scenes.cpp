// The moving scenes: dancers, crowd, metal and text. Drawn LED by LED for a 16 row panel.
#include "Core.h"
#include <juce_graphics/juce_graphics.h>
#include <cmath>

namespace led
{
namespace
{
const Rgb skin { 255, 190, 140 };

struct Canvas                                              // draws only inside its own area
{
    Frame& f;
    int x0, w;
    void dot (int x, int y, Rgb c) { if (x >= 0 && x < w) f.set (x0 + x, y, c); }
    void box (int l, int t, int r, int b, Rgb c) { for (int y = t; y <= b; ++y) for (int x = l; x <= r; ++x) dot (x, y, c); }
    void line (int x, int y, int x2, int y2, Rgb c)
    {
        const int dx = std::abs (x2 - x), dy = -std::abs (y2 - y), sx = x < x2 ? 1 : -1, sy = y < y2 ? 1 : -1;
        for (int e = dx + dy;;)
        {
            dot (x, y, c);
            if (x == x2 && y == y2) return;
            const int d = 2 * e;
            if (d >= dy) { e += dy; x += sx; }
            if (d <= dx) { e += dx; y += sy; }
        }
    }
};

double fraction (double v) { return v - std::floor (v); }
int whole (double v) { return juce::roundToInt (v); }
bool odd (double beats) { return ((long long) std::floor (beats) & 1) != 0; }
std::uint8_t level (double v) { return (std::uint8_t) juce::jlimit (0, 255, whole (v)); }
}

void drawDancers (Frame& frame, int x0, int w, const Beat& beat)
{
    Canvas c { frame, x0, w };
    enum Move { stomp, jump, wave };
    struct Person { Rgb shirt, legs; Move move; };
    static const Person people[] { { { 255, 30, 60 }, { 60, 90, 255 }, stomp }, { { 0, 230, 140 }, { 150, 60, 255 }, jump },
                                   { { 255, 200, 0 }, { 0, 140, 255 }, wave },  { { 200, 60, 255 }, { 0, 190, 120 }, stomp },
                                   { { 0, 190, 255 }, { 255, 60, 120 }, jump } };
    const bool calm = beat.amount < 0.6;
    const double k = calm ? beat.beats / 2 : beat.beats, phase = fraction (k);
    const double lift = std::sin (juce::MathConstants<double>::pi * phase) * juce::jlimit (0.0, 1.0, beat.amount);
    const int side = odd (k) ? 1 : -1;
    c.box (0, 15, w - 1, 15, { level (70 * (1 - phase) * beat.amount), 0, level (35 * (1 - phase) * beat.amount) });

    const int n = w >= W ? 5 : 3;
    for (int i = 0; i < n; ++i)
    {
        const auto& p = people[i];
        const int cx = (int) ((i + 0.5) * w / n), up = whole ((p.move == stomp ? 1.5 : 3.0) * lift);
        const int y = 15 - up, hip = y - 5, top = y - 9;
        if (p.move == stomp)                               // knee up, left and right in turn, arms pumping
        {
            c.line (cx, hip, cx - side * 2, 15, p.legs);
            c.line (cx, hip, cx + side * 3, hip + 1, p.legs);
            c.line (cx + side * 3, hip + 1, cx + side * 3, juce::jmin (15, hip + 2 + whole (3 * (1 - lift))), p.legs);
            c.line (cx, top + 1, cx - side * 3, top + 3 - whole (3 * lift), skin);
            c.line (cx, top + 1, cx + side * 3, top + whole (3 * lift), skin);
        }
        else if (p.move == jump)                           // fist in the air
        {
            c.line (cx, hip, cx - 2, y, p.legs);
            c.line (cx, hip, cx + 2, y, p.legs);
            c.line (cx, top + 1, cx + side * 3, top - 3 + whole (2 * (1 - lift)), skin);
            c.line (cx, top + 1, cx - side * 3, top + 3, skin);
        }
        else                                               // arms in a V, then hands on hips
        {
            c.line (cx, hip, cx - 3, y, p.legs);
            c.line (cx, hip, cx + 3, y, p.legs);
            for (int q : { -1, 1 })
            {
                if (side > 0) { c.line (cx + q * 2, top + 1, cx + q * 5, top - 2, skin); continue; }
                c.line (cx + q * 2, top + 1, cx + q * 4, top + 2, skin);
                c.line (cx + q * 4, top + 2, cx + q * 2, top + 4, skin);
            }
        }
        c.box (cx - 1, top, cx + 1, hip, p.shirt);
        c.box (cx - 1, top - 3, cx, top - 1, skin);
    }
}

void drawCrowd (Frame& frame, int x0, int w, const Beat& beat)
{
    Canvas c { frame, x0, w };
    static const Rgb shirts[] { { 255, 30, 60 }, { 0, 150, 255 }, { 255, 190, 0 }, { 180, 60, 255 }, { 0, 220, 130 } };
    static const Rgb hairs[] { { 120, 60, 20 }, { 255, 210, 90 }, { 60, 40, 30 }, { 200, 60, 20 }, { 150, 150, 165 } };
    const double glow = 46 * (1 - fraction (beat.beats)) * beat.amount;
    const auto g = level (glow);
    const Rgb backs[] { { g, 0, g }, { 0, level (glow / 2), g }, { g, level (glow / 4), 0 } };
    c.box (0, 0, w - 1, 15, backs[(size_t) (((long long) std::floor (beat.beats) % 3 + 3) % 3)]);

    const int n = w >= W ? 5 : 3;
    for (int i = 0; i < n; ++i)
    {
        const int x = (int) ((i + 0.5) * w / n);
        const double lift = std::sin (juce::MathConstants<double>::pi * fraction (beat.beats + (i % 2) * 0.5)) * beat.amount;   // neighbours take turns
        const int y = 8 - whole (2 * lift), fist = i % 2 ? 1 : -1;
        const auto shirt = shirts[i];
        const Rgb sleeve { level (shirt.r * 0.8), level (shirt.g * 0.8), level (shirt.b * 0.8) };
        auto arm = [&] (int side, int from, int to, int top, int bottom, Rgb col)
        { c.box (x + juce::jmin (side * from, side * to), top, x + juce::jmax (side * from, side * to), bottom, col); };

        c.box (x - 1, y - 2, x + 1, y, skin);
        c.box (x - 1, y - 3, x + 1, y - 2, hairs[i]);
        c.dot (x, y + 1, skin);
        c.box (x - 2, y + 2, x + 2, 15, shirt);
        arm (fist, 3, 4, y + 1, y + 3, shirt);             // one fist in the air
        arm (fist, 4, 5, y - 2, y + 1, sleeve);
        arm (fist, 4, 5, y - (lift > 0.5 ? 5 : 2), y - 2, skin);
        arm (-fist, 3, 4, y + 2, y + 5, sleeve);           // the other arm bent
        arm (-fist, 2, 4, y + 5, y + 6, skin);
    }
}

// Spotlights from the ceiling. They swing with the beat and change every four beats.
static void spots (Frame& frame, int x0, int w, const Beat& beat, double base, int bottom, double power)
{
    static const Rgb colours[] { { 255, 0, 120 }, { 0, 140, 255 }, { 160, 40, 255 }, { 0, 230, 140 }, { 255, 120, 0 } };
    const double k = beat.amount < 0.6 ? beat.beats / 2 : beat.beats, amount = juce::jlimit (0.0, 1.0, beat.amount);
    const auto bar = ((long long) std::floor (k / 4) % 10 + 10) % 10;
    const bool fan = bar % 2 == 1;
    const double shine = power * (0.45 + 0.55 * amount) * (base + (1 - base) * (1 - fraction (k)) * amount);
    const int n = w >= W ? 5 : 3;
    for (int i = 0; i < n; ++i)
    {
        const double x = (i + 0.5) * w / n - 0.5;
        const double angle = std::sin (k * juce::MathConstants<double>::halfPi + i * (fan ? 0.9 : 0.0)) * 0.75 * (fan || i % 2 ? 1 : -1);
        const auto col = colours[(size_t) (fan ? (i + bar) % 5 : bar % 5)];
        for (int y = 1; y < bottom; ++y)
            for (int px = 0; px < w; ++px)
            {
                const double v = juce::jmax (0.0, 1 - std::abs (px - (x + std::tan (angle) * y)) / (1.3 + y * 0.16)) * shine * 1.5 * (1 - 0.03 * y);
                if (v < 0.05) continue;
                const auto old = frame.get (x0 + px, y);
                frame.set (x0 + px, y, { level (old.r + col.r * v), level (old.g + col.g * v), level (old.b + col.b * v) });
            }
        const auto lamp = level (200 * power);
        for (int d = -1; d <= 1; ++d) if (const int px = whole (x) + d; px >= 0 && px < w) frame.set (x0 + px, 0, { lamp, lamp, lamp });
    }
}

void drawLights (Frame& frame, int x0, int w, const Beat& beat)
{
    spots (frame, x0, w, beat, 0.5, H, 1);
    if (beat.amount < 0.6 || ((long long) std::floor (beat.beats) & 3) != 0 || fraction (beat.beats) > 0.2) return;
    for (int y = 0; y < H; ++y)                            // a flash when the lights change
        for (int x = x0; x < x0 + w; ++x) { const auto o = frame.get (x, y); frame.set (x, y, { level (o.r + 120), level (o.g + 120), level (o.b + 130) }); }
}

namespace
{
const Rgb white { 255, 255, 255 }, steel { 90, 100, 150 }, stop { 255, 20, 10 };
Rgb meterColour (int i, int yellow, int top) { return i < yellow ? Rgb { 0, 220, 80 } : i < top ? Rgb { 255, 190, 0 } : stop; }

int channel (double k, int i, int size, double amount)     // a level of the mixer, following the kick
{
    const double wave = std::sin (i * 2.0 + std::floor (k) * 1.7);
    return juce::jmax (1, whole (size * (1 - fraction (k)) * amount * (0.45 + 0.55 * wave * wave)));
}
int waveHeight (double beat, int deck)                     // the drawn track: a tall line on every kick
{
    if (fraction (beat) < 0.166) return 2;
    return ((long long) std::floor (beat * 4) + deck) % 3 != 0 ? 1 : 0;
}
void waveform (Canvas& c, int x, int y, int w, double k, int deck)
{
    for (int i = 0; i < w; ++i)
    {
        const int h = waveHeight (k + (i - 7) / 6.0 + deck * 0.5 + 64, deck);
        c.box (x + i, y + 2 - h, x + i, y + 2 + h, h < 2 ? Rgb { 0, 170, 255 } : white);
    }
    c.box (x + 7, y, x + 7, y + 4, stop);                  // the needle
}
}

void drawDJ (Frame& frame, int x0, int w, const Beat& beat)
{
    Canvas c { frame, x0, w };
    const Rgb cap { 255, 0, 110 }, face { 255, 120, 50 };
    const double k = beat.amount < 0.6 ? beat.beats / 2 : beat.beats;
    const bool wide = w >= W, up = ((long long) std::floor (k / 4) & 1) != 0 && beat.amount >= 0.6;
    const int x = w / 2, dip = fraction (k) < 0.4 ? 1 : 0;

    if (wide)                                              // lights behind
        for (int i = 0; i < 4; ++i)
        {
            const int from[] { 5, 17, 46, 58 };
            const double lean = std::tan (0.55 * std::sin (k * juce::MathConstants<double>::pi / 4 + i * 0.9));
            for (int y = 0; y < 9; ++y) for (int e = 0; e < 2; ++e) c.dot (whole (from[i] + lean * y) + e, y, i % 3 ? Rgb { 0, 90, 220 } : Rgb { 200, 0, 90 });
        }
    if (wide) c.box (x - 8, 0, x + 9, 8, {});
    c.box (x - 3, dip, x + 3, dip + 1, cap);               // cap with its peak to the side
    c.box (x + 4, dip + 1, x + 5, dip + 1, cap);
    c.box (x - 3, dip + 2, x + 3, dip + 5, face);
    c.box (x - 3, dip + 3, x + 3, dip + 3, { 0, 200, 255 });   // sunglasses, lit: dark eyes look like a skull
    c.box (x - 5, dip + 2, x - 4, dip + 4, white);         // headphones
    c.box (x - 1, dip + 6, x + 1, dip + 6, face);
    c.box (x - 6, dip + 7, x + 6, 8, white);
    c.box (x - 11, 8, x - 7, 8, white);
    if (up) { c.box (x + 7, dip + 3, x + 8, 8, white); c.box (x + 7, dip, x + 9, dip + 2, face); }
    else c.box (x + 7, 8, x + 11, 8, white);

    const int deck = wide ? 21 : 11;
    for (int side = 0; side < 2; ++side)                   // two players: solid blocks, never wheels
    {
        const int at = side ? w - deck : 0;
        c.box (at, 9, at + deck - 1, 15, { 0, 50, 130 });
        c.box (at + 1, 10, at + deck - 2, 14, {});
        waveform (c, at + 1, 10, deck - 2, k, side);
        if (side == 0 || ! up) c.box (side ? at : at + deck - 3, 9, side ? at + 2 : at + deck - 1, 9, face);
    }
    c.box (deck, 9, w - deck - 1, 9, steel);
    const int room = w - 2 * deck - 2;
    for (int i = 0; i < 2; ++i)                            // lying levels: standing ones looked like a cage
        for (int j = 0, n = channel (k, i, room, beat.amount); j < n; ++j) c.box (deck + 1 + j, 11 + i * 3, deck + 1 + j, 12 + i * 3, meterColour (j, room * 2 / 3, room * 9 / 10));
}

void drawConsole (Frame& frame, int x0, int w, const Beat& beat)   // two players and a mixer, from above
{
    Canvas c { frame, x0, w };
    const double k = beat.amount < 0.6 ? beat.beats / 2 : beat.beats;
    const bool wide = w >= W;
    for (int deck = 0; deck < (wide ? 2 : 1); ++deck)
    {
        const int at = deck * 42;
        waveform (c, at, 0, 22, k, deck);
        for (int y = 5; y < H; ++y)
            for (int x = 7; x < 22; ++x)
            {
                const double r = std::hypot (x - 13.5, y - 10.5);
                if (r > 5.6) continue;
                const double turn = fraction (std::atan2 (y - 10.5, x - 13.5) / juce::MathConstants<double>::twoPi - k / 4);   // once every four beats
                if (r > 3.9) c.dot (at + x, y, turn < 0.12 ? white : Rgb { 0, 110, 255 });
                else if (r < 1.6) c.dot (at + x, y, { 255, 0, 110 });
            }
        c.box (at + 1, 7, at + 4, 9, { 160, 65, 0 });      // cue
        c.box (at + 1, 12, at + 4, 14, fraction (k) < 0.5 ? Rgb { 0, 220, 80 } : Rgb { 0, 90, 30 });   // play blinks
    }
    const int size = wide ? 8 : 15, base = wide ? 10 : 15;
    const Rgb knobs[] { { 255, 190, 0 }, { 0, 200, 255 }, { 255, 0, 110 }, { 0, 220, 80 } };
    for (int i = 0; i < (wide ? 4 : 2); ++i)
    {
        const int x = 24 + i * 4;
        if (wide) c.box (x, 0, x + 2, 1, knobs[i]);
        for (int j = 0, n = channel (k, i, size, beat.amount); j < n; ++j) c.box (x, base - j, x + 2, base - j, meterColour (j, size * 5 / 8, size * 7 / 8));
    }
    if (! wide) return;
    c.box (24, 13, 38, 13, steel);
    const int fader = whole (31 + 5 * std::sin (k * juce::MathConstants<double>::pi / 16));
    c.box (fader - 1, 12, fader + 1, 14, white);
}

void drawMetal (Frame& frame, int x0, int w, const Beat& beat)
{
    Canvas c { frame, x0, w };
    static const Rgb hairs[] { { 255, 200, 60 }, { 190, 60, 20 }, { 150, 110, 255 }, { 255, 70, 40 }, { 210, 210, 220 } };
    const Rgb shirt { 62, 64, 84 }, eyes { 40, 20, 20 };
    const double k = beat.bpm > 160 ? beat.beats / 2 : beat.beats, phase = fraction (k), glow = 60 * (1 - phase) * beat.amount;
    c.box (0, 0, w - 1, 15, { level (glow), level (glow / 8), 0 });

    enum Pose { down, rising, up, falling };
    const auto pose = beat.amount < 0.6 ? up : phase < 0.35 ? down : phase < 0.55 ? rising : phase < 0.9 ? up : falling;
    const int n = w >= W ? 5 : 3;
    for (int i = 0; i < n; ++i)
    {
        const int x = (int) ((i + 0.5) * w / n) - 1;
        const auto& hair = hairs[i];
        c.box (x - 2, 10, x + 2, 15, shirt);
        c.box (x - 3, 10, x + 3, 11, shirt);
        if (i % 2 == 1)                                    // horns up
        {
            c.box (x + 4, 9, x + 5, 10, skin);
            c.box (x + 5, 5, x + 5, 10, skin);
            c.box (x + 4, 4, x + 6, 5, skin);
            c.box (x + 4, 2, x + 4, 3, skin);
            c.box (x + 6, 2, x + 6, 3, skin);
        }
        if (pose == down)
        {
            c.box (x - 2, 7, x + 2, 10, hair);
            for (int q : { -2, 0, 2 }) c.box (x + q, 11, x + q, 13, hair);
        }
        else if (pose == rising)
        {
            c.box (x - 1, 5, x + 1, 9, skin);
            c.box (x - 2, 4, x + 2, 5, hair);
            for (int q : { -2, 0, 2 }) c.box (x + q, 1, x + q, 4, hair);
        }
        else
        {
            const int y = pose == up ? 2 : 4;
            c.box (x - 1, y + 2, x + 1, 9, skin);
            c.box (x - 2, y, x + 2, y + 1, hair);
            for (int q : { -2, 2 }) c.box (x + q, y, x + q, 10, hair);
            for (int q : { -1, 1 }) c.dot (x + q, y + 3, eyes);
        }
    }
}

// A glowing figure for a panel standing upright: 16 LEDs wide, 64 tall.
void drawHologram (Frame& frame, const Beat& beat, bool turned)
{
    const double pi = juce::MathConstants<double>::pi, phase = fraction (beat.beats);
    const double move = 0.35 + 0.65 * juce::jlimit (0.0, 1.0, beat.amount);
    const double sway = std::sin (pi * beat.beats) * move, dip = std::abs (sway) * 1.5, kick = (1 - phase) * beat.amount;
    const int side = odd (beat.beats + 0.5) ? 1 : -1;

    struct Point { double y, x, r; };
    double best = 0;
    // Signed distance to a limb: a line whose thickness changes along the way.
    auto limb = [&] (double px, double py, Point a, Point b)
    {
        const double dx = b.x - a.x, dy = b.y - a.y;
        const double t = juce::jlimit (0.0, 1.0, ((px - a.x) * dx + (py - a.y) * dy) / (dx * dx + dy * dy + 1e-9));
        best = juce::jmax (best, a.r + (b.r - a.r) * t - std::hypot (px - a.x - dx * t, py - a.y - dy * t));
    };

    const double c = 7.5, hip = c + 1.6 * sway, chest = c - 0.7 * sway, head = c - 1.1 * sway;
    const Point neck { 14 + dip, chest, 1.1 }, waist { 27 + dip, (hip + chest) / 2, 2.5 }, pelvis { 35 + dip, hip, 3.2 };
    for (int py = 0; py < W; ++py)
        for (int px = 0; px < H; ++px)
        {
            best = -9;
            limb (px, py, { 5.5 + dip, head, 3.4 }, { 8 + dip, head, 3.4 });                               // hair and face
            limb (px, py, { 10 + dip, head, 1.3 }, neck);
            limb (px, py, { 17 + dip, chest - 2.6, 1.8 }, { 17 + dip, chest + 2.6, 1.8 });                  // shoulders
            for (int q : { -1, 1 })
            {
                limb (px, py, { 20 + dip, chest + q * 1.7, 2.3 }, waist);                                  // hourglass
                limb (px, py, waist, { 36 + dip, hip + q * 2.2, 3.0 });
                const double bend = q == side ? 1.4 * std::abs (sway) : 0;
                const Point knee { 48 + dip / 2, hip * 0.5 + c * 0.5 + q * (2.1 + bend), 1.5 };
                limb (px, py, { 37 + dip, hip + q * 2.2, 2.7 }, knee);
                limb (px, py, knee, { 51, knee.x + q * 0.1, 1.6 });
                limb (px, py, { 51, knee.x + q * 0.1, 1.6 }, { 61, c + q * 2.1, 0.9 });
                const bool raised = beat.amount > 0.6 && q == side;
                const Point joint { 17 + dip, chest + q * 4.0, 1.1 };
                const Point elbow { (raised ? 12 : 25) + dip, chest + q * 6.2, 0.9 };
                limb (px, py, joint, elbow);
                limb (px, py, elbow, { (raised ? 3 : 31) + dip, chest + q * (raised ? 5.8 : 5.9), 0.8 });
            }
            limb (px, py, waist, pelvis);
            if (best < -1.2) continue;

            double r = 0, g = 0, b = 0;
            if (best < 0)        { const double v = (best + 1.2) / 1.2; g = 34 * v; b = 62 * v; }          // glow
            else if (best < 1.0) { r = 60 + 90 * kick; g = 215; b = 255; }                                 // outline
            else                 { g = 62 + 45 * kick; b = 125 + 50 * kick; }                              // body
            if (best >= 0 && py < 12 + dip && (py < 5 + dip || std::abs (px - head) > 2)) { r = 120; g = 225; b = 255; }   // hair
            if ((py + (int) std::floor (beat.beats * 4)) % 4 == 0) { r *= 0.55; g *= 0.55; b *= 0.55; }    // scan lines
            const Rgb col { level (r), level (g), level (b) };
            if (turned) frame.set (W - 1 - py, px, col); else frame.set (py, H - 1 - px, col);
        }
}

//==============================================================================
const std::array<Rgb, 9> textColours { Rgb {}, Rgb { 255, 255, 255 }, Rgb { 255, 30, 20 }, Rgb { 255, 110, 0 }, Rgb { 255, 210, 0 },
                                       Rgb { 0, 230, 80 }, Rgb { 0, 220, 230 }, Rgb { 30, 90, 255 }, Rgb { 190, 60, 255 } };

TextMask makeText (const juce::String& text)
{
    const juce::Font font (juce::FontOptions ("Arial Black", 18.0f, juce::Font::plain));
    TextMask m;
    const auto t = text.substring (0, 200);
    if (t.trim().isEmpty()) return m;
    const int w = juce::jlimit (1, 6000, (int) std::ceil (juce::GlyphArrangement::getStringWidth (font, t)) + 4);
    juce::Image img (juce::Image::ARGB, w, 40, true, juce::SoftwareImageType());
    {
        juce::Graphics g (img);
        g.setColour (juce::Colours::white);
        g.setFont (font);
        g.drawSingleLineText (t, 1, 26);
    }
    // Capitals and descenders both have to fit: rows 12 to 29 around the baseline, cut to 16.
    const juce::Image::BitmapData px (img, juce::Image::BitmapData::readOnly);
    auto lit = [&] (int x, int y) { return px.getPixelColour (x, y).getAlpha() > 110; };
    int top = 39, bottom = 0, left = w, right = -1;
    for (int y = 0; y < 40; ++y)
        for (int x = 0; x < w; ++x)
            if (lit (x, y)) { top = juce::jmin (top, y); bottom = juce::jmax (bottom, y); left = juce::jmin (left, x); right = juce::jmax (right, x); }
    if (right < 0) return m;
    const int start = top - juce::jmax (0, (H - (bottom - top + 1)) / 2);
    m.width = right - left + 1;
    m.on.assign ((size_t) (m.width * H), 0);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < m.width; ++x)
            if (const int sy = start + y; sy >= 0 && sy < 40) m.on[(size_t) (y * m.width + x)] = lit (left + x, sy);
    return m;
}

void ViewRenderer::drawText (Frame& f, int x0, int w, const Show& s, double dt)
{
    Canvas c { f, x0, w };
    if (s.text.width == 0) return;
    const bool moving = s.scroll || s.text.width > w;
    position = moving ? std::fmod (position + dt * s.speed * 7, s.text.width + w) : 0;
    const int start = moving ? w - (int) position : (w - s.text.width) / 2;
    const double flash = juce::jmax (0.0, 1 - 3 * fraction (s.beat.beats)) * juce::jlimit (0.0, 1.0, s.beat.amount);

    for (int x = 0; x < w; ++x)
    {
        const int sx = x - start;
        if (sx < 0 || sx >= s.text.width) continue;
        auto col = textColours[(size_t) juce::jlimit (0, 8, s.colour)];
        if (s.colour == 0)
        {
            const auto h = juce::Colour::fromHSV ((float) fraction (sx / 90.0 + s.beat.beats / 8), 1.0f, 1.0f, 1.0f);
            col = { h.getRed(), h.getGreen(), h.getBlue() };
        }
        auto mix = [flash] (std::uint8_t v) { return level (v + (255 - v) * 0.6 * flash); };
        col = { mix (col.r), mix (col.g), mix (col.b) };
        for (int y = 0; y < H; ++y) if (s.text.on[(size_t) (y * s.text.width + sx)]) c.dot (x, y, col);
    }
}
} // namespace led
