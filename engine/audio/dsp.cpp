#include "dsp.h"
#include <algorithm>
#include <cmath>

namespace cutora::dsp {

void Biquad::set(double b0, double b1, double b2, double a0, double a1, double a2)
{
    m_b0 = b0 / a0; m_b1 = b1 / a0; m_b2 = b2 / a0; m_a1 = a1 / a0; m_a2 = a2 / a0;
}

// Coefficients from Robert Bristow-Johnson's Audio EQ Cookbook.
void Biquad::lowShelf(double hz, double db)
{
    const double A = std::pow(10, db / 40), w = 2 * M_PI * hz / kSampleRate, c = std::cos(w), s = std::sin(w) * std::sqrt(2) * std::sqrt(A);
    set(A * ((A + 1) - (A - 1) * c + s), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - s), (A + 1) + (A - 1) * c + s, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - s);
}
void Biquad::highShelf(double hz, double db)
{
    const double A = std::pow(10, db / 40), w = 2 * M_PI * hz / kSampleRate, c = std::cos(w), s = std::sin(w) * std::sqrt(2) * std::sqrt(A);
    set(A * ((A + 1) + (A - 1) * c + s), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - s), (A + 1) - (A - 1) * c + s, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - s);
}
void Biquad::peak(double hz, double q, double db)
{
    const double A = std::pow(10, db / 40), w = 2 * M_PI * hz / kSampleRate, al = std::sin(w) / (2 * q);
    set(1 + al * A, -2 * std::cos(w), 1 - al * A, 1 + al / A, -2 * std::cos(w), 1 - al / A);
}
void Biquad::highPass(double hz)
{
    const double w = 2 * M_PI * hz / kSampleRate, c = std::cos(w), al = std::sin(w) / std::sqrt(2);
    set((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
}
void Biquad::run(float *x, int frames)
{
    for (int i = 0; i < frames; ++i)
        for (int k = 0; k < 2; ++k) {
            const double in = x[i * 2 + k], out = m_b0 * in + m_z[k][0];
            m_z[k][0] = m_b1 * in - m_a1 * out + m_z[k][1];
            m_z[k][1] = m_b2 * in - m_a2 * out;
            x[i * 2 + k] = float(out);
        }
}

void Compressor::run(float *x, int frames, double amount)
{
    const double threshold = -14 - 18 * amount, ratio = 1 + 5 * amount;
    const double makeup = -threshold * (1 - 1 / ratio) * 0.5;
    static const double attack = std::exp(-1.0 / (0.004 * kSampleRate)), release = std::exp(-1.0 / (0.12 * kSampleRate));
    for (int i = 0; i < frames; ++i) {
        const double level = std::max(std::abs(x[i * 2]), std::abs(x[i * 2 + 1]));
        m_env = level > m_env ? attack * m_env + (1 - attack) * level : release * m_env + (1 - release) * level;
        const double db = 20 * std::log10(m_env + 1e-9), over = std::max(0.0, db - threshold);
        const float g = float(std::pow(10, (makeup - over * (1 - 1 / ratio)) / 20));
        x[i * 2] *= g;
        x[i * 2 + 1] *= g;
    }
}

void Limiter::reset()
{
    m_delay.assign(size_t(kDelay) * 2, 0.f);
    m_peaks.assign(kDelay, 0.f);
    m_pos = 0;
    m_gain = 1;
}

void Limiter::run(float *x, int frames)
{
    constexpr float ceiling = 0.985f;
    static const double release = 1 - std::exp(-1.0 / (0.08 * kSampleRate));
    for (int i = 0; i < frames; ++i) {
        m_peaks[m_pos] = std::max(std::abs(x[i * 2]), std::abs(x[i * 2 + 1]));
        // The window is only searched when something is loud enough to matter.
        float peak = m_peaks[m_pos];
        if (m_gain < 1 || peak > ceiling)
            peak = *std::max_element(m_peaks.begin(), m_peaks.end());
        const double want = peak > ceiling ? ceiling / peak : 1;
        m_gain = want < m_gain ? std::max(want, m_gain - (1 - want) * 4 / kDelay) : m_gain + (want - m_gain) * release;
        if (m_gain > 0.99999)
            m_gain = 1;
        for (int k = 0; k < 2; ++k) {
            const float out = m_delay[m_pos * 2 + k];
            m_delay[m_pos * 2 + k] = x[i * 2 + k];
            x[i * 2 + k] = m_gain == 1 ? std::clamp(out, -1.f, 1.f) : std::clamp(float(out * m_gain), -1.f, 1.f);
        }
        m_pos = (m_pos + 1) % kDelay;
    }
}

NoiseReducer::NoiseReducer() : m_window(kSize), m_time(kSize + 2), m_freq(kSize / 2 + 1)
{
    const float one = 1, inv = 1.f / kSize;
    av_tx_init(&m_fwd, &m_fwdFn, AV_TX_FLOAT_RDFT, 0, kSize, &one, AV_TX_UNALIGNED);
    av_tx_init(&m_inv, &m_invFn, AV_TX_FLOAT_RDFT, 1, kSize, &inv, AV_TX_UNALIGNED);
    for (int i = 0; i < kSize; ++i) // root-Hann on both sides adds up to 2 at 75 % overlap
        m_window[i] = float(std::sqrt(0.5 - 0.5 * std::cos(2 * M_PI * i / kSize)) * std::sqrt(0.5));
    reset();
}
NoiseReducer::~NoiseReducer()
{
    av_tx_uninit(&m_fwd);
    av_tx_uninit(&m_inv);
}

void NoiseReducer::reset()
{
    for (Channel &c : m_ch) {
        c.in.assign(kSize, 0.f);
        c.out.assign(kSize, 0.f);
        c.floor.assign(kSize / 2 + 1, 0.f);
        c.smooth.assign(kSize / 2 + 1, 0.f);
        c.gain.assign(kSize / 2 + 1, 1.f);
    }
    m_fill = 0;
    m_blocks = 0;
}

void NoiseReducer::block(Channel &c, double amount)
{
    for (int i = 0; i < kSize; ++i)
        m_time[i] = c.in[i] * m_window[i];
    m_fwdFn(m_fwd, m_freq.data(), m_time.data(), sizeof(float));
    const float deepest = float(std::pow(10, -(6 + 30 * amount) / 20)), over = float(1.5 + 2.5 * amount);
    for (int k = 0; k <= kSize / 2; ++k) {
        const float mag = std::hypot(m_freq[k].re, m_freq[k].im);
        // The first windows are partly empty; learn from the ones after them.
        c.smooth[k] = m_blocks < 4 ? mag : 0.8f * c.smooth[k] + 0.2f * mag;
        // The floor drops at once and creeps up slowly, so speech does not raise it.
        if (m_blocks < 16 || c.smooth[k] < c.floor[k])
            c.floor[k] = c.smooth[k];
        else
            c.floor[k] = std::min(c.floor[k] * 1.0022f + 1e-9f, c.smooth[k]);
        const float snr = mag / (c.floor[k] * over + 1e-9f);
        const float want = std::clamp((snr - 0.7f) / 1.1f, deepest, 1.f);
        c.gain[k] += (want - c.gain[k]) * (want > c.gain[k] ? 0.6f : 0.25f);
    }
    for (int k = 0; k <= kSize / 2; ++k) { // neighbours together: no "musical" chirps
        const float g = (c.gain[std::max(0, k - 1)] + 2 * c.gain[k] + c.gain[std::min(kSize / 2, k + 1)]) / 4;
        m_freq[k].re *= g;
        m_freq[k].im *= g;
    }
    m_invFn(m_inv, m_time.data(), m_freq.data(), sizeof(AVComplexFloat));
    for (int i = 0; i < kSize; ++i)
        c.out[i] += m_time[i] * m_window[i];
}

void NoiseReducer::run(float *x, int frames, double amount)
{
    for (int i = 0; i < frames; ++i) {
        for (int k = 0; k < 2; ++k) {
            m_ch[k].in[kSize - kHop + m_fill] = x[i * 2 + k];
            x[i * 2 + k] = m_ch[k].out[m_fill];
        }
        if (++m_fill < kHop)
            continue;
        m_fill = 0;
        for (Channel &c : m_ch) {
            std::copy(c.out.begin() + kHop, c.out.end(), c.out.begin());
            std::fill(c.out.end() - kHop, c.out.end(), 0.f);
            block(c, amount);
            std::copy(c.in.begin() + kHop, c.in.end(), c.in.begin());
        }
        ++m_blocks;
    }
}

} // namespace cutora::dsp
