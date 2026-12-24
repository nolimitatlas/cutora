#pragma once
#include "flow.h"

namespace cutora {

struct Span {
    Ticks from = 0, to = 0;
};
// Stretches quieter than `threshold` (dB below full scale) for at least `least`.
// `margin` of the quiet is left at both sides, so that words are not clipped.
std::vector<Span> findSilence(const QString &path, Ticks from, Ticks to, double threshold, Ticks least, Ticks margin, const Watch &w = {});

struct Beats {
    double tempo = 0; // per minute, 0: none found
    std::vector<Ticks> at;
};
Beats findBeats(const QString &path, Ticks from, Ticks to, const Watch &w = {});

// Two recordings of the same event: the moment in `b` that equals time 0 of `a`.
// `certainty` 0..1; below about 0.3 they probably have nothing in common.
struct Offset {
    Ticks shift = 0;
    double certainty = 0;
};
Offset soundOffset(const QString &a, const QString &b, const Watch &w = {});

} // namespace cutora
