#include "operations.h"
#include <algorithm>
#include <functional>
#include <limits>

namespace cutora::ops {

namespace {

// Keeps linked and grouped clips together when one of them is acted upon.
QSet<QString> withPartners(const Project &p, const QStringList &ids, bool groups = true)
{
    QSet<QString> out(ids.begin(), ids.end()), group, link;
    for (const Track &t : p.tracks)
        for (const Clip &c : t.clips)
            if (out.contains(c.id)) {
                if (!c.groupId.isEmpty() && groups)
                    group.insert(c.groupId);
                if (!c.linkId.isEmpty())
                    link.insert(c.linkId);
            }
    for (const Track &t : p.tracks)
        for (const Clip &c : t.clips)
            if ((!c.groupId.isEmpty() && group.contains(c.groupId)) || (!c.linkId.isEmpty() && link.contains(c.linkId)))
                out.insert(c.id);
    return out;
}

void shiftKeys(ParamMap &m, Ticks by)
{
    for (Param &q : m)
        for (Keyframe &k : q.keys)
            k.t += by;
}

// Moves everything timed relative to the clip start, e.g. after a head trim.
void shiftLocalTimes(Clip &c, Ticks by)
{
    shiftKeys(c.params, by);
    for (Effect &e : c.effects)
        shiftKeys(e.params, by);
    for (Word &w : c.text.words) {
        w.start += by;
        w.end += by;
    }
}

// Cuts the speed curve to the part between a and b (fractions of the clip).
QList<QPointF> sliceCurve(const QList<QPointF> &c, double a, double b)
{
    if (c.size() < 2 || b <= a)
        return c;
    auto speedAt = [&](double x) {
        if (x <= c.first().x())
            return c.first().y();
        for (int i = 0; i + 1 < c.size(); ++i)
            if (x <= c[i + 1].x()) {
                const double w = c[i + 1].x() - c[i].x();
                return w > 0 ? c[i].y() + (c[i + 1].y() - c[i].y()) * (x - c[i].x()) / w : c[i + 1].y();
            }
        return c.last().y();
    };
    QList<QPointF> out{{0, speedAt(a)}};
    for (const QPointF &q : c)
        if (q.x() > a + 1e-9 && q.x() < b - 1e-9)
            out.append({(q.x() - a) / (b - a), q.y()});
    out.append({1, speedAt(b)});
    return out;
}

// Shortens or extends a clip at its head by `by` (positive: shorter).
void cutHead(Clip &c, Ticks by)
{
    const Ticks newDuration = c.duration - by;
    // Reversed clips play the end of the source first, so a head trim removes
    // material from the far end and srcIn stays put.
    if (!c.freeze && !c.reverse)
        c.srcIn += c.sourceOffset(by);
    if (c.speedCurve.size() >= 2)
        c.speedCurve = sliceCurve(c.speedCurve, double(by) / c.duration, 1);
    c.start += by;
    c.duration = newDuration;
    shiftLocalTimes(c, -by);
}

void cutTail(Clip &c, Ticks by)
{
    const Ticks newDuration = c.duration - by;
    if (!c.freeze && c.reverse)
        c.srcIn += c.sourceSpan() - c.sourceOffset(newDuration);
    if (c.speedCurve.size() >= 2)
        c.speedCurve = sliceCurve(c.speedCurve, 0, double(newDuration) / c.duration);
    c.duration = newDuration;
}

Ticks minDuration(const Project &p) { return p.fps.frame(); }

// Spare source material before the head / after the tail, in timeline time.
Ticks headRoom(const Project &p, const Clip &c)
{
    const Media *m = c.type == ClipType::Media ? p.mediaById(c.mediaId) : nullptr;
    if (!m || m->kind == MediaKind::Image || c.freeze || m->duration <= 0)
        return std::numeric_limits<Ticks>::max() / 4;
    const Ticks spare = c.reverse ? m->duration - (c.srcIn + c.sourceSpan()) : c.srcIn;
    const double s = c.speedCurve.size() >= 2 ? c.speedCurve.first().y() : c.speed;
    return std::max<Ticks>(0, Ticks(double(spare) / s));
}

Ticks tailRoom(const Project &p, const Clip &c)
{
    const Media *m = c.type == ClipType::Media ? p.mediaById(c.mediaId) : nullptr;
    if (!m || m->kind == MediaKind::Image || c.freeze || m->duration <= 0)
        return std::numeric_limits<Ticks>::max() / 4;
    const Ticks spare = c.reverse ? c.srcIn : m->duration - (c.srcIn + c.sourceSpan());
    const double s = c.speedCurve.size() >= 2 ? c.speedCurve.last().y() : c.speed;
    return std::max<Ticks>(0, Ticks(double(spare) / s));
}

} // namespace

// Runs `change`, then closes gaps on the main track and carries along the clips
// that start on top of a main clip which moved.
template<class F> static void withMagnet(Project &p, const Options &o, F &&change)
{
    struct Anchor {
        QString main;
        Ticks clipStart;
    };
    QHash<QString, Anchor> anchors;
    QHash<QString, Ticks> mainStart;
    if (const int m = p.mainTrack(); m >= 0 && o.magnet) {
        for (const Clip &c : p.tracks[m].clips)
            mainStart.insert(c.id, c.start);
        if (o.linkage)
            for (int t = 0; t < p.tracks.size(); ++t)
                if (t != m)
                    for (const Clip &c : p.tracks[t].clips)
                        for (const Clip &mc : p.tracks[m].clips)
                            if (mc.contains(c.start))
                                anchors.insert(c.id, {mc.id, c.start});
    }

    change(p);

    const int m = p.mainTrack();
    if (o.magnet && m >= 0 && !p.tracks[m].locked) {
        Ticks at = 0;
        QHash<QString, Ticks> delta;
        for (Clip &c : p.tracks[m].clips) {
            c.start = at;
            at = c.end();
            if (auto it = mainStart.constFind(c.id); it != mainStart.constEnd() && *it != c.start)
                delta.insert(c.id, c.start - *it);
        }
        if (!delta.isEmpty() && !anchors.isEmpty()) {
            // Collect first, then place: moving in place could collide with
            // neighbours that are about to move too.
            QList<std::pair<int, Clip>> moving;
            for (int t = 0; t < p.tracks.size(); ++t) {
                if (t == m || p.tracks[t].locked)
                    continue;
                auto &clips = p.tracks[t].clips;
                for (int i = clips.size() - 1; i >= 0; --i) {
                    const auto a = anchors.constFind(clips[i].id);
                    // Clips the operation itself moved are left where it put them.
                    if (a == anchors.constEnd() || a->clipStart != clips[i].start || !delta.contains(a->main))
                        continue;
                    Clip c = clips.takeAt(i);
                    c.start = std::max<Ticks>(0, c.start + delta[a->main]);
                    moving.append({t, c});
                }
            }
            for (const auto &[t, c] : moving) {
                const int target = trackWithRoom(p, p.tracks[t].kind, c.start, c.duration, t);
                insertSorted(p.tracks[target], c);
            }
        }
    }
    pruneEmptyTracks(p);
    normalize(p);
}

Track newTrack(TrackKind kind)
{
    Track t;
    t.id = newId();
    t.kind = kind;
    return t;
}

TrackKind trackKindFor(const Project &p, const Clip &c)
{
    if (c.type == ClipType::Text)
        return TrackKind::Text;
    if (c.type == ClipType::Effect)
        return TrackKind::Effect;
    const Media *m = p.mediaById(c.mediaId);
    return m && m->kind == MediaKind::Audio ? TrackKind::Audio : TrackKind::Video;
}

bool accepts(const Track &t, TrackKind kind) { return t.kind == kind && !t.locked; }

bool hasRoom(const Track &t, Ticks start, Ticks duration, const QSet<QString> &ignore)
{
    for (const Clip &c : t.clips)
        if (c.start < start + duration && c.end() > start && !ignore.contains(c.id))
            return false;
    return true;
}

int trackWithRoom(Project &p, TrackKind kind, Ticks start, Ticks duration, int preferred, const QSet<QString> &ignore)
{
    auto fits = [&](int i) { return accepts(p.tracks[i], kind) && !p.tracks[i].main && hasRoom(p.tracks[i], start, duration, ignore); };
    if (preferred >= 0 && preferred < p.tracks.size() && fits(preferred))
        return preferred;
    const int main = p.mainTrack();
    if (kind == TrackKind::Audio) {
        for (int i = 0; i < p.tracks.size(); ++i)
            if (fits(i))
                return i;
        p.tracks.append(newTrack(kind));
        return p.tracks.size() - 1;
    }
    // Pictures stack upwards from the main track; text and effects stay above them.
    for (int i = main - 1; i >= 0; --i)
        if (fits(i))
            return i;
    int at = 0;
    if (kind == TrackKind::Video) {
        at = main;
        while (at > 0 && p.tracks[at - 1].kind == TrackKind::Video)
            --at;
    }
    p.tracks.insert(at, newTrack(kind));
    return at;
}

void insertSorted(Track &t, const Clip &c)
{
    auto it = std::lower_bound(t.clips.begin(), t.clips.end(), c.start, [](const Clip &a, Ticks s) { return a.start < s; });
    t.clips.insert(it, c);
}

void pruneEmptyTracks(Project &p)
{
    p.tracks.removeIf([](const Track &t) { return t.clips.isEmpty() && !t.main; });
}

void normalize(Project &p)
{
    for (Track &t : p.tracks) {
        std::stable_sort(t.clips.begin(), t.clips.end(), [](const Clip &a, const Clip &b) { return a.start < b.start; });
        for (int i = 0; i < t.clips.size(); ++i)
            if (!t.clips[i].transition.type.isEmpty() && (i == 0 || t.clips[i - 1].end() != t.clips[i].start))
                t.clips[i].transition = {};
    }
}

Ticks maxDuration(const Project &p, const Clip &c)
{
    const Ticks room = tailRoom(p, c);
    return room > kSecond * 86400 * 30 ? std::numeric_limits<Ticks>::max() / 4 : c.duration + room;
}

Clip clipFromMedia(const Project &p, const Media &m, Ticks duration)
{
    Clip c;
    c.id = newId();
    c.mediaId = m.id;
    c.name = m.name;
    if (duration <= 0)
        duration = m.kind == MediaKind::Image ? 5 * kSecond : m.duration;
    // Whole frames only, and never past the end of the source.
    duration = p.fps.at(p.fps.indexAt(duration));
    c.duration = std::max(duration, minDuration(p));
    return c;
}

QString addClip(Project &p, Clip c, int track, Ticks at, const Options &o)
{
    if (c.id.isEmpty())
        c.id = newId();
    const TrackKind kind = trackKindFor(p, c);
    at = std::max<Ticks>(0, p.fps.snap(at));
    withMagnet(p, o, [&](Project &p) {
        const int main = p.mainTrack();
        const bool toMain = track == main && kind == TrackKind::Video && !p.tracks[main].locked;
        if (toMain && (o.magnet || !hasRoom(p.tracks[main], at, c.duration))) {
            // Insert between clips; the later ones make room.
            Track &t = p.tracks[main];
            int i = 0;
            while (i < t.clips.size() && at >= t.clips[i].start + t.clips[i].duration / 2)
                ++i;
            c.start = i > 0 ? t.clips[i - 1].end() : (o.magnet ? 0 : at);
            Ticks end = c.end();
            for (int j = i; j < t.clips.size(); ++j) {
                if (t.clips[j].start >= end)
                    break;
                t.clips[j].start = end;
                end = t.clips[j].end();
            }
            t.clips.insert(i, c);
            return;
        }
        c.start = at;
        if (toMain) {
            insertSorted(p.tracks[main], c);
            return;
        }
        insertSorted(p.tracks[trackWithRoom(p, kind, at, c.duration, track)], c);
    });
    return c.id;
}

QString split(Project &p, const QString &clipId, Ticks at)
{
    const ClipRef r = p.find(clipId);
    if (!r || p.tracks[r.track].locked)
        return {};
    at = p.fps.snap(at);
    Track &t = p.tracks[r.track];
    const Clip whole = t.clips[r.clip];
    const Ticks local = at - whole.start;
    if (local < minDuration(p) || whole.duration - local < minDuration(p))
        return {};
    Clip left = whole, right = whole;
    right.id = newId();
    cutTail(left, whole.duration - local);
    cutHead(right, local);
    right.transition = {};
    left.animOut = {};
    right.animIn = {};
    // Each half keeps the fade that belongs to its own end.
    left.params.remove("fadeOut");
    right.params.remove("fadeIn");
    left.text.words.removeIf([&](const Word &w) { return w.start >= local; });
    right.text.words.removeIf([&](const Word &w) { return w.end <= 0; });
    if (!whole.text.words.isEmpty()) {
        for (Clip *c : {&left, &right}) {
            QStringList s;
            for (const Word &w : c->text.words)
                s << w.text;
            c->text.text = s.join(' ');
        }
    }
    t.clips[r.clip] = left;
    t.clips.insert(r.clip + 1, right);
    return right.id;
}

void remove(Project &p, const QStringList &ids, bool closeGap, const Options &o)
{
    const QSet<QString> all = withPartners(p, ids);
    withMagnet(p, o, [&](Project &p) {
        for (Track &t : p.tracks) {
            if (t.locked)
                continue;
            for (int i = t.clips.size() - 1; i >= 0; --i) {
                if (!all.contains(t.clips[i].id))
                    continue;
                const Ticks d = t.clips[i].duration;
                t.clips.removeAt(i);
                if (closeGap && !(t.main && o.magnet))
                    for (int j = i; j < t.clips.size(); ++j)
                        t.clips[j].start -= d;
            }
        }
    });
}

void move(Project &p, const QStringList &ids, const QString &leader, Ticks newStart, int targetTrack, const Options &o)
{
    const QSet<QString> all = withPartners(p, ids);
    const ClipRef lr = p.find(leader);
    if (!lr || p.tracks[lr.track].locked)
        return;
    const Clip lead = p.tracks[lr.track].clips[lr.clip];
    newStart = std::max<Ticks>(0, p.fps.snap(newStart));

    withMagnet(p, o, [&](Project &p) {
        const int main = p.mainTrack();
        const QString mainId = p.tracks[main].id;
        const QString targetId = targetTrack >= 0 && targetTrack < p.tracks.size() ? p.tracks[targetTrack].id : QString();
        Ticks delta = newStart - lead.start;
        for (const Track &t : p.tracks)
            for (const Clip &c : t.clips)
                if (all.contains(c.id))
                    delta = std::max(delta, -c.start);

        struct Item {
            Clip clip;
            QString track;
            TrackKind kind;
        };
        QList<Item> items;
        for (Track &t : p.tracks) {
            if (t.locked)
                continue;
            for (int i = 0; i < t.clips.size();)
                if (all.contains(t.clips[i].id))
                    items.append({t.clips.takeAt(i), t.id, t.kind});
                else
                    ++i;
        }
        for (Item &it : items) {
            const bool isLead = it.clip.id == leader;
            const QString wanted = isLead && !targetId.isEmpty() ? targetId : (isLead ? QString() : it.track);
            int ti = -1;
            for (int i = 0; i < p.tracks.size(); ++i)
                if (p.tracks[i].id == wanted)
                    ti = i;
            it.clip.start += delta;
            if (ti >= 0 && p.tracks[ti].id == mainId && it.kind == TrackKind::Video) {
                Track &t = p.tracks[ti];
                if (o.magnet || !hasRoom(t, it.clip.start, it.clip.duration)) {
                    // The edge that leads the movement decides which gap the
                    // clip drops into, judged by where the others are on screen.
                    int i = 0;
                    Ticks edge = it.clip.start;
                    if (it.track == mainId && delta > 0)
                        edge = it.clip.end();
                    else if (it.track != mainId && o.magnet)
                        edge += it.clip.duration / 2;
                    while (i < t.clips.size() && edge >= t.clips[i].start + t.clips[i].duration / 2)
                        ++i;
                    if (!o.magnet && i > 0)
                        it.clip.start = std::max(it.clip.start, t.clips[i - 1].end());
                    Ticks end = it.clip.end();
                    for (int j = i; j < t.clips.size(); ++j) {
                        if (t.clips[j].start >= end)
                            break;
                        t.clips[j].start = end;
                        end = t.clips[j].end();
                    }
                    t.clips.insert(i, it.clip);
                } else {
                    insertSorted(t, it.clip);
                }
                continue;
            }
            insertSorted(p.tracks[trackWithRoom(p, it.kind, it.clip.start, it.clip.duration, ti)], it.clip);
        }
    });
}

void trimStart(Project &p, const QString &id, Ticks newStart, const Options &o)
{
    withMagnet(p, o, [&](Project &p) {
        const QSet<QString> all = withPartners(p, {id}, false);
        const Clip *lead = p.clip(id);
        if (!lead)
            return;
        Ticks by = p.fps.snap(newStart) - lead->start;
        // The tightest limit of all linked clips decides, so they stay in step.
        for (Track &t : p.tracks)
            for (int i = 0; i < t.clips.size(); ++i) {
                const Clip &c = t.clips[i];
                if (!all.contains(c.id))
                    continue;
                if (t.locked) {
                    by = 0;
                    continue;
                }
                by = std::min(by, c.duration - minDuration(p));
                by = std::max(by, -headRoom(p, c));
                if (!(t.main && o.magnet)) {
                    by = std::max(by, -c.start);
                    if (i > 0)
                        by = std::max(by, t.clips[i - 1].end() - c.start);
                }
            }
        // Source limits are not frame aligned; round towards the clip.
        by = by < 0 ? -p.fps.at(p.fps.indexAt(-by)) : p.fps.snap(by);
        for (Track &t : p.tracks)
            for (Clip &c : t.clips)
                if (all.contains(c.id))
                    cutHead(c, by);
    });
}

void trimEnd(Project &p, const QString &id, Ticks newEnd, const Options &o)
{
    withMagnet(p, o, [&](Project &p) {
        const QSet<QString> all = withPartners(p, {id}, false);
        const Clip *lead = p.clip(id);
        if (!lead)
            return;
        Ticks grow = p.fps.snap(newEnd) - lead->end();
        for (Track &t : p.tracks)
            for (int i = 0; i < t.clips.size(); ++i) {
                const Clip &c = t.clips[i];
                if (!all.contains(c.id))
                    continue;
                if (t.locked) {
                    grow = 0;
                    continue;
                }
                grow = std::max(grow, minDuration(p) - c.duration);
                grow = std::min(grow, tailRoom(p, c));
                if (!(t.main && o.magnet) && i + 1 < t.clips.size())
                    grow = std::min(grow, t.clips[i + 1].start - c.end());
            }
        // Limits from the source are not frame aligned; round towards the clip.
        grow = grow >= 0 ? p.fps.at(p.fps.indexAt(grow)) : p.fps.snap(grow);
        for (Track &t : p.tracks)
            for (Clip &c : t.clips)
                if (all.contains(c.id))
                    cutTail(c, -grow);
    });
}

namespace {
// Gives a clip a new speed while keeping the same source material.
void retime(Project &p, const QString &id, const Options &o, const std::function<void(Clip &)> &apply)
{
    withMagnet(p, o, [&](Project &p) {
        const QSet<QString> all = withPartners(p, {id}, false);
        QList<Clip> displaced;
        for (Track &t : p.tracks) {
            if (t.locked)
                continue;
            for (int i = 0; i < t.clips.size(); ++i) {
                Clip &c = t.clips[i];
                if (!all.contains(c.id) || c.type != ClipType::Media || c.freeze)
                    continue;
                const Ticks span = c.sourceSpan(), old = c.duration;
                apply(c);
                c.duration = std::max(minDuration(p), p.fps.at(p.fps.indexAt(Ticks(double(span) / c.averageSpeed()))));
                if (c.sourceSpan() > span) { // shorter than one frame at this speed
                    c.speedCurve.clear();
                    c.speed = double(span) / double(c.duration);
                }
                const double k = double(c.duration) / double(old);
                for (Param &q : c.params)
                    for (Keyframe &key : q.keys)
                        key.t = Ticks(double(key.t) * k);
                for (Effect &e : c.effects)
                    for (Param &q : e.params)
                        for (Keyframe &key : q.keys)
                            key.t = Ticks(double(key.t) * k);
                // Slower clips need more room: push the rest of the lane along.
                for (int j = i + 1; j < t.clips.size(); ++j) {
                    const Ticks over = t.clips[j - 1].end() - t.clips[j].start;
                    if (over <= 0)
                        break;
                    t.clips[j].start += over;
                }
            }
        }
    });
}
} // namespace

void setSpeed(Project &p, const QString &id, double speed, const Options &o)
{
    speed = std::clamp(speed, 0.05, 100.0);
    retime(p, id, o, [&](Clip &c) {
        c.speed = speed;
        c.speedCurve.clear();
    });
}

void setSpeedCurve(Project &p, const QString &id, const QList<QPointF> &curve, const Options &o)
{
    if (curve.size() < 2)
        return setSpeed(p, id, 1, o);
    retime(p, id, o, [&](Clip &c) {
        c.speed = 1;
        c.speedCurve = curve;
    });
}

QStringList duplicate(Project &p, const QStringList &ids, const Options &o)
{
    QStringList created;
    withMagnet(p, o, [&](Project &p) {
        const QSet<QString> all = withPartners(p, ids);
        Ticks lo = std::numeric_limits<Ticks>::max(), hi = 0;
        QList<std::pair<QString, Clip>> copies;
        QHash<QString, QString> remap;
        auto fresh = [&](const QString &old) {
            if (old.isEmpty())
                return QString();
            if (!remap.contains(old))
                remap.insert(old, newId());
            return remap[old];
        };
        for (const Track &t : p.tracks)
            for (const Clip &c : t.clips)
                if (all.contains(c.id)) {
                    lo = std::min(lo, c.start);
                    hi = std::max(hi, c.end());
                    Clip n = c;
                    n.id = newId();
                    n.groupId = fresh(c.groupId);
                    n.linkId = fresh(c.linkId);
                    n.transition = {};
                    copies.append({t.id, n});
                }
        for (auto &[trackId, c] : copies) {
            int ti = -1;
            for (int i = 0; i < p.tracks.size(); ++i)
                if (p.tracks[i].id == trackId)
                    ti = i;
            created << c.id;
            c.start += hi - lo;
            Track &t = p.tracks[ti];
            if (t.main) { // directly behind the originals
                int i = 0;
                while (i < t.clips.size() && t.clips[i].start < c.start)
                    ++i;
                if (i > 0)
                    c.start = std::max(c.start, t.clips[i - 1].end());
                Ticks end = c.end();
                for (int j = i; j < t.clips.size() && t.clips[j].start < end; ++j) {
                    t.clips[j].start = end;
                    end = t.clips[j].end();
                }
                t.clips.insert(i, c);
            } else {
                insertSorted(p.tracks[trackWithRoom(p, t.kind, c.start, c.duration, ti)], c);
            }
        }
    });
    return created;
}

QStringList paste(Project &p, const QList<Clip> &clips, const QList<TrackKind> &kinds, Ticks at, const Options &o)
{
    QStringList created;
    if (clips.isEmpty())
        return created;
    at = p.fps.snap(at);
    withMagnet(p, o, [&](Project &p) {
        Ticks lo = clips.first().start;
        for (const Clip &c : clips)
            lo = std::min(lo, c.start);
        QHash<QString, QString> remap;
        for (int i = 0; i < clips.size(); ++i) {
            Clip c = clips[i];
            c.id = newId();
            for (QString *g : {&c.groupId, &c.linkId})
                if (!g->isEmpty()) {
                    if (!remap.contains(*g))
                        remap.insert(*g, newId());
                    *g = remap[*g];
                }
            c.transition = {};
            c.start = std::max<Ticks>(0, c.start - lo + at);
            created << c.id;
            insertSorted(p.tracks[trackWithRoom(p, kinds.value(i), c.start, c.duration)], c);
        }
    });
    return created;
}

QString freezeFrame(Project &p, const QString &id, Ticks at, Ticks duration, const Options &o)
{
    QString made;
    withMagnet(p, o, [&](Project &p) {
        const Clip *src = p.clip(id);
        const Media *m = src ? p.mediaById(src->mediaId) : nullptr;
        if (!src || !m || m->kind != MediaKind::Video || !src->contains(at))
            return;
        Clip still = *src;
        still.srcIn = src->sourceTime(p.fps.snap(at) - src->start);
        split(p, id, at); // may do nothing right at an edge
        const ClipRef r = p.find(id);
        Track &t = p.tracks[r.track];
        still.id = made = newId();
        still.freeze = true;
        still.speed = 1;
        still.speedCurve.clear();
        still.muted = true;
        still.transition = {};
        still.animIn = still.animOut = still.animLoop = {};
        still.linkId.clear();
        still.duration = p.fps.snap(duration);
        // The picture must not jump, so animated values are held as well.
        const Ticks local = at - still.start;
        for (Param &q : still.params)
            q = Param{q.at(local), {}};
        const bool atHead = at - t.clips[r.clip].start < minDuration(p);
        still.start = atHead ? t.clips[r.clip].start : t.clips[r.clip].end();
        const int i = atHead ? r.clip : r.clip + 1;
        for (int j = i; j < t.clips.size(); ++j)
            t.clips[j].start += still.duration;
        t.clips.insert(i, still);
    });
    return made;
}

QString detachAudio(Project &p, const QString &id)
{
    Clip *v = p.clip(id);
    const Media *m = v ? p.mediaById(v->mediaId) : nullptr;
    if (!m || m->kind != MediaKind::Video || !m->hasAudio || v->muted)
        return {};
    Clip a;
    a.id = newId();
    a.name = v->name;
    a.mediaId = v->mediaId;
    a.start = v->start;
    a.duration = v->duration;
    a.srcIn = v->srcIn;
    a.speed = v->speed;
    a.speedCurve = v->speedCurve;
    a.reverse = v->reverse;
    a.keepPitch = v->keepPitch;
    for (const ParamSpec &s : clipParamSpecs())
        if (s.group == QLatin1String("audio") && v->params.contains(s.id))
            a.params.insert(s.id, v->params.take(s.id));
    if (v->linkId.isEmpty())
        v->linkId = newId();
    a.linkId = v->linkId;
    v->muted = true;
    insertSorted(p.tracks[trackWithRoom(p, TrackKind::Audio, a.start, a.duration)], a);
    return a.id;
}

void replaceMedia(Project &p, const QString &id, const Media &m)
{
    Clip *c = p.clip(id);
    if (!c)
        return;
    c->mediaId = m.id;
    c->name = m.name;
    c->freeze = false;
    c->srcIn = 0;
    // Keep the slot length where the new material allows it.
    if (m.kind != MediaKind::Image && c->sourceSpan() > m.duration) {
        c->speedCurve.clear();
        c->duration = std::max(minDuration(p), p.fps.at(p.fps.indexAt(Ticks(double(m.duration) / c->speed))));
    }
}

} // namespace cutora::ops
