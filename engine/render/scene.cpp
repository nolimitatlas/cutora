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
        const QString path = o.useProxies && !m->proxy.isEmpty() ? m->proxy : m->path;
        Source &s = m_sources[c.id];
        s.lastUse = m_tick;
        if (s.path != path) {
            VideoReader::Options ro;
            ro.hardware = o.hardwareDecoding;
            s = {path, VideoReader::open(path, ro), false, m_tick};
            s.failed = !s.reader;
        }
        if (s.reader)
            l.picture = s.reader->frameAt(std::clamp<Ticks>(c.sourceTime(l.local), 0, std::max<Ticks>(0, m->duration)), c.reverse);
    }
    if (!l.picture)
        scene.missing.append(m->path);
    return bool(l.picture);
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
    for (auto it = m_sources.begin(); it != m_sources.end();)
        it = m_tick - it->second.lastUse > 90 ? m_sources.erase(it) : std::next(it);
    return scene;
}

void SceneBuilder::forget()
{
    m_sources.clear();
    m_stills.clear();
}

} // namespace cutora
