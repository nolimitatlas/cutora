#include "scene.h"
#include "../media/probe.h"
#include <algorithm>

namespace cutora {

QSizeF SceneBuilder::layerSize(const Project &p, const Clip &c)
{
    const QSizeF canvas(p.width, p.height);
    if (c.type == ClipType::Effect)
        return canvas;
    const Media *m = p.mediaById(c.mediaId);
    if (!m || m->width <= 0 || m->height <= 0)
        return canvas;
    const double w = m->width * std::max(0.01, 1 - c.value("cropL", 0) - c.value("cropR", 0));
    const double h = m->height * std::max(0.01, 1 - c.value("cropT", 0) - c.value("cropB", 0));
    // Cropping reveals less of the picture instead of enlarging the rest.
    return QSizeF(m->width, m->height).scaled(canvas, Qt::KeepAspectRatio).width() / m->width * QSizeF(w, h);
}

bool SceneBuilder::fill(SceneLayer &l, const Project &p, const Clip &c, Ticks t, const Options &o, Scene &scene)
{
    l.clip = c;
    l.local = t - c.start;
    if (c.type == ClipType::Text) {
        const double scale = std::clamp(c.value("scale", l.local) * o.textScale, 0.05, 8.0);
        // Drawn at the size it is seen at, so enlarged text stays sharp.
        const TextPicture tp = m_text.render(c, l.local, {p.width, p.height}, scale);
        l.picture = tp.picture;
        l.size = tp.size;
        return bool(l.picture);
    }
    const Media *m = p.mediaById(c.mediaId);
    if (!m || m->kind == MediaKind::Audio)
        return false;
    l.size = layerSize(p, c);

    if (m->kind == MediaKind::Image) {
        PicturePtr *still = m_stills.object(m->path);
        if (!still) {
            still = new PicturePtr(Picture::fromImage(loadStill(m->path)));
            const PicturePtr keep = *still;
            m_stills.insert(m->path, still, int(std::clamp<qint64>(keep ? keep->bytes() >> 20 : 0, 1, 255)));
            l.picture = keep;
        } else {
            l.picture = *still;
        }
    } else {
        Source &s = source(*m, c, o, false, 0);
        if (s.reader) {
            l.picture = s.reader->frameAt(std::clamp<Ticks>(c.sourceTime(l.local), 0, std::max<Ticks>(0, m->duration)), c.reverse, o.patience);
            if (const double k = c.value("stabilise", 0); k > 0 && !c.freeze) {
                if (const Steady *st = steady(*m, c, o))
                    l.steady = st->at(std::clamp<Ticks>(c.sourceTime(l.local), 0, std::max<Ticks>(0, m->duration)));
                else
                    scene.unsteady = true;
            }
            scene.behind |= s.reader->behind();
            scene.proxies |= s.path != m->path;
            scene.bytes += l.picture ? l.picture->bytes() : 0;
        }
    }
    if (!l.picture)
        scene.missing.append(m->path);
    return bool(l.picture);
}

const Steady *SceneBuilder::steady(const Media &m, const Clip &c, const Options &o)
{
    // Transitions show a little more than the clip itself, so the correction covers that too.
    const double strength = c.value("stabilise", 0);
    const Ticks a = c.sourceTime(-kSecond), b = c.sourceTime(c.duration + kSecond);
    const Ticks from = std::max<Ticks>(0, std::min(a, b)), to = std::min(m.duration, std::max(a, b));
    Steadied &s = m_steady[c.id];
    if (s.steady && s.path == m.path && s.from == from && s.to == to && s.strength == strength)
        return s.steady.get();
    if (s.path != m.path || !s.camera) {
        s.path = m.path;
        s.camera = CameraPath::load(m.path);
        if (!s.camera && o.measure && CameraPath::measure(m.path, m.path))
            s.camera = CameraPath::load(m.path);
    }
    s.from = from;
    s.to = to;
    s.strength = strength;
    s.steady = s.camera ? std::make_unique<Steady>(s.camera, from, to, strength) : nullptr;
    return s.steady.get();
}

SceneBuilder::Source &SceneBuilder::source(const Media &m, const Clip &c, const Options &o, bool background, Ticks first)
{
    const bool small = o.useProxies && !m.proxy.isEmpty();
    const QString path = small ? m.proxy : m.path;
    Source &s = m_sources[small ? c.id + "~" : c.id];
    s.lastUse = m_tick;
    if (s.path != path) {
        s = {};
        s.path = path;
        s.lastUse = m_tick;
        const auto open = [path, original = m.path, hardware = o.hardwareDecoding] {
            VideoReader::Options ro;
            ro.hardware = hardware;
            auto r = VideoReader::open(path, ro);
            // The copy may have been deleted behind our back.
            return r || path == original ? std::move(r) : VideoReader::open(original, ro);
        };
        if (background) {
            s.opening = std::make_shared<Opening>();
            m_pool.start([open, job = s.opening, first, reverse = c.reverse] {
                job->reader = open();
                if (job->reader)
                    job->reader->frameAt(first, reverse);
                job->done.release();
            });
        } else {
            s.reader = open();
        }
    }
    if (s.opening && !background) {
        s.opening->done.acquire();
        s.reader = std::move(s.opening->reader);
        s.opening.reset();
    }
    return s;
}

void SceneBuilder::prepare(const Project &p, Ticks t, const Options &o)
{
    for (const Track &track : p.tracks) {
        if (track.hidden || track.kind == TrackKind::Audio)
            continue;
        for (int i = 0; i < track.clips.size(); ++i) {
            const Clip &c = track.clips[i];
            if (c.start <= t || c.start > t + 2 * kSecond)
                continue;
            const Media *m = p.mediaById(c.mediaId);
            if (!m || m->kind != MediaKind::Video)
                continue;
            TransitionSpan span;
            const Ticks local = transitionAt(track, i, &span) ? std::min<Ticks>(0, span.from - c.start) : 0;
            source(*m, c, o, true, std::clamp<Ticks>(c.sourceTime(local), 0, std::max<Ticks>(0, m->duration)));
        }
    }
}

ScenePtr SceneBuilder::build(const Project &p, Ticks t, const Options &o)
{
    ++m_tick;
    auto scene = std::make_shared<Scene>();
    scene->t = t;
    scene->canvas = {p.width, p.height};
    scene->fps = p.fps;
    scene->background = QColor(p.background);
    for (int ti = p.tracks.size() - 1; ti >= 0; --ti) {
        const Track &track = p.tracks[ti];
        if (track.hidden || track.kind == TrackKind::Audio)
            continue;
        SceneItem item;
        bool found = false;
        for (int i = 0; i < track.clips.size() && !found; ++i) {
            TransitionSpan span;
            if (transitionAt(track, i, &span) && span.contains(t)) {
                found = true;
                const bool a = fill(item.a, p, track.clips[i - 1], t, o, *scene), b = fill(item.b, p, track.clips[i], t, o, *scene);
                item.kind = SceneItem::Transition;
                item.progress = span.progress(t);
                item.seconds = toSeconds(t - span.from);
                if (a || b)
                    scene->items.append(item);
            }
        }
        for (int i = 0; i < track.clips.size() && !found; ++i) {
            const Clip &c = track.clips[i];
            if (!c.contains(t))
                continue;
            found = true;
            if (c.type == ClipType::Effect) {
                item.kind = SceneItem::Effects;
                item.a.clip = c;
                item.a.local = t - c.start;
                scene->items.append(item);
            } else if (fill(item.a, p, c, t, o, *scene)) {
                scene->items.append(item);
            }
        }
    }
    // Open files are kept for a while, since playback usually returns to them.
    // Copies that the project no longer mentions are let go at once: they may be deleted.
    QSet<QString> known;
    for (const Media &m : p.media)
        known << m.path << m.proxy;
    for (auto it = m_sources.begin(); it != m_sources.end();)
        it = (m_tick - it->second.lastUse > 90 || !known.contains(it->second.path)) && !it->second.opening ? m_sources.erase(it) : std::next(it);
    return scene;
}

void SceneBuilder::forget()
{
    m_pool.waitForDone();
    m_sources.clear();
    m_stills.clear();
}

} // namespace cutora
