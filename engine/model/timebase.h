#pragma once
#include <QtGlobal>
#include <cmath>

namespace cutora {

// 1/705,600,000 s. Divides exactly by all common frame rates (including the
// 1000/1001 ones) and audio rates, so positions never drift from rounding.
using Ticks = qint64;
inline constexpr Ticks kSecond = 705'600'000;
inline constexpr int kSampleRate = 48'000;
inline constexpr Ticks kTicksPerSample = kSecond / kSampleRate;

inline Ticks fromSeconds(double s) { return Ticks(std::llround(s * double(kSecond))); }
inline double toSeconds(Ticks t) { return double(t) / double(kSecond); }

struct FrameRate {
    int num = 30;
    int den = 1;

    double fps() const { return double(num) / den; }
    Ticks frame() const { return kSecond * den / num; }
    Ticks at(qint64 index) const { return kSecond / num * den * index + (kSecond % num) * den * index / num; }
    qint64 indexAt(Ticks t) const { return qint64(std::floor(double(t) / double(frame()) + 1e-6)); }
    Ticks snap(Ticks t) const { return at(qint64(std::llround(double(t) / double(frame())))); }
    bool operator==(const FrameRate &) const = default;
};

} // namespace cutora
