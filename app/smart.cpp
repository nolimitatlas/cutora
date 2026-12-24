#include "smart.h"
#include "analysis/motion.h"
#include "analysis/sounds.h"
#include "edit/smart.h"
#include "studio.h"

namespace cutora {

Smart::Smart(Studio *studio, QObject *parent) : QObject(parent), m_studio(studio)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(300);
    connect(&m_timer, &QTimer::timeout, this, &Smart::measureCameras);
    connect(&studio->editor(), &Editor::changed, &m_timer, qOverload<>(&QTimer::start));
    connect(studio, &Studio::selectionChanged, this, [this] { setAiming(false); });
}

Smart::~Smart()
{
    m_tasks.clear();
    m_cancel = true;
    m_worker.join();
}

void Smart::setAiming(bool on)
{
    if (on == m_aiming)
        return;
    m_aiming = on;
    if (on)
        m_studio->pause();
    emit changed();
}

void Smart::start(const QString &label, std::function<Finish(const Watch &)> work)
{
    m_tasks.push_back({label, std::move(work)});
    if (!m_busy)
        next();
}

void Smart::next()
{
    m_busy = !m_tasks.empty();
    m_progress = 0;
    m_label = m_busy ? m_tasks.front().label : QString();
    emit changed();
    if (!m_busy)
        return;
    const auto work = std::move(m_tasks.front().work);
    m_tasks.pop_front();
    m_cancel = false;
    m_worker.join();
    m_worker = Worker("analysis", [this, work] {
        QThread::currentThread()->setPriority(QThread::LowPriority);
        Watch w;
        w.cancel = &m_cancel;
        w.progress = [this](double p) {
            QMetaObject::invokeMethod(this, [this, p] { m_progress = p; emit changed(); }, Qt::QueuedConnection);
        };
        const Finish finish = work(w);
        QMetaObject::invokeMethod(this, [this, finish] {
            if (!m_cancel && finish)
                finish();
            next();
        }, Qt::QueuedConnection);
    });
}

void Smart::cancel()
{
    m_tasks.clear();
    m_cancel = true;
}

const Clip *Smart::selected(bool needsSound, const Media **m)
{
    const Clip *c = m_studio->selection().size() ? m_studio->project().clip(m_studio->selection().last()) : nullptr;
    *m = c ? m_studio->project().mediaById(c->mediaId) : nullptr;
    if (!*m || (*m)->kind == MediaKind::Image || (needsSound && !(*m)->hasAudio && (*m)->kind != MediaKind::Audio)) {
        emit message(needsSound ? tr("Select a clip with sound first.") : tr("Select a video clip first."), true);
        return nullptr;
    }
    return c;
}

static std::pair<Ticks, Ticks> usedPart(const Clip &c, const Media &m)
{
    const Ticks a = c.sourceTime(0), b = c.sourceTime(c.duration);
    return {std::max<Ticks>(0, std::min(a, b)), std::min(m.duration, std::max(a, b))};
}

void Smart::splitAtCuts(double sensitivity)
{
    const Media *m;
    const Clip *c = selected(false, &m);
    if (!c)
        return;
    if (m->kind != MediaKind::Video) {
        emit message(tr("Select a video clip first."), true);
        return;
    }
    const auto [from, to] = usedPart(*c, *m);
    start(tr("Looking for scene changes"), [this, id = c->id, path = pictures(*m), from, to, sensitivity](const Watch &w) -> Finish {
        const auto cuts = findCuts(path, from, to, sensitivity, w);
        return [this, id, cuts] {
            int n = 0;
            if (!cuts.empty())
                m_studio->editor().edit(tr("Split at scene changes"), [&](Project &p) { n = ops::splitAtSource(p, id, cuts); });
            emit message(n ? tr("Scene changes found: %1").arg(n) : tr("No scene changes found."), false);
        };
    });
}

void Smart::removeSilence(double threshold, double least)
{
    const Media *m;
    const Clip *c = selected(true, &m);
    if (!c)
        return;
    const auto [from, to] = usedPart(*c, *m);
    // Pauses are measured as they will be heard, at the speed of the clip.
    const double speed = std::max(0.05, c->averageSpeed());
    start(tr("Looking for pauses"), [=, this, id = c->id, path = m->path](const Watch &w) -> Finish {
        const auto quiet = findSilence(path, from, to, threshold, fromSeconds(least * speed), fromSeconds(std::min(0.12, least / 4) * speed), w);
        return [this, id, quiet] {
            Ticks saved = 0;
            if (!quiet.empty())
                m_studio->editor().edit(tr("Remove pauses"), [&](Project &p) { saved = ops::removeSource(p, id, quiet, m_studio->editor().options); });
            emit message(saved > 0 ? tr("%1 s of pauses removed.").arg(toSeconds(saved), 0, 'f', 1) : tr("No pauses found with these settings."), false);
        };
    });
}

void Smart::markBeats(int every)
{
    const Media *m;
    const Clip *c = selected(true, &m);
    if (!c)
        return;
    const auto [from, to] = usedPart(*c, *m);
    start(tr("Listening for the beat"), [=, this, id = c->id, path = m->path](const Watch &w) -> Finish {
        const Beats b = findBeats(path, from, to, w);
        return [this, id, b, every] {
            int n = 0;
            if (!b.at.empty())
                m_studio->editor().edit(tr("Mark beats"), [&](Project &p) { n = ops::markBeats(p, id, b.at, every); });
            emit message(n ? tr("Beats marked: %1 (%2 per minute)").arg(n).arg(qRound(b.tempo)) : tr("No clear beat found."), false);
        };
    });
}

void Smart::lineUp()
{
    const Project &p = m_studio->project();
    const Clip *a = nullptr, *b = nullptr;
    for (const QString &id : m_studio->selection())
        if (const Clip *c = p.clip(id))
            if (const Media *m = p.mediaById(c->mediaId); m && (m->hasAudio || m->kind == MediaKind::Audio)) {
                if (a && b) {
                    a = nullptr;
                    break;
                }
                (a ? b : a) = c;
            }
    if (!a || !b) {
        emit message(tr("Select two clips that recorded the same sound."), true);
        return;
    }
    // A clip on the main track stays where it is.
    if (p.tracks[p.find(b->id).track].main)
        std::swap(a, b);
    start(tr("Comparing the sound"), [this, ia = a->id, ib = b->id, pa = p.mediaById(a->mediaId)->path, pb = p.mediaById(b->mediaId)->path](const Watch &w) -> Finish {
        const Offset o = soundOffset(pa, pb, w);
        return [this, ia, ib, o] {
            if (o.certainty < 0.25) {
                emit message(tr("These clips do not seem to have the same sound."), true);
                return;
            }
            bool ok = false;
            m_studio->editor().edit(tr("Line up by sound"), [&](Project &p) { ok = ops::lineUp(p, ia, ib, o.shift); });
            emit message(ok ? tr("Lined up.") : tr("Clips with changed speed cannot be lined up."), !ok);
        };
    });
}

void Smart::follow(const QRectF &box, bool size, bool turn)
{
    setAiming(false);
    const Project &p = m_studio->project();
    const QString id = m_studio->selection().value(0);
    const Clip *c = p.clip(id);
    const Ticks now = p.fps.snap(fromSeconds(m_studio->position()));
    const QPointF centre = box.center();
    // The video below that point, whatever else lies on top
    const Clip *base = nullptr;
    QRectF inside;
    for (const Track &t : p.tracks)
        for (const Clip &k : t.clips) {
            const Media *m = p.mediaById(k.mediaId);
            if (base || t.hidden || k.id == id || !k.contains(now) || k.type != ClipType::Media || !m || m->kind != MediaKind::Video)
                continue;
            const Ticks l = now - k.start;
            const QSizeF s = SceneBuilder::layerSize(p, k);
            QTransform w;
            w.translate((0.5 + k.value("x", l)) * p.width, (0.5 + k.value("y", l)) * p.height);
            w.rotate(k.value("rotation", l));
            w.scale(k.value("scale", l), k.value("scale", l));
            w.translate(-s.width() / 2, -s.height() / 2);
            w.scale(s.width(), s.height());
            const QTransform back = w.inverted();
            const QPointF u = back.map(QPointF(centre.x() * p.width, centre.y() * p.height));
            if (u.x() < 0 || u.y() < 0 || u.x() > 1 || u.y() > 1)
                continue;
            QRectF r = back.mapRect(QRectF(box.x() * p.width, box.y() * p.height, box.width() * p.width, box.height() * p.height));
            if (k.flipH)
                r.moveLeft(1 - r.right());
            if (k.flipV)
                r.moveTop(1 - r.bottom());
            const double cl = k.value("cropL", l), ct = k.value("cropT", l), cw = std::max(0.01, 1 - cl - k.value("cropR", l)), ch = std::max(0.01, 1 - ct - k.value("cropB", l));
            inside = QRectF(cl + r.x() * cw, ct + r.y() * ch, r.width() * cw, r.height() * ch);
            base = &k;
        }
    if (!c || !base) {
        emit message(tr("There is no video below this place."), true);
        return;
    }
    const Media m = *p.mediaById(base->mediaId);
    const auto [from, to] = usedPart(*base, m);
    std::shared_ptr<Steady> steady;
    if (const double k = base->value("stabilise", 0); k > 0)
        if (const auto camera = CameraPath::load(m.path)) {
            steady = std::make_shared<Steady>(camera, std::max<Ticks>(0, from - 2 * kSecond), std::min(m.duration, to + 2 * kSecond), k);
            // The box was drawn on the steady picture; find it in the original one.
            const double a = double(m.width) / m.height;
            const Similarity s = steady->at(base->sourceTime(now - base->start));
            const QPointF q = s.map({(inside.center().x() - 0.5) * a, inside.center().y() - 0.5});
            const QSizeF z(inside.width() * s.scale(), inside.height() * s.scale());
            inside = QRectF(q.x() / a + 0.5 - z.width() / 2, q.y() + 0.5 - z.height() / 2, z.width(), z.height());
        }
    // Only as much as both clips are on screen together
    const Ticks x = base->sourceTime(std::max<Ticks>(0, c->start - base->start)), y = base->sourceTime(std::min(base->duration, c->end() - base->start));
    const Ticks first = std::max(from, std::min(x, y)), last = std::min(to, std::max(x, y));
    const Ticks at = base->sourceTime(now - base->start);
    start(tr("Following the object"), [=, this, bid = base->id, path = pictures(m)](const Watch &w) -> Finish {
        const ObjectTrack track = followObject(path, inside.intersected(QRectF(0, 0, 1, 1)), at, first, last, w);
        return [=, this] {
            bool ok = false;
            if (track.spots.size() > 2)
                m_studio->editor().edit(tr("Follow object"), [&](Project &p) { ok = ops::follow(p, id, bid, track, now, {size, turn}, steady.get()); });
            if (!ok)
                emit message(tr("The object could not be followed. Choose a spot with clear details and draw the box closely around it."), true);
            else if (track.lost)
                emit message(tr("The object was followed until it disappeared or changed too much."), false);
            else
                emit message(tr("Done. The clip now follows the object."), false);
        };
    });
}

void Smart::measureCameras()
{
    const Project &p = m_studio->project();
    for (const Track &t : p.tracks)
        for (const Clip &c : t.clips) {
            const Media *m = p.mediaById(c.mediaId);
            if (c.value("stabilise", 0) <= 0 || !m || m->kind != MediaKind::Video || m_measured.contains(m->path) || m_studio->missing().contains(m->path))
                continue;
            if (CameraPath::load(m->path))
                continue;
            m_measured.insert(m->path);
            start(tr("Measuring the camera shake"), [this, original = m->path, path = pictures(*m)](const Watch &w) -> Finish {
                const bool ok = CameraPath::measure(original, path, w);
                return [this, original, ok] {
                    m_measured.remove(original);
                    if (ok)
                        m_studio->player()->setProject(m_studio->project()); // draws again, now steady
                    else
                        emit message(tr("The camera shake could not be measured."), true);
                };
            });
        }
}

} // namespace cutora
