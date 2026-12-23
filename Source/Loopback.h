// Records what the PC is playing (Spotify, YouTube...) through the default Windows output.
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <vector>

namespace led
{
class StereoFifo                                           // one writer, one reader, never blocks
{
public:
    StereoFifo() : fifo (1 << 16), l (1 << 16), r (1 << 16) {}

    void push (const float* left, const float* right, int n)
    {
        const auto scope = fifo.write (juce::jmin (n, fifo.getFreeSpace()));
        copy (left, right, scope.startIndex1, 0, scope.blockSize1);
        copy (left, right, scope.startIndex2, scope.blockSize1, scope.blockSize2);
    }
    int pull (std::vector<float>& left, std::vector<float>& right)
    {
        const auto scope = fifo.read (fifo.getNumReady());
        const int n = scope.blockSize1 + scope.blockSize2;
        left.resize ((size_t) n);
        right.resize ((size_t) n);
        int i = 0;
        scope.forEach ([&] (int k) { left[(size_t) i] = l[(size_t) k]; right[(size_t) i++] = r[(size_t) k]; });
        return n;
    }
    std::atomic<double> rate { 48000 };

private:
    void copy (const float* left, const float* right, int to, int from, int n)
    {
        for (int i = 0; i < n; ++i) { l[(size_t) (to + i)] = left[from + i]; r[(size_t) (to + i)] = right[from + i]; }
    }
    juce::AbstractFifo fifo;
    std::vector<float> l, r;
};

class Loopback : private juce::Thread
{
public:
    explicit Loopback (StereoFifo& f) : juce::Thread ("Studio LED PC audio"), fifo (f) {}
    ~Loopback() override { stop(); }
    void start() { if (! isThreadRunning()) startThread(); }
    void stop() { stopThread (3000); }
    bool isRunning() const { return running; }

private:
    void run() override;
    void capture();
    StereoFifo& fifo;
    std::atomic<bool> running { false };
};
} // namespace led
