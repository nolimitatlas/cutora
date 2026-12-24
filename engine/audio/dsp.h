#pragma once
#include "../media/ffmpeg.h"
#include <vector>

namespace cutora::dsp {

// Second-order filter for interleaved stereo.
class Biquad {
public:
    void lowShelf(double hz, double db);
    void highShelf(double hz, double db);
    void peak(double hz, double q, double db);
    void highPass(double hz);
    void run(float *x, int frames);
    void reset() { m_z[0][0] = m_z[0][1] = m_z[1][0] = m_z[1][1] = 0; }

private:
    void set(double b0, double b1, double b2, double a0, double a1, double a2);
    double m_b0 = 1, m_b1 = 0, m_b2 = 0, m_a1 = 0, m_a2 = 0;
    double m_z[2][2] = {};
};

// Evens out loud and quiet parts. `amount` 0..1.
class Compressor {
public:
    void run(float *x, int frames, double amount);
    void reset() { m_env = 0; }

private:
    double m_env = 0;
};

// Keeps the final mix from clipping, with a short look-ahead so it stays inaudible.
class Limiter {
public:
    static constexpr int kDelay = kSampleRate / 400;
    Limiter() { reset(); }
    void run(float *x, int frames); // output is kDelay frames late
    void reset();

private:
    std::vector<float> m_delay, m_peaks;
    int m_pos = 0;
    double m_gain = 1;
};

// Removes steady background noise such as hiss, hum and fans by tracking the
// quietest level of every frequency. Output is kLatency frames late.
class NoiseReducer {
public:
    static constexpr int kSize = 1024, kHop = 256, kLatency = kSize;
    NoiseReducer();
    ~NoiseReducer();
    void run(float *x, int frames, double amount);
    void reset();

private:
    struct Channel {
        std::vector<float> in, out, floor, smooth, gain;
    };
    void block(Channel &c, double amount);
    AVTXContext *m_fwd = nullptr, *m_inv = nullptr;
    av_tx_fn m_fwdFn = nullptr, m_invFn = nullptr;
    std::vector<float> m_window, m_time;
    std::vector<AVComplexFloat> m_freq;
    Channel m_ch[2];
    int m_fill = 0;
    qint64 m_blocks = 0;
};

} // namespace cutora::dsp
