#pragma once
#include "../media/videoreader.h"
#include <QPointF>
#include <QRectF>
#include <atomic>
#include <functional>
#include <vector>

namespace cutora {

// Passed to every analysis. All of them can take a while and run in the background.
struct Watch {
    std::function<void(double)> progress; // finished share, 0..1
    const std::atomic_bool *cancel = nullptr;
    bool stopped() const { return cancel && *cancel; }
    void at(double share) const
    {
        if (progress)
            progress(std::clamp(share, 0., 1.));
    }
};

// A small brightness picture, upright as displayed.
struct Gray {
    int w = 0, h = 0;
    std::vector<uint8_t> px;
    uint8_t at(int x, int y) const { return px[size_t(y) * w + x]; }
    static Gray from(const Picture &p, int shortSide);
};

// The same picture at halved sizes.
struct Pyramid {
    std::vector<Gray> level;
    Pyramid() = default;
    explicit Pyramid(Gray base);
    const Gray &base() const { return level.front(); }
};

// Turn, zoom and shift: p -> (a·x - b·y + tx, b·x + a·y + ty)
struct Similarity {
    double a = 1, b = 0, tx = 0, ty = 0;
    QPointF map(QPointF p) const { return {a * p.x() - b * p.y() + tx, b * p.x() + a * p.y() + ty}; }
    double angle() const { return std::atan2(b, a); }
    double scale() const { return std::hypot(a, b); }
    Similarity inverted() const;
    static Similarity make(double tx, double ty, double angle, double scale);
};
Similarity operator*(const Similarity &second, const Similarity &first); // first, then second

namespace flow {
// Places that can be recognised again, spread over `area` (pixels).
std::vector<QPointF> features(const Gray &g, QRectF area, int most);
struct Match {
    QPointF from, to;
};
// Finds `points` of one picture in another. `guess` tells roughly where to look.
std::vector<Match> follow(const Pyramid &a, const Pyramid &b, const std::vector<QPointF> &points, const Similarity &guess = {});
// The movement most matches agree on; `share` receives how many do (0..1).
bool agree(const std::vector<Match> &m, double tolerance, Similarity *out, double *share);
}

} // namespace cutora
