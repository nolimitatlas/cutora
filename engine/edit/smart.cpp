#include "smart.h"
#include "../render/scene.h"
#include <QHash>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace cutora::ops {

Ticks localAt(const Clip &c, Ticks source)
{
    if (c.freeze || c.duration <= 0)
        return -1;
    const Ticks a = c.sourceTime(0), b = c.sourceTime(c.duration);
    if (source < std::min(a, b) || source > std::max(a, b))
        return -1;
    Ticks lo = 0, hi = c.duration; // the mapping only ever runs one way
    while (hi - lo > 1) {
        const Ticks mid = lo + (hi - lo) / 2;
        ((c.sourceTime(mid) < source) != c.reverse ? lo : hi) = mid;
    }
    return std::abs(c.sourceTime(lo) - source) < std::abs(c.sourceTime(hi) - source) ? lo : hi;
}

static QStringList withSound(const Project &p, const QString &id)
{
    QStringList ids{id};
    if (const Clip *c = p.clip(id); c && !c->linkId.isEmpty())
        for (const Track &t : p.tracks)
            for (const Clip &k : t.clips)
                if (k.linkId == c->linkId && k.id != id)
                    ids.append(k.id);
    return ids;
}

QStringList splitTogether(Project &p, const QStringList &ids, Ticks at)
{
    QStringList made;
    QHash<QString, QString> tags;
    for (const QString &id : ids) {
        const QString right = split(p, id, at);
        if (right.isEmpty())
            continue;
        made.append(right);
        Clip *c = p.clip(right);
        for (QString *tag : {&c->groupId, &c->linkId})
            if (!tag->isEmpty()) {
                if (!tags.contains(*tag))
                    tags.insert(*tag, newId());
                *tag = tags.value(*tag);
            }
    }
    return made;
}

int splitAtSource(Project &p, const QString &id, const std::vector<Ticks> &moments)
{
    const Clip *c = p.clip(id);
    if (!c)
        return 0;
    std::vector<Ticks> at;
    for (Ticks m : moments)
        if (const Ticks l = localAt(*c, m); l > 0)
            at.push_back(p.fps.snap(c->start + l));
    // From the end, so that `id` always is the piece still to be split.
    std::sort(at.rbegin(), at.rend());
    int n = 0;
    for (Ticks t : at)
        n += !splitTogether(p, withSound(p, id), t).isEmpty();
    return n;
}

Ticks removeSource(Project &p, const QString &id, const std::vector<Span> &spans, const Options &o)
{
    const Clip *c = p.clip(id);
    if (!c)
        return 0;
    const Ticks before = c->duration, first = c->sourceTime(0), last = c->sourceTime(c->duration);
    std::vector<Span> at; // on the timeline
    for (const Span &s : spans) {
        const Ticks a = std::max(s.from, std::min(first, last)), b = std::min(s.to, std::max(first, last));
        if (a >= b)
            continue;
        const Ticks x = localAt(*c, a), y = localAt(*c, b);
        if (x < 0 || y < 0)
            continue;
        const Span t{p.fps.snap(c->start + std::min(x, y)), p.fps.snap(c->start + std::max(x, y))};
        if (t.to - t.from >= 2 * p.fps.frame())
            at.push_back(t);
    }
    std::sort(at.begin(), at.end(), [](const Span &a, const Span &b) { return a.from > b.from; });
    if (at.size() == 1 && at[0].from <= c->start && at[0].to >= c->end())
        return 0; // nothing but silence: better left to the user than an empty timeline
    Ticks saved = 0;
    const Ticks start = c->start, end = c->end();
    for (const Span &s : at) {
        const QStringList all = withSound(p, id);
        if (s.to < end)
            splitTogether(p, all, s.to);
        QStringList middle = all;
        if (s.from > start)
            middle = splitTogether(p, all, s.from);
        if (middle.isEmpty())
            continue;
        remove(p, middle, true, o);
        saved += s.to - s.from;
    }
    return std::min(saved, before);
}

int markBeats(Project &p, const QString &id, const std::vector<Ticks> &beats, int every)
{
    const Clip *c = p.clip(id);
    if (!c)
        return 0;
    const Ticks a = c->start, b = c->end();
    p.markers.removeIf([&](const Marker &m) { return m.beat && m.t >= a && m.t < b; });
    int n = 0;
    for (size_t i = 0; i < beats.size(); i += size_t(std::max(1, every)))
        if (const Ticks l = localAt(*c, beats[i]); l >= 0 && l < c->duration) {
            const Ticks t = p.fps.snap(a + l);
            if (std::none_of(p.markers.begin(), p.markers.end(), [&](const Marker &m) { return m.t == t; })) {
                p.markers.append({t, {}, true});
                ++n;
            }
        }
    std::sort(p.markers.begin(), p.markers.end(), [](const Marker &x, const Marker &y) { return x.t < y.t; });
    return n;
}

bool lineUp(Project &p, const QString &reference, const QString &id, Ticks shift)
{
    const Clip *a = p.clip(reference), *b = p.clip(id);
    if (!a || !b || a->reverse || b->reverse || a->averageSpeed() != 1 || b->averageSpeed() != 1)
        return false;
    // Moment 0 of the reference file is at a.start - a.srcIn; the same event is at `shift` in the other file.
    Ticks start = a->start - a->srcIn - shift + b->srcIn;
    if (start < 0) { // begins before the project does: leave out what would not fit
        trimStart(p, id, b->start - start, {.magnet = false, .linkage = false});
        b = p.clip(id);
        start = a->start - a->srcIn - shift + b->srcIn;
    }
    start = std::max<Ticks>(0, p.fps.snap(start));
    const ClipRef r = p.find(id);
    Clip c = p.tracks[r.track].clips.takeAt(r.clip);
    c.start = start;
    const TrackKind kind = p.tracks[r.track].main ? TrackKind::Video : p.tracks[r.track].kind;
    // The main track keeps its order without gaps; a clip placed by time belongs above it.
    const int track = trackWithRoom(p, kind, start, c.duration, p.tracks[r.track].main ? -1 : r.track);
    insertSorted(p.tracks[track], c);
    pruneEmptyTracks(p);
    return true;
}

namespace {
// Leaves out keys that lie on the way between their neighbours anyway.
void thin(const std::vector<Ticks> &t, const std::vector<double> &v, size_t a, size_t b, double tolerance, std::vector<bool> &keep)
{
    double worst = 0;
    size_t at = 0;
    for (size_t i = a + 1; i < b; ++i) {
        const double e = std::abs(v[a] + (v[b] - v[a]) * double(t[i] - t[a]) / double(t[b] - t[a]) - v[i]);
        if (e > worst) {
            worst = e;
            at = i;
        }
    }
    if (worst <= tolerance)
        return;
    keep[at] = true;
    thin(t, v, a, at, tolerance, keep);
    thin(t, v, at, b, tolerance, keep);
}
} // namespace

namespace {
// Takes out the trembling of the measurement but keeps real movement: every value
// is replaced by a parabola fitted to its surroundings (Savitzky–Golay).
std::vector<double> calm(const std::vector<double> &v)
{
    static constexpr double w[] = {-2, 3, 6, 7, 6, 3, -2};
    std::vector<double> o = v;
    for (size_t i = 3; i + 3 < v.size(); ++i) {
        o[i] = 0;
        for (size_t k = 0; k < 7; ++k)
            o[i] += w[k] * v[i + k - 3] / 21;
    }
    return o;
}
} // namespace

bool follow(Project &p, const QString &id, const QString &base, const ObjectTrack &track, Ticks now, const Follow &f, const Steady *steady)
{
    Clip *c = p.clip(id);
    const Clip *b = p.clip(base);
    if (!c || !b || id == base || track.spots.size() < 2)
        return false;
    const QSizeF shown = SceneBuilder::layerSize(p, *b);
    const Media *m = p.mediaById(b->mediaId);
    if (!m)
        return false;
    const double aspect = double(std::max(1, m->width)) / std::max(1, m->height);

    struct Place {
        double x, y, scale, turn;
    };
    // Where the object is on the canvas at a time on the timeline.
    const auto place = [&](Ticks at, Place *out) {
        const Ticks l = at - b->start, s = b->sourceTime(l);
        const auto &sp = track.spots;
        if (s < sp.front().t - kSecond / 20 || s > sp.back().t + kSecond / 20)
            return false;
        const auto hi = std::lower_bound(sp.begin(), sp.end(), s, [](const ObjectTrack::Spot &x, Ticks t) { return x.t < t; });
        const auto &q = hi == sp.end() ? sp.back() : *hi, &r = hi == sp.begin() ? sp.front() : *std::prev(hi == sp.end() ? sp.end() : hi);
        const double k = q.t > r.t ? std::clamp(double(s - r.t) / double(q.t - r.t), 0., 1.) : 0;
        QPointF u = r.centre * (1 - k) + q.centre * k;
        double scale = r.scale * (1 - k) + q.scale * k, turn = r.angle * (1 - k) + q.angle * k;
        if (steady) {
            const Similarity back = steady->at(s).inverted();
            const QPointF h = back.map({(u.x() - 0.5) * aspect, u.y() - 0.5});
            u = {h.x() / aspect + 0.5, h.y() + 0.5};
            scale *= back.scale();
            turn += back.angle();
        }
        const double cl = b->value("cropL", l), ct = b->value("cropT", l);
        u = {(u.x() - cl) / std::max(0.01, 1 - cl - b->value("cropR", l)), (u.y() - ct) / std::max(0.01, 1 - ct - b->value("cropB", l))};
        if (b->flipH) {
            u.setX(1 - u.x());
            turn = -turn;
        }
        if (b->flipV) {
            u.setY(1 - u.y());
            turn = -turn;
        }
        const double z = b->value("scale", l), a = b->value("rotation", l);
        QTransform t;
        t.rotate(a);
        t.scale(z, z);
        const QPointF w = t.map(QPointF((u.x() - 0.5) * shown.width(), (u.y() - 0.5) * shown.height()));
        *out = {w.x() / p.width + b->value("x", l), w.y() / p.height + b->value("y", l), scale * z, turn * 180 / std::numbers::pi + a};
        return true;
    };
    Place zero;
    if (!place(now, &zero))
        return false;
    const Ticks here = now - c->start;
    const double x0 = c->value("x", here), y0 = c->value("y", here), s0 = c->value("scale", here), r0 = c->value("rotation", here);
    std::vector<Ticks> t;
    std::vector<double> v[4];
    const Ticks from = p.fps.snap(std::max(c->start, b->start)), to = std::min(c->end(), b->end());
    for (qint64 i = p.fps.indexAt(from); p.fps.at(i) < to; ++i) {
        Place k;
        if (!place(p.fps.at(i), &k))
            continue;
        t.push_back(p.fps.at(i) - c->start);
        // The clip keeps its distance to the object, which grows and turns with it.
        const double grow = f.size ? k.scale / zero.scale : 1, turn = f.turn ? (k.turn - zero.turn) * std::numbers::pi / 180 : 0;
        const double ox = (x0 - zero.x) * p.width * grow, oy = (y0 - zero.y) * p.height * grow;
        v[0].push_back(k.x + (ox * std::cos(turn) - oy * std::sin(turn)) / p.width);
        v[1].push_back(k.y + (ox * std::sin(turn) + oy * std::cos(turn)) / p.height);
        v[2].push_back(std::clamp(s0 * grow, 0.01, 20.));
        v[3].push_back(r0 + turn * 180 / std::numbers::pi);
    }
    if (t.size() < 2)
        return false;
    const char *names[] = {"x", "y", "scale", "rotation"};
    const double tolerance[] = {0.0012, 0.0012, 0.006, 0.3};
    for (int i = 0; i < 4; ++i) {
        if ((i == 2 && !f.size) || (i == 3 && !f.turn))
            continue;
        // Nothing may move at the moment of attaching.
        const size_t here_ = size_t(std::lower_bound(t.begin(), t.end(), here) - t.begin());
        v[i] = calm(v[i]);
        const double off = here_ < t.size() ? (i == 0 ? x0 : i == 1 ? y0 : i == 2 ? s0 : r0) - v[i][here_] : 0;
        for (double &x : v[i])
            x += off;
        std::vector<bool> keep(t.size());
        if (here_ < t.size())
            keep[here_] = true;
        keep.front() = keep.back() = true;
        for (size_t a = 0, b = 1; b < t.size(); ++b)
            if (keep[b]) {
                thin(t, v[i], a, b, tolerance[i], keep);
                a = b;
            }
        Param k{v[i].front(), {}};
        for (size_t j = 0; j < t.size(); ++j)
            if (keep[j])
                k.keys.append({t[j], v[i][j], Easing::Linear});
        c->params[QLatin1String(names[i])] = k;
    }
    return true;
}

} // namespace cutora::ops
