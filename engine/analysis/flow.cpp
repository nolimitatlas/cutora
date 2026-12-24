#include "flow.h"
#include <algorithm>
#include <cmath>

namespace cutora {

Gray Gray::from(const Picture &p, int shortSide)
{
    const double k = std::min(1., double(shortSide) / std::min(p.width, p.height));
    const int w = std::max(16, int(std::lround(p.width * k))), h = std::max(16, int(std::lround(p.height * k)));
    Gray g;
    g.w = w;
    g.h = h;
    g.px.resize(size_t(w) * h);
    ff::Sws sws(sws_getContext(p.width, p.height, pixelFormat(p), w, h, AV_PIX_FMT_GRAY8, SWS_AREA, nullptr, nullptr, nullptr));
    if (!sws)
        return g;
    uint8_t *dst[] = {g.px.data()};
    const int stride[] = {w};
    sws_scale(sws.get(), p.data, p.stride, 0, p.height, dst, stride);
    if (p.rotation == 0)
        return g;
    Gray r;
    r.w = p.rotation % 180 ? h : w;
    r.h = p.rotation % 180 ? w : h;
    r.px.resize(g.px.size());
    for (int y = 0; y < r.h; ++y)
        for (int x = 0; x < r.w; ++x)
            r.px[size_t(y) * r.w + x] = p.rotation == 90 ? g.at(y, h - 1 - x) : p.rotation == 180 ? g.at(w - 1 - x, h - 1 - y) : g.at(w - 1 - y, x);
    return r;
}

Pyramid::Pyramid(Gray base)
{
    level.push_back(std::move(base));
    while (std::min(level.back().w, level.back().h) >= 48 && level.size() < 5) {
        const Gray &a = level.back();
        Gray b;
        b.w = a.w / 2;
        b.h = a.h / 2;
        b.px.resize(size_t(b.w) * b.h);
        for (int y = 0; y < b.h; ++y)
            for (int x = 0; x < b.w; ++x)
                b.px[size_t(y) * b.w + x] = uint8_t((a.at(2 * x, 2 * y) + a.at(2 * x + 1, 2 * y) + a.at(2 * x, 2 * y + 1) + a.at(2 * x + 1, 2 * y + 1) + 2) / 4);
        level.push_back(std::move(b));
    }
}

Similarity Similarity::make(double tx, double ty, double angle, double scale) { return {scale * std::cos(angle), scale * std::sin(angle), tx, ty}; }

Similarity Similarity::inverted() const
{
    const double d = std::max(1e-12, a * a + b * b);
    Similarity r{a / d, -b / d, 0, 0};
    const QPointF t = r.map({tx, ty});
    r.tx = -t.x();
    r.ty = -t.y();
    return r;
}

Similarity operator*(const Similarity &s, const Similarity &f)
{
    const QPointF t = s.map({f.tx, f.ty});
    return {s.a * f.a - s.b * f.b, s.b * f.a + s.a * f.b, t.x(), t.y()};
}

namespace flow {

std::vector<QPointF> features(const Gray &g, QRectF area, int most)
{
    constexpr int r = 3; // half the window
    const QRect box = area.toAlignedRect().intersected(QRect(r + 2, r + 2, g.w - 2 * r - 4, g.h - 2 * r - 4));
    if (box.width() < 2 || box.height() < 2)
        return {};
    // How strongly the brightness changes in the weaker direction (Shi–Tomasi)
    const int w = box.width(), h = box.height();
    const int gw = w + 2 * r, gh = h + 2 * r;
    std::vector<float> xx(size_t(gw + 1) * (gh + 1)), yy(xx.size()), xy(xx.size()); // running sums
    for (int y = 0; y < gh; ++y) {
        float sx = 0, sy = 0, sm = 0;
        for (int x = 0; x < gw; ++x) {
            const int px = box.x() - r + x, py = box.y() - r + y;
            const float dx = float(g.at(px + 1, py) - g.at(px - 1, py)) / 2, dy = float(g.at(px, py + 1) - g.at(px, py - 1)) / 2;
            sx += dx * dx;
            sy += dy * dy;
            sm += dx * dy;
            const size_t i = size_t(y + 1) * (gw + 1) + x + 1, up = i - size_t(gw + 1);
            xx[i] = xx[up] + sx;
            yy[i] = yy[up] + sy;
            xy[i] = xy[up] + sm;
        }
    }
    struct Spot {
        float score;
        int x, y;
    };
    // The best of each cell, so that points cover the whole area.
    const double cell = std::max(4., std::sqrt(double(w) * h / (most * 1.6)));
    const int cols = std::max(1, int(w / cell)), rows = std::max(1, int(h / cell));
    std::vector<Spot> best(size_t(cols) * rows, {0, 0, 0});
    const auto sum = [&](const std::vector<float> &s, int x, int y) {
        const size_t n = 2 * r + 1, a = size_t(y) * (gw + 1) + x, b = a + n * size_t(gw + 1);
        return s[b + n] - s[b] - s[a + n] + s[a];
    };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const float a = sum(xx, x, y), b = sum(yy, x, y), c = sum(xy, x, y);
            const float weak = (a + b - std::sqrt((a - b) * (a - b) + 4 * c * c)) / 2;
            Spot &s = best[size_t(std::min(rows - 1, int(y / cell))) * cols + std::min(cols - 1, int(x / cell))];
            if (weak > s.score)
                s = {weak, box.x() + x, box.y() + y};
        }
    std::sort(best.begin(), best.end(), [](const Spot &a, const Spot &b) { return a.score > b.score; });
    std::vector<QPointF> out;
    for (const Spot &s : best)
        if (int(out.size()) < most && s.score > std::max(best.front().score * 0.005f, 150.f))
            out.emplace_back(s.x, s.y);
    return out;
}

static float sample(const Gray &g, float x, float y)
{
    x = std::clamp(x, 0.f, float(g.w) - 1.001f);
    y = std::clamp(y, 0.f, float(g.h) - 1.001f);
    const int ix = int(x), iy = int(y);
    const float fx = x - float(ix), fy = y - float(iy);
    const uint8_t *p = &g.px[size_t(iy) * g.w + ix], *q = p + g.w;
    return (float(p[0]) * (1 - fx) + float(p[1]) * fx) * (1 - fy) + (float(q[0]) * (1 - fx) + float(q[1]) * fx) * fy;
}

// Lucas–Kanade: moves a small window until both pictures match below it.
static bool track(const Pyramid &a, const Pyramid &b, QPointF from, QPointF guess, QPointF *to)
{
    constexpr int r = 5, n = (2 * r + 1) * (2 * r + 1);
    float dx = float(guess.x() - from.x()), dy = float(guess.y() - from.y());
    const int levels = int(std::min(a.level.size(), b.level.size()));
    float error = 0;
    for (int l = levels - 1; l >= 0; --l) {
        const float k = 1.f / float(1 << l);
        const Gray &ga = a.level[size_t(l)], &gb = b.level[size_t(l)];
        // Pixel centres shift by half a pixel per halving.
        const float x = (float(from.x()) + .5f) * k - .5f, y = (float(from.y()) + .5f) * k - .5f;
        float v[n], ix[n], iy[n], xx = 0, yy = 0, xy = 0;
        int i = 0;
        for (int wy = -r; wy <= r; ++wy)
            for (int wx = -r; wx <= r; ++wx, ++i) {
                const float px = x + float(wx), py = y + float(wy);
                v[i] = sample(ga, px, py);
                ix[i] = (sample(ga, px + 1, py) - sample(ga, px - 1, py)) / 2;
                iy[i] = (sample(ga, px, py + 1) - sample(ga, px, py - 1)) / 2;
                xx += ix[i] * ix[i];
                yy += iy[i] * iy[i];
                xy += ix[i] * iy[i];
            }
        const float det = xx * yy - xy * xy;
        if (det < 1e3f) {
            if (l == 0)
                return false;
            continue; // nothing to hold on to at this size
        }
        float sx = dx * k, sy = dy * k;
        for (int it = 0; it < 12; ++it) {
            float ex = 0, ey = 0;
            error = 0;
            i = 0;
            for (int wy = -r; wy <= r; ++wy)
                for (int wx = -r; wx <= r; ++wx, ++i) {
                    const float d = v[i] - sample(gb, x + sx + float(wx), y + sy + float(wy));
                    ex += d * ix[i];
                    ey += d * iy[i];
                    error += std::abs(d);
                }
            const float mx = (yy * ex - xy * ey) / det, my = (xx * ey - xy * ex) / det;
            sx += mx;
            sy += my;
            if (mx * mx + my * my < 1e-4f)
                break;
        }
        dx = sx / k;
        dy = sy / k;
    }
    *to = from + QPointF(dx, dy);
    const Gray &g = b.base();
    return error / n < 14 && to->x() > 2 && to->y() > 2 && to->x() < g.w - 3 && to->y() < g.h - 3;
}

std::vector<Match> follow(const Pyramid &a, const Pyramid &b, const std::vector<QPointF> &points, const Similarity &guess)
{
    std::vector<Match> out;
    out.reserve(points.size());
    for (const QPointF &p : points) {
        QPointF q, back;
        // Going back must lead to the start; otherwise it was mistaken for something else.
        if (track(a, b, p, guess.map(p), &q) && track(b, a, q, p, &back) && std::hypot(back.x() - p.x(), back.y() - p.y()) < 0.6)
            out.push_back({p, q});
    }
    return out;
}

static bool fit(const std::vector<const Match *> &m, Similarity *s)
{
    QPointF ca, cb;
    for (const Match *k : m) {
        ca += k->from;
        cb += k->to;
    }
    ca /= double(m.size());
    cb /= double(m.size());
    double aa = 0, ab = 0, n = 0;
    for (const Match *k : m) {
        const QPointF p = k->from - ca, q = k->to - cb;
        aa += p.x() * q.x() + p.y() * q.y();
        ab += p.x() * q.y() - p.y() * q.x();
        n += p.x() * p.x() + p.y() * p.y();
    }
    if (n < 1)
        return false;
    s->a = aa / n;
    s->b = ab / n;
    s->tx = cb.x() - (s->a * ca.x() - s->b * ca.y());
    s->ty = cb.y() - (s->b * ca.x() + s->a * ca.y());
    return true;
}

bool agree(const std::vector<Match> &m, double tolerance, Similarity *out, double *share)
{
    if (share)
        *share = 0;
    if (m.size() < 4)
        return false;
    // Tries pairs of matches and keeps the movement with the most followers. The
    // sequence of pairs is fixed: the same video always gives the same result.
    quint32 seed = 12345;
    const auto pick = [&] { seed = seed * 1664525 + 1013904223; return size_t(seed >> 8) % m.size(); };
    std::vector<const Match *> best, now;
    Similarity s;
    for (int k = 0; k < 120; ++k) {
        const Match &p = m[pick()], &q = m[pick()];
        const QPointF d = p.from - q.from;
        if (d.x() * d.x() + d.y() * d.y() < 100 || !fit({&p, &q}, &s))
            continue;
        now.clear();
        for (const Match &x : m) {
            const QPointF e = s.map(x.from) - x.to;
            if (e.x() * e.x() + e.y() * e.y() < tolerance * tolerance)
                now.push_back(&x);
        }
        if (now.size() > best.size())
            best = now;
        if (best.size() > m.size() * 9 / 10)
            break;
    }
    if (best.size() < 4 || !fit(best, &s))
        return false;
    *out = s;
    if (share)
        *share = double(best.size()) / double(m.size());
    return true;
}

} // namespace flow
} // namespace cutora
