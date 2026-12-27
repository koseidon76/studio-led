// Analysis and drawing. No Bluetooth, no user interface: everything here is testable offline.
#pragma once
#include "AiState.h"
#include "Printer.h"
#include "Weather.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace led
{
constexpr int W = 64, H = 16;

struct Rgb { std::uint8_t r = 0, g = 0, b = 0; bool operator== (const Rgb&) const = default; };

struct Frame
{
    std::array<Rgb, W * H> px {};
    void set (int x, int y, Rgb c) { if (x >= 0 && x < W && y >= 0 && y < H) px[(size_t) (y * W + x)] = c; }
    Rgb get (int x, int y) const { return px[(size_t) (y * W + x)]; }
    void hline (int x, int y, int w, Rgb c) { for (int i = 0; i < w; ++i) set (x + i, y, c); }
    Frame dimmed (int percent) const;
    bool operator== (const Frame&) const = default;
};

std::vector<std::uint8_t> encodePng (const Frame&);       // 8-bit RGB PNG
std::vector<std::uint8_t> makePacket (const Frame&);      // PNG wrapped for the ACT1033 panel

//==============================================================================
struct Genre { juce::String name; std::array<float, 4> target; std::array<float, 4> tolerance; };
const std::vector<Genre>& genres();                       // band levels in dB, relative to Low

constexpr std::array<double, 5> balanceEdges { 20.0, 250.0, 2000.0, 8000.0, 20000.0 };

//==============================================================================
class Analyzer
{
public:
    void prepare (double sampleRate);
    void process (const float* left, const float* right, int n);
    void silence();                                       // audio stopped arriving
    void setBalanceSeconds (double s) { balanceSeconds = s; }
    void resetBalance() { balanceValid = false; }

    double rate() const { return sr; }
    std::vector<double> bandsDb (int n) const;            // log spaced, 25 Hz to 19.6 kHz
    bool hasBalance() const { return balanceValid; }
    std::array<double, 4> balanceDb() const;              // averaged band energy in dB
    float levelDb (int ch) const { return level[(size_t) ch]; }
    float holdDb (int ch) const { return hold[(size_t) ch]; }
    std::vector<std::array<double, 4>> takeBlocks() { return std::exchange (blocks, {}); }   // one per second of sound

private:
    void transform();
    double energy (double lowHz, double highHz) const;

    double sr = 0, balanceSeconds = 3, windowSum = 0;
    int size = 0, hop = 0, pos = 0, sinceLast = 0;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> window, work;
    std::array<std::vector<float>, 2> ring;
    std::vector<double> spec;
    std::array<double, 4> average {}, block {};
    std::vector<std::array<double, 4>> blocks;
    int inBlock = 0;
    bool balanceValid = false;
    std::array<float, 2> level { -100, -100 }, hold { -100, -100 };
    std::array<double, 2> levelWait {}, holdWait {};
};

// Distance of each band from its target. The overall loudness cancels out, and one wrong
// band does not push the other three away from theirs.
std::array<double, 4> balanceDeviation (const std::array<double, 4>& bandsDb, const Genre&);

//==============================================================================
// Finds the kick in the music: tempo, position inside the beat, and whether a kick is playing at all.
class BeatTracker
{
public:
    void prepare (double sampleRate);
    void process (const float* left, const float* right, int n);
    double beats() const { return count; }                // grows by one per beat; whole numbers are kicks
    double bpm() const { return tempo; }
    double confidence() const { return trust; }           // 0 to 1
    bool hasKick() const { return sinceKick < 2.3 * 60 / tempo; }

private:
    void frame (double energy);
    void estimate();
    static constexpr int length = 700;                    // about seven seconds
    double sr = 0, rate = 100, low1 = 0, low2 = 0, sum = 0;
    std::array<double, 7> recent {};                      // loudness of the lows, newest first
    double count = 0, tempo = 140, trust = 0, strongest = 0, sinceKick = 100, candidate = 0;
    int votes = 0;
    bool locked = false;
    int hop = 480, inHop = 0, write = 0, filled = 0, untilEstimate = 0;
    std::array<double, length> flux {};
};

struct Beat { double beats = 0, bpm = 140, amount = 0; };  // amount: 1 with a kick, less in a break, 0 in silence

//==============================================================================
struct Numbers { double peak = -120, rms = -120, dynamics = -120, lufs = -120; };   // -120 = nothing to show

class Loudness
{
public:
    void prepare (double sampleRate);
    void process (const float* left, const float* right, int n);
    void silence();                                       // audio stopped: the last three seconds are gone
    void reset();                                         // highest peak and whole track start again
    Numbers numbers (bool wholeTrack) const;              // RMS and dynamics: last three seconds
    bool takeOver() { return std::exchange (over, false); }   // something went above 0 dBFS

private:
    struct Filter { double b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2 = 0; double run (double, std::array<double, 2>&) const; };
    struct Step { double peak = 0, power = 0, weighted = 0; };
    void finishStep();
    double sr = 0, highest = 0;
    int step = 4800, inStep = 0, at = 0, count = 0;
    Filter shelf, lowCut;
    std::array<std::array<double, 2>, 4> state {};
    Step now;
    std::array<Step, 30> recent {};                       // three seconds in steps of 100 ms
    std::array<std::pair<double, double>, 900> bins {};   // how many blocks and how much energy, every 0.1 LU
    bool over = false;
};

class StereoField                                         // width, phase and the slow needle of a VU meter
{
public:
    static constexpr int columns = 51;
    void prepare (double sampleRate);
    void process (const float* left, const float* right, int n);
    void silence();
    double correlation (int band) const;                  // 0 = everything, 1 = below 200 Hz; -1 to +1
    bool hears (int band) const;
    double vuDb (int channel) const;                      // 0, 1 or 2 = both
    double worst (int band) const { return low3[(size_t) band].value; }          // the lowest moment: stays 3 s, then drifts back
    bool alarm (int band) const { return low3[(size_t) band].alarm > 0; }        // below zero in the last 3 s
    double lowest (int band) const { return low3[(size_t) band].ever; }          // since reset; 2 = nothing yet
    double vuTop (int channel) const { return top[(size_t) channel].value; }     // highest needle: stays 2 s, then falls
    bool lamp (int channel) const { return top[(size_t) channel].lamp > 0; }     // above 0 VU in the last 2 s
    double peakDb (int channel) const;                    // since reset
    void setReference (double dbfs) { reference = dbfs; }
    void resetMarks();
    float density (int x, int y) const { return cloud[(size_t) (y * columns + x)]; }
private:
    double sr = 0, loudest = 0;
    int decayEvery = 480, sinceDecay = 0;
    std::array<double, 4> low {};
    std::array<double, 2> average {};
    std::array<std::array<double, 3>, 2> sums {}, quick {};
    struct Low { double value = 1, age = 0, alarm = 0, ever = 2; };
    struct Top { double value = -100, age = 0, lamp = 0; };
    std::array<Low, 2> low3 {};
    std::array<Top, 3> top {};
    std::array<double, 2> peak {};
    double reference = -18;
    void marks (double dt);
    std::array<float, columns * 16> cloud {};
};

struct Stopwatch                                          // times in seconds, from any steady clock
{
    double before = 0, since = 0;
    bool running = false;
    double seconds (double now) const { return before + (running ? now - since : 0); }
    void start (double now) { if (! running) { since = now; running = true; } }
    void pause (double now) { before = seconds (now); running = false; }
    void reset() { *this = {}; }
};
juce::String clockText (double seconds);                  // 4:05 or 1:04:05
double parseCountdown (const juce::String&, double secondsOfDay);   // "25" minutes or "21:30"; 0 = not understood

struct Now { int hour = 0, minute = 0, second = 0, weekday = 0, day = 1, month = 0; juce::String weekdayName { "WED" }, monthName { "DEC" }; };
struct LearnShow
{
    enum Phase { none, files, listening, ready, failed } phase = none;
    double age = 0;                                       // seconds since this phase began
    int seconds = 0, done = 0, total = 0;
    bool quiet = false;
};

//==============================================================================
struct TextMask { int width = 0; std::vector<std::uint8_t> on; };
TextMask makeText (const juce::String&);                   // 16 LEDs high

struct Animation;                                          // Presets.h
struct Show                                               // what the moving scenes need
{
    Beat beat;
    TextMask text;
    int colour = 0;                                       // 0 = rainbow
    bool scroll = true;
    float speed = 5;
    bool turned = false;                                  // panel standing on its other short side
    Numbers numbers;
    int sign = 0;                                         // on air, recording, do not disturb
    Now now;
    double timer = 0, left = 600, total = 600;
    bool timing = false, counting = false;
    const StereoField* stereo = nullptr;
    const Animation* animation = nullptr;                 // none = the heart
    int tint = 0;                                         // 0 = original colours
    double motion = 1;                                    // speed of the scenes
    double vuReference = -8;                              // dBFS at 0 VU
    Weather weather;
    int forecast = 0;                                     // now, next hours, week
    juce::String weekdays { "SUN MON TUE WED THU FRI SAT" };
    AiShow ai;
    PrintShow printer;
    double clock = 0;                                     // seconds, for motion without music
};

enum class View { balance, meter, spectrum, amber, ice, dancers, crowd, metal, text, hologram, numbers, onAir, clock, timer, countdown, stereo, mono, vu, lights, dj, lufs, weather, console, animation,
                  aiStatus, aiChat, aiCache, aiUsage, printer };
constexpr int numViews = 29;
inline bool isAi (View v) { return v >= View::aiStatus && v <= View::aiUsage; }
inline bool isMix (View v) { return v <= View::ice || v == View::numbers || v == View::lufs || (v >= View::stereo && v <= View::vu); }
inline bool isScene (View v) { return (v >= View::dancers && v <= View::metal) || v == View::hologram || v == View::lights || v == View::dj || v == View::console || v == View::animation; }
inline bool hasTint (View v) { return isScene (v) || (v >= View::spectrum && v <= View::ice); }   // elsewhere the colours mean something
inline bool needsSound (View v) { return isMix (v) || isScene (v); }                             // goes dark after a long silence
extern const std::array<Rgb, 9> textColours;
void recolour (Frame&, int x0, int width, Rgb);            // same light and shade, one colour; white stays white

class ViewRenderer                                         // one per screen area: keeps its own motion
{
public:
    void draw (Frame&, int x0, int width, View, const Analyzer&, const Genre&, float gainDb, double dt, const Show& = {});
private:
    void drawBalance (Frame&, int, int, const Analyzer&, const Genre&, double clock);
    void drawMeter (Frame&, int, int, const Analyzer&);
    void drawBars (Frame&, int, int, View, const Analyzer&, float, double);
    void drawText (Frame&, int, int, const Show&, double);
    std::vector<double> bar, peak, wait;
    double position = 0;
};
void drawDancers (Frame&, int x0, int width, const Beat&);
void drawCrowd (Frame&, int x0, int width, const Beat&);
void drawMetal (Frame&, int x0, int width, const Beat&);
void drawHologram (Frame&, const Beat&, bool turned);      // whole panel, standing upright
void drawLights (Frame&, int x0, int width, const Beat&);
void drawDJ (Frame&, int x0, int width, const Beat&);
void drawConsole (Frame&, int x0, int width, const Beat&);
void drawStereo (Frame&, int x0, int width, const StereoField&);
void drawCorrelator (Frame&, int x0, int width, const StereoField&);
void drawVU (Frame&, int x0, int width, const StereoField&, double reference);
void drawNumbers (Frame&, int x0, int width, const Numbers&);
void drawLufs (Frame&, int x0, int width, const Numbers&);
void drawWeather (Frame&, int x0, int width, const Show&);
void drawSign (Frame&, int x0, int width, int sign);
void drawAiStatus (Frame&, int x0, int width, const AiShow&, double clock);
void drawAiChat (Frame&, int x0, int width, const AiShow&);
void drawAiCache (Frame&, int x0, int width, const AiShow&, double clock);
void drawAiUsage (Frame&, int x0, int width, const AiShow&);
bool drawAiAlert (Frame&, const AiShow&, double clock);    // whole panel; false = nothing to say
void drawPrinter (Frame&, int x0, int width, const PrintShow&, double clock);
void drawClock (Frame&, int x0, int width, const Now&);
void drawTimer (Frame&, int x0, int width, double seconds, bool running);
void drawCountdown (Frame&, int x0, int width, double left, double total, bool running);
void drawLearn (Frame&, const LearnShow&);                 // whole panel
void drawClip (Frame&);                                    // the dark LEDs turn red
} // namespace led
