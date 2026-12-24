#include "sounds.h"
#include "../media/pcmreader.h"
#include "../media/probe.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>

namespace cutora {

std::vector<Span> findSilence(const QString &path, Ticks from, Ticks to, double threshold, Ticks least, Ticks margin, const Watch &w)
{
    const auto r = PcmReader::open(path);
    if (!r)
        return {};
    constexpr int kBlock = kSampleRate / 100;
    const double limit = std::pow(10., threshold / 20);
    std::vector<float> x(kBlock * 2);
    std::vector<Span> out;
    const qint64 a = from / kTicksPerSample, b = to / kTicksPerSample;
    qint64 quietFrom = -1;
    const auto close = [&](qint64 end) {
        if (quietFrom < 0)
            return;
        Span s{quietFrom * kTicksPerSample, end * kTicksPerSample};
        quietFrom = -1;
        if (s.to - s.from < least)
            return;
        // At the very beginning and end there is no word to protect on the outer side.
        if (s.from > from)
            s.from += margin;
        if (s.to < b * kTicksPerSample)
            s.to -= margin;
        if (s.to > s.from)
            out.push_back(s);
    };
    int loud = 0;
    qint64 loudFrom = 0;
    for (qint64 at = a; at < b; at += kBlock) {
        if (w.stopped())
            return {};
        const int n = int(std::min<qint64>(kBlock, b - at));
        r->read(at, n, x.data());
        double e = 0;
        for (int i = 0; i < n * 2; ++i)
            e += double(x[i]) * x[i];
        if (std::sqrt(e / (n * 2)) < limit) {
            if (quietFrom < 0)
                quietFrom = at;
            loud = 0;
        } else {
            if (!loud++)
                loudFrom = at;
            if (loud >= 3) // a click of 20 ms does not end a silence
                close(loudFrom);
        }
        if ((at - a) % (kBlock * 500) == 0)
            w.at(double(at - a) / double(std::max<qint64>(1, b - a)));
    }
    close(loud ? loudFrom : b);
    return out;
}

namespace {
// Plain power-of-two transform; analysis is not time critical.
void fft(std::vector<std::complex<float>> &a, bool inverse = false)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        std::vector<std::complex<float>> turn(len / 2);
        for (size_t k = 0; k < len / 2; ++k)
            turn[k] = std::polar(1.f, float((inverse ? 2 : -2) * std::numbers::pi * double(k) / double(len)));
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k) {
                const auto u = a[i + k], v = a[i + k + len / 2] * turn[k];
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
            }
    }
    if (inverse)
        for (auto &v : a)
            v /= float(n);
}

// How much new sound begins at every moment, 100 values per second.
constexpr int kHop = kSampleRate / 100, kSize = 2048;
std::vector<float> onsets(const QString &path, qint64 from, qint64 to, const Watch &w, double share0, double share1)
{
    const auto r = PcmReader::open(path);
    if (!r)
        return {};
    std::vector<float> out, x(kSize * 2), window(kSize);
    for (int i = 0; i < kSize; ++i)
        window[size_t(i)] = float(0.5 - 0.5 * std::cos(2 * std::numbers::pi * i / kSize));
    constexpr int kBands = 24;
    std::array<int, kBands + 1> edge{};
    for (int i = 0; i <= kBands; ++i) // evenly spaced as heard, 40 Hz to 12 kHz
        edge[size_t(i)] = std::max(i ? edge[size_t(i) - 1] + 1 : 1, int(40 * std::pow(300., double(i) / kBands) * kSize / kSampleRate));
    std::array<float, kBands> last{};
    std::vector<std::complex<float>> f(kSize);
    const qint64 n = std::max<qint64>(0, (to - from) / kHop);
    for (qint64 k = 0; k < n; ++k) {
        if (w.stopped())
            return {};
        r->read(from + k * kHop - kSize / 2, kSize, x.data());
        for (int i = 0; i < kSize; ++i)
            f[size_t(i)] = (x[size_t(i) * 2] + x[size_t(i) * 2 + 1]) * window[size_t(i)];
        fft(f);
        float sum = 0;
        for (int b = 0; b < kBands; ++b) {
            float e = 0;
            for (int i = edge[size_t(b)]; i < edge[size_t(b) + 1]; ++i)
                e += std::norm(f[size_t(i)]);
            const float l = std::log10(1 + e);
            if (k > 0)
                sum += std::max(0.f, l - last[size_t(b)]);
            last[size_t(b)] = l;
        }
        out.push_back(sum);
        if (k % 200 == 0)
            w.at(share0 + (share1 - share0) * double(k) / double(n));
    }
    return out;
}

// Removes the slowly varying level and scales to unit deviation.
void normalise(std::vector<float> &v, int radius)
{
    const int n = int(v.size());
    std::vector<double> run(size_t(n) + 1);
    for (int i = 0; i < n; ++i)
        run[size_t(i) + 1] = run[size_t(i)] + v[size_t(i)];
    double sq = 0;
    std::vector<float> o(v.size());
    for (int i = 0; i < n; ++i) {
        const int a = std::max(0, i - radius), b = std::min(n, i + radius + 1);
        o[size_t(i)] = v[size_t(i)] - float((run[size_t(b)] - run[size_t(a)]) / (b - a));
        sq += double(o[size_t(i)]) * o[size_t(i)];
    }
    const float k = sq > 0 ? float(1 / std::sqrt(sq / std::max(1, n))) : 0;
    for (int i = 0; i < n; ++i)
        v[size_t(i)] = o[size_t(i)] * k;
}
} // namespace

Beats findBeats(const QString &path, Ticks from, Ticks to, const Watch &w)
{
    Beats out;
    std::vector<float> on = onsets(path, from / kTicksPerSample, to / kTicksPerSample, w, 0, 0.95);
    const int n = int(on.size());
    if (n < 300 || *std::max_element(on.begin(), on.end()) < 0.3f)
        return out;
    normalise(on, 40);
    for (float &v : on)
        v = std::max(v, 0.f);
    // Tempo: the distance at which the pattern of onsets repeats best, with a
    // preference for the speeds people tap their feet at.
    double best = 0;
    int lag = 0;
    std::vector<double> ac(220);
    for (int l = 25; l < 220; ++l) {
        double s = 0;
        for (int i = 0; i + l < n; ++i)
            s += double(on[size_t(i)]) * on[size_t(i + l)];
        ac[size_t(l)] = s / (n - l);
    }
    for (int l = 28; l <= 150; ++l) {
        const double octave = std::log2(6000. / l / 120);
        const double twice = 2 * l < 219 ? std::max({ac[size_t(2 * l - 1)], ac[size_t(2 * l)], ac[size_t(2 * l + 1)]}) : 0;
        const double s = (ac[size_t(l)] + 0.5 * twice) * std::exp(-0.5 * octave * octave / (0.9 * 0.9));
        if (s > best) {
            best = s;
            lag = l;
        }
    }
    if (best < 0.06 || lag == 0)
        return out;
    // Beats: the sequence that hits strong onsets while keeping the distance (Ellis).
    std::vector<double> score(static_cast<size_t>(n));
    std::vector<int> prev(size_t(n), -1);
    for (int i = 0; i < n; ++i) {
        double top = 0;
        for (int j = i - 2 * lag; j <= i - lag / 2; ++j) {
            if (j < 0)
                continue;
            const double d = std::log(double(i - j) / lag), s = score[size_t(j)] - 14 * d * d;
            if (s > top) {
                top = s;
                prev[size_t(i)] = j;
            }
        }
        score[size_t(i)] = on[size_t(i)] + top;
    }
    int i = int(std::max_element(score.end() - std::min(n, 2 * lag), score.end()) - score.begin());
    std::vector<int> beats;
    for (; i >= 0; i = prev[size_t(i)])
        beats.push_back(i);
    std::reverse(beats.begin(), beats.end());
    // Silence before and after the music has no beats.
    double mean = 0;
    for (int b : beats)
        mean += on[size_t(b)];
    mean /= double(std::max<size_t>(1, beats.size()));
    const auto weak = [&](int b) { return *std::max_element(on.begin() + std::max(0, b - 2), on.begin() + std::min(n, b + 3)) < mean * 0.25; };
    while (!beats.empty() && weak(beats.front()))
        beats.erase(beats.begin());
    while (!beats.empty() && weak(beats.back()))
        beats.pop_back();
    if (beats.size() < 4)
        return out;
    out.tempo = 6000. * double(beats.size() - 1) / (beats.back() - beats.front());
    for (int b : beats) {
        // The window reacts a little before the sound begins; the steepest rise is where it is felt.
        double shift = 0;
        if (b > 0 && b + 1 < n) {
            const double l = on[size_t(b) - 1], c = on[size_t(b)], r = on[size_t(b) + 1], d = l - 2 * c + r;
            shift = d < -1e-6 ? std::clamp(0.5 * (l - r) / d, -0.5, 0.5) : 0;
        }
        out.at.push_back(from + Ticks((b + shift + 1.0) * double(kSecond) / 100));
    }
    w.at(1);
    return out;
}

Offset soundOffset(const QString &a, const QString &b, const Watch &w)
{
    const auto ma = probeMedia(a), mb = probeMedia(b);
    if (!ma || !mb)
        return {};
    const qint64 na = ma->duration / kTicksPerSample, nb = mb->duration / kTicksPerSample;
    std::vector<float> x = onsets(a, 0, na, w, 0, 0.45), y = onsets(b, 0, nb, w, 0.45, 0.9);
    if (x.size() < 50 || y.size() < 50)
        return {};
    normalise(x, 60);
    normalise(y, 60);
    size_t n = 1;
    while (n < x.size() + y.size())
        n <<= 1;
    std::vector<std::complex<float>> fx(n), fy(n);
    std::copy(x.begin(), x.end(), fx.begin());
    std::copy(y.begin(), y.end(), fy.begin());
    fft(fx);
    fft(fy);
    for (size_t i = 0; i < n; ++i)
        fx[i] = std::conj(fx[i]) * fy[i];
    fft(fx, true);
    // Overlaps shorter than a second (or a third of the shorter file) prove nothing.
    const qint64 least = std::min<qint64>(300, qint64(std::min(x.size(), y.size())) / 3);
    double top = 0;
    qint64 shift = 0;
    for (qint64 s = -qint64(x.size()) + least; s <= qint64(y.size()) - least; ++s) {
        const qint64 overlap = std::min<qint64>(qint64(x.size()), qint64(y.size()) - s) - std::max<qint64>(0, -s);
        const double v = fx[size_t((s + qint64(n)) % qint64(n))].real() / double(overlap) * std::sqrt(double(overlap) / double(std::min(x.size(), y.size())));
        if (v > top) {
            top = v;
            shift = s;
        }
    }
    // Then to the sample, on the loudest second of what both have in common.
    Offset out{shift * kHop * kTicksPerSample, std::clamp(top, 0., 1.)};
    const qint64 from = std::max<qint64>(0, -shift), to = std::min<qint64>(qint64(x.size()), qint64(y.size()) - shift);
    double loudest = -1;
    qint64 best = from;
    for (qint64 k = from; k + 100 <= to; k += 25) {
        double e = 0;
        for (qint64 i = k; i < k + 100; ++i)
            e += std::max(0.f, x[size_t(i)]) * std::max(0.f, y[size_t(i + shift)]);
        if (e > loudest) {
            loudest = e;
            best = k;
        }
    }
    const auto ra = PcmReader::open(a), rb = PcmReader::open(b);
    constexpr int kLen = kSampleRate, kReach = kHop * 2;
    std::vector<float> pa(kLen * 2), pb((kLen + 2 * kReach) * 2);
    ra->read(best * kHop, kLen, pa.data());
    rb->read((best + shift) * kHop - kReach, kLen + 2 * kReach, pb.data());
    double most = 0;
    for (int d = 0; d <= 2 * kReach; ++d) {
        double s = 0, e = 1e-9;
        for (int i = 0; i < kLen; i += 3) {
            const double u = pa[size_t(i) * 2] + pa[size_t(i) * 2 + 1], v = pb[size_t(i + d) * 2] + pb[size_t(i + d) * 2 + 1];
            s += u * v;
            e += v * v;
        }
        s = std::abs(s) / std::sqrt(e);
        if (s > most) {
            most = s;
            out.shift = ((best + shift) * kHop - kReach + d - best * kHop) * kTicksPerSample;
        }
    }
    w.at(1);
    return out;
}

} // namespace cutora
