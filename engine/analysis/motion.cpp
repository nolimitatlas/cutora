#include "motion.h"
#include "../media/cache.h"
#include <QDataStream>
#include <QFile>
#include <QSaveFile>
#include <algorithm>
#include <array>
#include <cmath>

namespace cutora {

static constexpr quint32 kVersion = 0x43505431; // changes with the method, so that old results are not used

CameraPath CameraPath::compute(const QString &path, const Watch &w)
{
    CameraPath out;
    const auto r = VideoReader::open(path, {});
    if (!r)
        return out;
    const double total = double(std::max<Ticks>(1, r->duration()));
    Pyramid last;
    Ticks t = 0;
    while (const PicturePtr p = r->next(&t)) {
        if (w.stopped())
            return {};
        Pyramid now(Gray::from(*p, 270));
        const double h = now.base().h, cx = (now.base().w - 1) / 2., cy = (h - 1) / 2.;
        Step s;
        s.t = t;
        if (last.level.empty()) {
            out.aspect = double(p->displayWidth()) / p->displayHeight();
            s.cut = true;
        } else {
            const Gray &g = last.base();
            const auto m = flow::follow(last, now, flow::features(g, QRectF(0, 0, g.w, g.h), 160));
            Similarity k;
            double share = 0;
            if (flow::agree(m, 0.8, &k, &share) && share > 0.25 && k.scale() > 0.7 && k.scale() < 1.4) {
                const QPointF c = k.map({cx, cy}); // where the centre went
                s.dx = float((c.x() - cx) / h);
                s.dy = float((c.y() - cy) / h);
                s.angle = float(k.angle());
                s.zoom = float(std::log(k.scale()));
            } else {
                // Plain areas have nothing to follow; a cut changes the whole picture.
                double d = 0;
                const Gray &a = last.level.back(), &b = now.level.back();
                for (size_t i = 0; i < a.px.size(); ++i)
                    d += std::abs(int(a.px[i]) - int(b.px[i]));
                s.cut = d / double(a.px.size()) > 12;
            }
        }
        out.steps.push_back(s);
        last = std::move(now);
        if (out.steps.size() % 10 == 0)
            w.at(double(t) / total);
    }
    return out;
}

static QString pathFile(const QString &original) { return cache::dir("motion") + '/' + cache::key(original); }

std::shared_ptr<const CameraPath> CameraPath::load(const QString &original)
{
    QFile f(pathFile(original));
    if (!f.open(QIODevice::ReadOnly))
        return nullptr;
    QDataStream s(&f);
    s.setFloatingPointPrecision(QDataStream::SinglePrecision);
    quint32 version = 0, n = 0;
    float aspect = 1;
    s >> version >> n >> aspect;
    if (version != kVersion || qint64(n) * 25 > f.size())
        return nullptr;
    auto p = std::make_shared<CameraPath>();
    p->aspect = aspect;
    p->steps.resize(n);
    for (Step &k : p->steps) {
        qint64 t;
        s >> t >> k.dx >> k.dy >> k.angle >> k.zoom >> k.cut;
        k.t = t;
    }
    return s.status() == QDataStream::Ok && n > 0 ? p : nullptr;
}

bool CameraPath::measure(const QString &original, const QString &readFrom, const Watch &w)
{
    const CameraPath p = compute(readFrom, w);
    if (p.steps.empty() || w.stopped())
        return false;
    QSaveFile f(pathFile(original));
    if (!f.open(QIODevice::WriteOnly))
        return false;
    QDataStream s(&f);
    s.setFloatingPointPrecision(QDataStream::SinglePrecision);
    s << kVersion << quint32(p.steps.size()) << float(p.aspect);
    for (const Step &k : p.steps)
        s << qint64(k.t) << k.dx << k.dy << k.angle << k.zoom << k.cut;
    return f.commit();
}

Steady::Steady(std::shared_ptr<const CameraPath> path, Ticks from, Ticks to, double strength)
{
    const auto &st = path->steps;
    if (st.empty())
        return;
    const auto index = [&](Ticks t) {
        const auto it = std::upper_bound(st.begin(), st.end(), t + kSecond / 2000, [](Ticks v, const CameraPath::Step &s) { return v < s.t; });
        return int(std::max<ptrdiff_t>(0, it - st.begin() - 1));
    };
    const int first = index(from), last = index(to);
    const double sigma = 0.08 + 1.4 * std::clamp(strength, 0., 1.); // seconds
    struct Pose {
        double x, y, angle, zoom;
    };
    std::vector<Pose> fixes;
    std::vector<Similarity> step(st.size());
    for (size_t i = 0; i < st.size(); ++i)
        step[i] = Similarity::make(st[i].dx, st[i].dy, st[i].angle, std::exp(double(st[i].zoom)));
    for (int i = first; i <= last; ++i) {
        // Where would this picture be seen from, on average, by its neighbours?
        double sum = 1, x = 0, y = 0, a = 0, z = 0;
        const auto add = [&](const Similarity &s, Ticks t) {
            const double d = toSeconds(t - st[size_t(i)].t) / sigma, k = std::exp(-d * d / 2);
            sum += k;
            x += k * s.tx;
            y += k * s.ty;
            a += k * s.angle();
            z += k * std::log(s.scale());
        };
        Similarity s;
        for (int j = i + 1; j < int(st.size()) && !st[size_t(j)].cut && toSeconds(st[size_t(j)].t - st[size_t(i)].t) < 3 * sigma; ++j) {
            s = step[size_t(j)] * s;
            add(s, st[size_t(j)].t);
        }
        s = {};
        for (int j = i; j > 0 && !st[size_t(j)].cut && toSeconds(st[size_t(i)].t - st[size_t(j - 1)].t) < 3 * sigma; --j) {
            s = step[size_t(j)].inverted() * s;
            add(s, st[size_t(j - 1)].t);
        }
        fixes.push_back({x / sum, y / sum, a / sum, z / sum});
    }
    // How far the picture must be enlarged so that no edge shows. Very shaky
    // footage is corrected less rather than enlarged beyond measure.
    constexpr double kMost = 1.4;
    const double hw = path->aspect / 2, hh = 0.5;
    const auto inside = [&](double share, double zoom) {
        for (const Pose &p : fixes) {
            const Similarity back = Similarity::make(p.x * share, p.y * share, p.angle * share, std::exp(p.zoom * share)).inverted();
            for (const QPointF c : {QPointF(-hw, -hh), QPointF(hw, -hh), QPointF(-hw, hh), QPointF(hw, hh)}) {
                const QPointF q = back.map(c / zoom);
                if (std::abs(q.x()) > hw || std::abs(q.y()) > hh)
                    return false;
            }
        }
        return true;
    };
    double share = 1;
    if (!inside(1, kMost)) {
        double lo = 0, hi = 1;
        for (int k = 0; k < 10; ++k)
            (inside((lo + hi) / 2, kMost) ? lo : hi) = (lo + hi) / 2;
        share = lo;
        m_zoom = kMost;
    } else {
        double lo = 1, hi = kMost;
        for (int k = 0; k < 10; ++k)
            (inside(1, (lo + hi) / 2) ? hi : lo) = (lo + hi) / 2;
        m_zoom = hi;
    }
    const Similarity shrink{1 / m_zoom, 0, 0, 0};
    for (int i = first; i <= last; ++i) {
        const Pose &p = fixes[size_t(i - first)];
        m_fix.emplace_back(st[size_t(i)].t, Similarity::make(p.x * share, p.y * share, p.angle * share, std::exp(p.zoom * share)).inverted() * shrink);
    }
}

Similarity Steady::at(Ticks t) const
{
    if (m_fix.empty())
        return {};
    const auto it = std::upper_bound(m_fix.begin(), m_fix.end(), t + kSecond / 2000, [](Ticks v, const auto &f) { return v < f.first; });
    return (it == m_fix.begin() ? it : std::prev(it))->second;
}

ObjectTrack followObject(const QString &path, QRectF box, Ticks at, Ticks from, Ticks to, const Watch &w)
{
    ObjectTrack out;
    const auto r = VideoReader::open(path, {});
    const PicturePtr start = r ? r->frameAt(at) : nullptr;
    if (!start) {
        out.lost = true;
        return out;
    }
    const Ticks step = Ticks(double(kSecond) / std::clamp(r->fps(), 5., 240.));
    const Pyramid origin(Gray::from(*start, 360));
    const double W = origin.base().w, H = origin.base().h;
    const QRectF area(box.x() * W, box.y() * H, box.width() * W, box.height() * H);
    const QPointF centre = area.center();
    const auto spot = [&](Ticks t, const Similarity &s) {
        const QPointF c = s.map(centre);
        return ObjectTrack::Spot{t, {c.x() / W, c.y() / H}, s.scale(), s.angle()};
    };
    // Points near the edge of the box often belong to the background.
    const auto pointsIn = [&](const Gray &g, const Similarity &s) {
        std::vector<QPointF> p = flow::features(g, QTransform(s.a, s.b, -s.b, s.a, s.tx, s.ty).mapRect(area.adjusted(area.width() * .08, area.height() * .08, -area.width() * .08, -area.height() * .08)), 90);
        return p;
    };
    const double span = double(std::max<Ticks>(1, to - from));
    double done = 0;
    const auto run = [&](int dir, Ticks end) {
        std::vector<ObjectTrack::Spot> found;
        Pyramid ref = origin;      // picture the points were taken from
        Similarity refPose, pose, speed;
        std::vector<QPointF> points = pointsIn(ref.base(), refPose);
        Pyramid before = origin;
        for (Ticks t = at + dir * step; dir > 0 ? t < end : t >= end; t += dir * step) {
            if (w.stopped())
                break;
            const PicturePtr p = r->frameAt(t, dir < 0);
            if (!p)
                break;
            Pyramid now(Gray::from(*p, 360));
            Similarity next;
            double share = 0;
            bool ok = false;
            // Comparing with one fixed picture as long as possible avoids slow drifting.
            const auto attempt = [&] {
                const auto m = flow::follow(ref, now, points, speed * pose * refPose.inverted());
                Similarity s;
                ok = m.size() >= std::max<size_t>(5, points.size() * 2 / 5) && flow::agree(m, 1.2, &s, &share) && share > 0.45;
                if (ok)
                    next = s * refPose;
                return ok;
            };
            if (!attempt()) {
                ref = before;
                refPose = pose;
                points = pointsIn(ref.base(), refPose);
                attempt();
            }
            const double jump = next.scale() / std::max(1e-6, pose.scale());
            const QPointF c = next.map(centre);
            if (!ok || jump < 0.7 || jump > 1.4 || c.x() < 0 || c.y() < 0 || c.x() > W || c.y() > H) {
                out.lost = true;
                break;
            }
            speed = next * pose.inverted();
            speed.a = 1;
            speed.b = 0;
            const QPointF moved = next.map(centre) - pose.map(centre);
            speed.tx = moved.x();
            speed.ty = moved.y();
            pose = next;
            found.push_back(spot(t, pose));
            before = std::move(now);
            done += double(step);
            w.at(done / span);
        }
        return found;
    };
    const auto ahead = run(1, to);
    const auto behind = at > from ? run(-1, from) : std::vector<ObjectTrack::Spot>{};
    out.spots.assign(behind.rbegin(), behind.rend());
    out.spots.push_back(spot(at, {}));
    out.spots.insert(out.spots.end(), ahead.begin(), ahead.end());
    return out;
}

std::vector<Ticks> findCuts(const QString &path, Ticks from, Ticks to, double sensitivity, const Watch &w)
{
    const auto r = VideoReader::open(path, {});
    if (!r)
        return {};
    r->start(from);
    // Compares brightness distribution and coarse layout; movement changes the
    // layout but hardly the distribution, a flash does the opposite.
    struct Look {
        std::array<float, 32> histogram{};
        Gray g;
    };
    std::vector<std::pair<Ticks, double>> change;
    Look last;
    Ticks t = 0;
    while (const PicturePtr p = r->next(&t)) {
        if (w.stopped())
            return {};
        if (t >= to)
            break;
        if (t < from - kSecond / 5)
            continue;
        Look now;
        now.g = Gray::from(*p, 36);
        for (uint8_t v : now.g.px)
            now.histogram[v >> 3] += 1.f / float(now.g.px.size());
        double d = 0;
        if (last.g.px.size() == now.g.px.size()) {
            double h = 0, c = 0, inner = 0;
            for (size_t i = 0; i < 32; ++i)
                inner += std::min(now.histogram[i], last.histogram[i]);
            h = 1 - inner;
            for (size_t i = 0; i < now.g.px.size(); ++i)
                c += std::abs(int(now.g.px[i]) - int(last.g.px[i]));
            c /= double(now.g.px.size()) * 255;
            d = std::sqrt(h * std::min(1., c * 4));
        }
        change.emplace_back(t, d);
        last = std::move(now);
        if (change.size() % 15 == 0)
            w.at(double(t - from) / double(std::max<Ticks>(1, to - from)));
    }
    std::vector<Ticks> cuts;
    const double least = 0.46 - 0.34 * std::clamp(sensitivity, 0., 1.);
    for (size_t i = 0; i < change.size(); ++i) {
        const double d = change[i].second;
        if (d < least || change[i].first <= from)
            continue;
        // It must stand out from its surroundings; constant change is just action.
        double around = 0;
        int n = 0;
        for (size_t k = i > 8 ? i - 8 : 0; k < std::min(change.size(), i + 9); ++k)
            if (k != i) {
                around += change[k].second;
                ++n;
            }
        if (d < 2.2 * around / std::max(1, n) || (!cuts.empty() && change[i].first - cuts.back() < kSecond / 4))
            continue;
        cuts.push_back(change[i].first);
    }
    return cuts;
}

} // namespace cutora
