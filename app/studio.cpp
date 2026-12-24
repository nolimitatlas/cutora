#include "studio.h"
#include "media/cache.h"
#include "render/animation.h"
#include "render/effects.h"
#include <QTransform>
#include <algorithm>

namespace cutora {

static Studio *s_studio = nullptr;
Studio *Studio::instance() { return s_studio; }
Studio *Studio::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(s_studio, QJSEngine::CppOwnership);
    return s_studio;
}

Studio::Studio(QObject *parent) : QObject(parent), m_clips(this), m_mediaModel(this)
{
    s_studio = this;
    connect(&m_editor, &Editor::changed, this, &Studio::onChanged);
    connect(&m_player, &Player::finished, this, [this] {
        m_timer.stop();
        setPosition(m_player.position());
        emit playingChanged();
        if (m_loop) {
            seek(0);
            play(1);
        }
    });
    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.setInterval(15);
    connect(&m_timer, &QTimer::timeout, this, &Studio::tick);
}

Studio::~Studio() { s_studio = nullptr; }

void Studio::load(const Project &p, bool matchFirstClip)
{
    m_player.pause();
    m_timer.stop();
    m_selection.clear();
    m_position = 0;
    m_player.setProject({});
    m_autoShape = matchFirstClip;
    m_editor.reset(p);
    m_player.seek(0);
    emit selectionChanged();
    emit positionChanged();
    emit playingChanged();
}

void Studio::setMissing(const QSet<QString> &paths)
{
    if (paths == m_missing)
        return;
    m_missing = paths;
    m_clips.update(project(), {m_selection.begin(), m_selection.end()}, m_missing);
    m_mediaModel.update(project(), m_missing);
}

void Studio::onChanged()
{
    const Project &p = project();
    ++m_revision;
    ++m_valueTick;
    m_player.setProject(p);
    if (!playing() && !m_peeking && m_position > p.duration())
        seek(duration());
    m_selection.removeIf([&](const QString &id) { return !p.find(id); });

    QVariantList tracks, markers;
    for (const Track &t : p.tracks) {
        static const char *kinds[] = {"video", "text", "effect", "audio"};
        tracks.append(QVariantMap{{"id", t.id}, {"kind", QString::fromLatin1(kinds[int(t.kind)])}, {"main", t.main}, {"muted", t.muted}, {"hidden", t.hidden}, {"locked", t.locked}});
    }
    for (const Marker &m : p.markers)
        markers.append(QVariantMap{{"t", toSeconds(m.t)}, {"label", m.label}, {"beat", m.beat}});
    // Tracks first: clip rows refer to them.
    if (tracks != m_tracks) {
        m_tracks = tracks;
        emit tracksChanged();
    }
    if (markers != m_markers) {
        m_markers = markers;
        emit markersChanged();
    }
    m_clips.update(p, {m_selection.begin(), m_selection.end()}, m_missing);
    m_mediaModel.update(p, m_missing);
    refreshCurrent();
    emit selectionChanged();
    emit changed();
    emit valuesChanged();
}

void Studio::setPosition(Ticks t)
{
    if (t == m_position)
        return;
    m_position = t;
    emit positionChanged();
    if (const Clip *c = currentClip()) {
        const auto animated = [](const Param &p) { return p.animated(); };
        bool any = std::any_of(c->params.begin(), c->params.end(), animated);
        for (const Effect &e : c->effects)
            any = any || std::any_of(e.params.begin(), e.params.end(), animated);
        if (any) {
            ++m_valueTick;
            emit valuesChanged();
        }
    }
}

void Studio::tick()
{
    if (m_player.playing())
        setPosition(std::min(m_player.position(), project().duration()));
}

// --- Playback ---------------------------------------------------------------

void Studio::togglePlay() { playing() ? pause() : play(1); }

void Studio::play(double rate)
{
    if (project().duration() <= 0)
        return;
    m_player.play(rate);
    m_timer.start();
    emit playingChanged();
}

void Studio::pause()
{
    if (!playing())
        return;
    m_player.pause();
    m_timer.stop();
    setPosition(m_player.position());
    emit positionChanged();
    emit playingChanged();
}

void Studio::shuttle(int direction)
{
    const double r = playing() ? rate() : 0;
    play(r * direction > 0 ? std::clamp(r * 2, -8., 8.) : direction);
}

void Studio::seek(double t)
{
    const Ticks to = std::clamp<Ticks>(project().fps.snap(fromSeconds(t)), 0, project().duration());
    // At the very end the last frame is shown rather than nothing.
    m_player.seek(std::min(to, std::max<Ticks>(0, project().duration() - (playing() ? 0 : project().fps.frame()))));
    setPosition(to);
}

void Studio::step(int frames)
{
    pause();
    seek(position() + frames * frame());
}

void Studio::toEdit(int direction)
{
    Ticks best = direction > 0 ? project().duration() : 0;
    const Ticks tol = project().fps.frame() / 2;
    for (const Track &t : project().tracks)
        for (const Clip &c : t.clips)
            for (Ticks e : {c.start, c.end()})
                if (direction > 0 ? e > m_position + tol && e < best : e < m_position - tol && e > best)
                    best = e;
    seek(toSeconds(best));
}

QString Studio::timecode(double t) const
{
    const FrameRate r = project().fps;
    const int whole = std::max(1, qRound(r.fps()));
    const qint64 n = std::max<qint64>(0, r.indexAt(fromSeconds(t) + r.frame() / 100));
    const qint64 s = n / whole;
    return QStringLiteral("%1:%2:%3:%4").arg(s / 3600, 2, 10, QLatin1Char('0')).arg(s / 60 % 60, 2, 10, QLatin1Char('0')).arg(s % 60, 2, 10, QLatin1Char('0')).arg(n % whole, 2, 10, QLatin1Char('0'));
}

// --- Selection --------------------------------------------------------------

void Studio::refreshSelection()
{
    // Grouped and linked clips are always selected together.
    QSet<QString> tags;
    for (const QString &id : std::as_const(m_selection))
        if (const Clip *c = project().clip(id))
            for (const QString &g : {c->groupId, c->linkId})
                if (!g.isEmpty())
                    tags.insert(g);
    if (!tags.isEmpty())
        for (const Track &t : project().tracks)
            for (const Clip &c : t.clips)
                if ((tags.contains(c.groupId) || tags.contains(c.linkId)) && !m_selection.contains(c.id))
                    m_selection.append(c.id);
    m_clips.update(project(), {m_selection.begin(), m_selection.end()}, m_missing);
    refreshCurrent();
    ++m_valueTick;
    emit selectionChanged();
    emit valuesChanged();
}

void Studio::select(const QString &id, bool toggle)
{
    if (!toggle)
        m_selection = {id};
    else if (m_selection.contains(id)) {
        const Clip *c = project().clip(id);
        m_selection.removeIf([&](const QString &o) {
            const Clip *d = project().clip(o);
            return o == id || (c && d && ((!c->groupId.isEmpty() && c->groupId == d->groupId) || (!c->linkId.isEmpty() && c->linkId == d->linkId)));
        });
    } else
        m_selection.append(id);
    refreshSelection();
}

void Studio::selectMany(const QStringList &ids)
{
    m_selection = ids;
    m_selection.removeIf([&](const QString &id) { return !project().find(id); });
    refreshSelection();
}

void Studio::selectAll()
{
    m_selection.clear();
    for (const Track &t : project().tracks)
        if (!t.locked)
            for (const Clip &c : t.clips)
                m_selection.append(c.id);
    refreshSelection();
}

void Studio::selectArea(double from, double to, int first, int last)
{
    QStringList ids;
    for (int i = std::max(0, first); i <= last && i < project().tracks.size(); ++i)
        if (!project().tracks[i].locked)
            for (const Clip &c : project().tracks[i].clips)
                if (c.end() > fromSeconds(from) && c.start < fromSeconds(to))
                    ids.append(c.id);
    if (ids != m_selection)
        selectMany(ids);
}

void Studio::clearSelection()
{
    if (!m_selection.isEmpty())
        selectMany({});
}

void Studio::selectNew(const QStringList &ids) { selectMany(ids); }

const Clip *Studio::currentClip() const { return m_selection.isEmpty() ? nullptr : project().clip(m_selection.first()); }

Ticks Studio::localTime(const Clip &c) const
{
    return std::clamp<Ticks>(m_position - c.start, 0, std::max<Ticks>(0, c.duration - project().fps.frame()));
}

void Studio::refreshCurrent()
{
    QVariantMap m;
    QVariantList stack;
    if (const Clip *c = currentClip()) {
        const ClipRef r = project().find(c->id);
        const Track &t = project().tracks[r.track];
        const Media *media = project().mediaById(c->mediaId);
        QString kind = c->type == ClipType::Text ? "text" : c->type == ClipType::Effect ? "effect" : t.kind == TrackKind::Audio ? "audio" : media && media->kind == MediaKind::Image ? "image" : "video";
        m = {{"id", c->id}, {"kind", kind}, {"name", c->name}, {"start", toSeconds(c->start)}, {"duration", toSeconds(c->duration)},
             {"speed", c->speed}, {"averageSpeed", c->averageSpeed()}, {"reverse", c->reverse}, {"freeze", c->freeze}, {"keepPitch", c->keepPitch},
             {"flipH", c->flipH}, {"flipV", c->flipV}, {"blend", c->blend.isEmpty() ? QStringLiteral("normal") : c->blend}, {"maskType", c->mask.type}, {"maskInvert", c->mask.invert},
             {"chromaKey", c->chromaKey}, {"chromaColor", c->chromaColor}, {"lut", c->lut}, {"muted", c->muted}, {"grouped", !c->groupId.isEmpty()},
             {"linked", !c->linkId.isEmpty()}, {"visual", kind != "audio"}, {"audible", kind == "audio" || (kind == "video" && media && media->hasAudio && !c->freeze)},
             {"track", r.track}, {"mainTrack", t.main}, {"path", media ? media->path : QString()}, {"locked", t.locked}};
        for (const char *k : {"rgb", "r", "g", "b"})
            m[QStringLiteral("curve.") + k] = c->curves.value(k);
        QVariantList speed;
        for (const QPointF &q : c->speedCurve)
            speed.append(q);
        m["speedCurve"] = speed;
        for (auto [key, a] : {std::pair{"animIn", &c->animIn}, {"animOut", &c->animOut}, {"animLoop", &c->animLoop}}) {
            m[key] = a->type;
            m[QLatin1String(key) + QStringLiteral("Duration")] = toSeconds(a->duration);
        }
        m["transition"] = c->transition.type;
        m["transitionDuration"] = toSeconds(c->transition.duration);
        QVariantMap colors;
        for (auto it = c->transition.colors.begin(); it != c->transition.colors.end(); ++it)
            colors[it.key()] = it.value();
        m["transitionColors"] = colors;
        m["joined"] = r.clip > 0 && t.clips[r.clip - 1].end() == c->start && t.kind == TrackKind::Video;
        if (c->type == ClipType::Text) {
            const TextStyle &s = c->text;
            const QVariantMap text{{"text", s.text}, {"font", s.font}, {"size", s.size}, {"bold", s.bold}, {"italic", s.italic}, {"underline", s.underline},
                {"uppercase", s.uppercase}, {"color", s.color}, {"color2", s.color2}, {"strokeWidth", s.strokeWidth}, {"strokeColor", s.strokeColor},
                {"shadowOpacity", s.shadowOpacity}, {"shadowDistance", s.shadowDistance}, {"shadowBlur", s.shadowBlur}, {"shadowAngle", s.shadowAngle},
                {"shadowColor", s.shadowColor}, {"glow", s.glow}, {"glowColor", s.glowColor}, {"bgOpacity", s.bgOpacity}, {"bgRadius", s.bgRadius},
                {"bgPadding", s.bgPadding}, {"bgColor", s.bgColor}, {"letterSpacing", s.letterSpacing}, {"lineSpacing", s.lineSpacing}, {"align", s.align},
                {"maxWidth", s.maxWidth}, {"wordMode", s.wordMode}, {"highlightColor", s.highlightColor}, {"timed", !s.words.isEmpty()}};
            for (auto it = text.begin(); it != text.end(); ++it)
                m[QStringLiteral("text.") + it.key()] = it.value();
        }
        for (const Effect &e : c->effects) {
            QVariantMap info = effectInfo(e.type, false);
            QVariantList cs = info["colors"].toList();
            for (QVariant &v : cs) {
                QVariantMap one = v.toMap();
                one["value"] = e.colors.value(one["id"].toString(), one["value"].toString());
                v = one;
            }
            info["colors"] = cs;
            info["uid"] = e.uid;
            info["name"] = e.colors.value("name");
            info["enabled"] = e.enabled;
            stack.append(info);
        }
    }
    if (m != m_current) {
        m_current = m;
        emit currentChanged();
    }
    if (stack != m_effectStack) {
        m_effectStack = stack;
        emit effectStackChanged();
    }
}

// --- History ----------------------------------------------------------------

void Studio::undo()
{
    if (!canUndo())
        return;
    const QString l = undoLabel();
    m_editor.undo();
    emit toast(tr("Undone: %1").arg(l));
}

void Studio::redo()
{
    if (!canRedo())
        return;
    const QString l = redoLabel();
    m_editor.redo();
    emit toast(tr("Redone: %1").arg(l));
}

void Studio::endGesture()
{
    m_editor.endGesture();
    if (std::exchange(m_peeking, false))
        seek(position()); // the preview was showing the edge being trimmed
}

void Studio::cancelGesture()
{
    m_editor.cancelGesture();
    if (std::exchange(m_peeking, false))
        seek(position());
}

// --- Timeline ---------------------------------------------------------------

void Studio::setBackground(const QString &c) { m_editor.edit(tr("Background"), [&](Project &p) { p.background = c; }, "background"); }
void Studio::setMagnet(bool on) { m_editor.options.magnet = on; emit optionsChanged(); }
void Studio::setLinkage(bool on) { m_editor.options.linkage = on; emit optionsChanged(); }
void Studio::setSnapping(bool on) { m_snapping = on; emit optionsChanged(); }

// In a project made with "match first clip", footage added to the empty timeline
// decides the shape and frame rate.
void Studio::adoptShape(Project &p, const Media &m)
{
    if (!m_autoShape || m.kind == MediaKind::Audio || m.width <= 0 || m.height <= 0)
        return;
    m_autoShape = false;
    if (p.duration() > 0)
        return;
    const double shrink = std::min(1.0, 3840.0 / std::max(m.width, m.height));
    p.width = int(m.width * shrink) / 2 * 2;
    p.height = int(m.height * shrink) / 2 * 2;
    if (m.fps <= 0)
        return;
    static const FrameRate rates[] = {{24000, 1001}, {24, 1}, {25, 1}, {30000, 1001}, {30, 1}, {50, 1}, {60000, 1001}, {60, 1}};
    double best = 1e9;
    for (const FrameRate &r : rates)
        if (const double d = std::abs(r.fps() - m.fps); d < best) {
            best = d;
            p.fps = r;
        }
}

QString Studio::addMedia(const QString &mediaId, double seconds, int track)
{
    const Media *m = project().mediaById(mediaId);
    if (!m)
        return {};
    const bool visual = m->kind != MediaKind::Audio;
    // Without a chosen place, footage joins the main track and sound starts at the playhead.
    if (track < 0 && seconds < 0 && visual)
        track = project().mainTrack();
    QString id;
    m_editor.edit(tr("Add %1").arg(m->name), [&](Project &p) {
        adoptShape(p, *m);
        id = ops::addClip(p, ops::clipFromMedia(p, *m), track, at(seconds), m_editor.options);
    });
    selectNew({id});
    return id;
}

void Studio::addMediaList(const QStringList &ids, double seconds)
{
    Ticks t = at(seconds);
    QStringList added;
    m_editor.edit(tr("Add clips"), [&](Project &p) {
        for (const QString &mid : ids)
            if (const Media *m = p.mediaById(mid)) {
                const Media copy = *m;
                adoptShape(p, copy);
                const Clip c = ops::clipFromMedia(p, copy);
                const bool visual = copy.kind != MediaKind::Audio;
                added.append(ops::addClip(p, c, visual ? p.mainTrack() : -1, t, m_editor.options));
                if (visual)
                    if (const Clip *placed = p.clip(added.last()))
                        t = placed->end();
            }
    });
    selectNew(added);
}

void Studio::removeMedia(const QStringList &ids)
{
    m_editor.edit(tr("Remove media"), [&](Project &p) {
        QStringList clips;
        for (const Track &t : p.tracks)
            for (const Clip &c : t.clips)
                if (ids.contains(c.mediaId))
                    clips.append(c.id);
        if (!clips.isEmpty())
            ops::remove(p, clips, false, m_editor.options);
        p.media.removeIf([&](const Media &m) { return ids.contains(m.id); });
    });
}


QString Studio::addText(const QVariantMap &style, double seconds, int track)
{
    QString id;
    m_editor.edit(tr("Add text"), [&](Project &p) {
        Clip c;
        c.type = ClipType::Text;
        c.name = tr("Text");
        c.duration = p.fps.snap(3 * kSecond);
        for (auto it = style.begin(); it != style.end(); ++it)
            applyField(p, c, it.key(), it.value());
        id = ops::addClip(p, c, track, at(seconds), m_editor.options);
    });
    selectNew({id});
    return id;
}

QString Studio::addEffectClip(const QString &type, double seconds, int track)
{
    const EffectSpec *spec = effectSpec(type);
    if (!spec)
        return {};
    QString id;
    m_editor.edit(tr("Add %1").arg(spec->label), [&](Project &p) {
        Clip c;
        c.type = ClipType::Effect;
        c.name = spec->label;
        c.duration = p.fps.snap(3 * kSecond);
        c.effects.append(makeEffect(*spec));
        c.effects.last().uid = newId();
        id = ops::addClip(p, c, track, at(seconds), m_editor.options);
    });
    selectNew({id});
    return id;
}

void Studio::split(bool allTracks)
{
    QStringList ids, made;
    for (const Track &t : project().tracks)
        for (const Clip &c : t.clips)
            if (c.start < m_position && c.end() > m_position && (allTracks || m_selection.isEmpty() ? (allTracks || t.main) : m_selection.contains(c.id)))
                ids.append(c.id);
    // Nothing selected under the playhead: cut whatever is there, main track first.
    if (ids.isEmpty())
        for (const Track &t : project().tracks)
            for (const Clip &c : t.clips)
                if (ids.isEmpty() && c.start < m_position && c.end() > m_position)
                    ids.append(c.id);
    m_editor.edit(tr("Split"), [&](Project &p) {
        QHash<QString, QString> links;
        for (const QString &id : std::as_const(ids)) {
            const QString right = ops::split(p, id, m_position);
            if (right.isEmpty())
                continue;
            made.append(right);
            // The right halves of a group form a group of their own.
            Clip *c = p.clip(right);
            for (QString *tag : {&c->groupId, &c->linkId})
                if (!tag->isEmpty()) {
                    if (!links.contains(*tag))
                        links.insert(*tag, newId());
                    *tag = links.value(*tag);
                }
        }
    });
    if (made.isEmpty())
        emit toast(tr("Move the playhead over a clip to split it."));
    else
        selectNew(made);
}

void Studio::splitAt(const QString &id, double t)
{
    QString right;
    m_editor.edit(tr("Split"), [&](Project &p) { right = ops::split(p, id, fromSeconds(t)); });
    if (!right.isEmpty())
        selectNew({right});
}

void Studio::remove(bool closeGap)
{
    if (m_selection.isEmpty())
        return;
    const QStringList ids = m_selection;
    m_editor.edit(tr("Delete"), [&](Project &p) { ops::remove(p, ids, closeGap, m_editor.options); });
}

void Studio::duplicate()
{
    QStringList made;
    m_editor.edit(tr("Duplicate"), [&](Project &p) { made = ops::duplicate(p, m_selection, m_editor.options); });
    if (!made.isEmpty())
        selectNew(made);
}

void Studio::copy()
{
    if (m_selection.isEmpty())
        return;
    m_clipboard.clear();
    m_clipboardKinds.clear();
    for (const Track &t : project().tracks)
        for (const Clip &c : t.clips)
            if (m_selection.contains(c.id)) {
                m_clipboard.append(c);
                m_clipboardKinds.append(t.kind);
            }
    emit clipboardChanged();
}

void Studio::cut()
{
    copy();
    remove();
}

void Studio::paste()
{
    QList<Clip> clips;
    QList<TrackKind> kinds;
    for (int i = 0; i < m_clipboard.size(); ++i)
        if (m_clipboard[i].type != ClipType::Media || project().mediaById(m_clipboard[i].mediaId)) {
            clips.append(m_clipboard[i]);
            kinds.append(m_clipboardKinds[i]);
        }
    if (clips.isEmpty())
        return;
    QStringList made;
    m_editor.edit(tr("Paste"), [&](Project &p) { made = ops::paste(p, clips, kinds, m_position, m_editor.options); });
    selectNew(made);
}

void Studio::pasteAttributes()
{
    if (m_clipboard.isEmpty())
        return;
    const Clip from = m_clipboard.first();
    eachSelected(tr("Paste look"), [&](Project &, Clip &c) {
        c.params = from.params;
        c.effects = from.effects;
        for (Effect &e : c.effects)
            e.uid = newId();
        c.blend = from.blend;
        c.mask = from.mask;
        c.flipH = from.flipH;
        c.flipV = from.flipV;
        c.chromaKey = from.chromaKey;
        c.chromaColor = from.chromaColor;
        c.lut = from.lut;
        c.curves = from.curves;
        c.animIn = from.animIn;
        c.animOut = from.animOut;
        c.animLoop = from.animLoop;
        if (c.type == ClipType::Text && from.type == ClipType::Text) {
            const TextStyle own = c.text;
            c.text = from.text;
            c.text.text = own.text;
            c.text.words = own.words;
        }
    });
}

void Studio::trimToPlayhead(bool left)
{
    QStringList ids;
    for (const Track &t : project().tracks)
        for (const Clip &c : t.clips)
            if (c.start < m_position && c.end() > m_position && (m_selection.contains(c.id) || (m_selection.isEmpty() && t.main)))
                ids.append(c.id);
    if (ids.isEmpty())
        return;
    const Ticks pos = m_position, start = project().clip(ids.first())->start;
    m_editor.edit(left ? tr("Trim start") : tr("Trim end"), [&](Project &p) {
        for (const QString &id : std::as_const(ids))
            left ? ops::trimStart(p, id, pos, m_editor.options) : ops::trimEnd(p, id, pos, m_editor.options);
    });
    // With the magnet on, the clip has moved back to where it began.
    if (const Clip *c = left ? project().clip(ids.first()) : nullptr; c && c->start == start)
        seek(toSeconds(start));
}

void Studio::dragClips(const QString &leader, double start, int track)
{
    const QStringList ids = m_selection.contains(leader) ? m_selection : QStringList{leader};
    m_editor.preview(tr("Move"), [&](Project &p) { ops::move(p, ids, leader, fromSeconds(start), track, m_editor.options); });
}

void Studio::trimClip(const QString &id, bool start, double t)
{
    pause();
    m_editor.preview(start ? tr("Trim start") : tr("Trim end"), [&](Project &p) {
        start ? ops::trimStart(p, id, p.fps.snap(fromSeconds(t)), m_editor.options) : ops::trimEnd(p, id, p.fps.snap(fromSeconds(t)), m_editor.options);
    });
    if (const Clip *c = project().clip(id)) {
        m_peeking = true;
        m_player.seek(start ? c->start : c->end() - project().fps.frame());
    }
}

double Studio::snap(double seconds, double tolerance, const QStringList &except) const
{
    if (!m_snapping)
        return -1;
    double best = -1, distance = tolerance;
    const auto consider = [&](Ticks t) {
        const double s = toSeconds(t), d = std::abs(s - seconds);
        if (d <= distance) {
            distance = d;
            best = s;
        }
    };
    consider(0);
    for (const Track &t : project().tracks)
        for (const Clip &c : t.clips)
            if (!except.contains(c.id)) {
                consider(c.start);
                consider(c.end());
            }
    for (const Marker &m : project().markers)
        consider(m.t);
    consider(m_position); // last, so that it wins a tie
    return best;
}

void Studio::freezeFrame()
{
    const Clip *c = currentClip();
    if (!c || !c->contains(m_position))
        for (const Clip &m : project().tracks[project().mainTrack()].clips)
            if (m.contains(m_position))
                c = &m;
    if (!c || !c->contains(m_position)) {
        emit toast(tr("Move the playhead over a video to freeze it."));
        return;
    }
    const QString id = c->id;
    QString made;
    m_editor.edit(tr("Freeze frame"), [&](Project &p) { made = ops::freezeFrame(p, id, m_position, p.fps.snap(3 * kSecond), m_editor.options); });
    if (!made.isEmpty())
        selectNew({made});
}

void Studio::detachAudio()
{
    const QStringList ids = m_selection;
    m_editor.edit(tr("Separate audio"), [&](Project &p) {
        for (const QString &id : ids)
            ops::detachAudio(p, id);
    });
    refreshSelection();
}

void Studio::group(bool on)
{
    if (m_selection.isEmpty())
        return;
    const QString tag = on ? newId() : QString();
    eachSelected(on ? tr("Group") : tr("Ungroup"), [&](Project &, Clip &c) { c.groupId = tag; });
    refreshSelection();
}

void Studio::unlink()
{
    eachSelected(tr("Unlink audio"), [](Project &, Clip &c) { c.linkId.clear(); });
}

void Studio::replaceMedia(const QString &mediaId)
{
    const Media *m = project().mediaById(mediaId);
    const Clip *c = currentClip();
    if (!m || !c || c->type != ClipType::Media)
        return;
    const QString id = c->id;
    const Media copy = *m;
    m_editor.edit(tr("Replace"), [&](Project &p) { ops::replaceMedia(p, id, copy); });
}

void Studio::setSpeed(double speed)
{
    const QStringList ids = m_selection;
    m_editor.edit(tr("Speed"), [&](Project &p) {
        for (const QString &id : ids)
            ops::setSpeed(p, id, speed, m_editor.options);
    }, "speed");
}

void Studio::setSpeedCurve(const QVariantList &points)
{
    QList<QPointF> curve;
    for (const QVariant &v : points)
        curve.append(v.canConvert<QPointF>() && v.typeId() != QMetaType::QVariantMap ? v.toPointF() : QPointF(v.toMap()["x"].toDouble(), v.toMap()["y"].toDouble()));
    const QStringList ids = m_selection;
    m_editor.edit(tr("Speed curve"), [&](Project &p) {
        for (const QString &id : ids)
            ops::setSpeedCurve(p, id, curve, m_editor.options);
    }, "speedCurve");
}

void Studio::addMarker(const QString &label)
{
    const Ticks t = m_position;
    m_editor.edit(tr("Marker"), [&](Project &p) {
        // A second press in the same place takes the marker away again.
        if (p.markers.removeIf([&](const Marker &m) { return m.t == t; }) && label.isEmpty())
            return;
        p.markers.append({t, label});
        std::sort(p.markers.begin(), p.markers.end(), [](const Marker &a, const Marker &b) { return a.t < b.t; });
    });
}

void Studio::editMarker(double t, const QString &label)
{
    m_editor.edit(tr("Marker"), [&](Project &p) {
        for (Marker &m : p.markers)
            if (std::abs(toSeconds(m.t) - t) < 1e-4)
                m.label = label;
    });
}

void Studio::removeMarker(double t)
{
    m_editor.edit(tr("Remove marker"), [&](Project &p) { p.markers.removeIf([&](const Marker &m) { return std::abs(toSeconds(m.t) - t) < 1e-4; }); });
}

void Studio::setTrack(int track, const QString &flag, bool on)
{
    if (track < 0 || track >= project().tracks.size())
        return;
    m_editor.edit(tr("Track"), [&](Project &p) {
        Track &t = p.tracks[track];
        (flag == "muted" ? t.muted : flag == "hidden" ? t.hidden : t.locked) = on;
    });
}

void Studio::setCanvas(int w, int h)
{
    m_autoShape = false;
    m_editor.edit(tr("Canvas size"), [&](Project &p) {
        p.width = std::clamp(w, 16, 7680) / 2 * 2;
        p.height = std::clamp(h, 16, 7680) / 2 * 2;
    });
}

void Studio::setFps(int num, int den)
{
    m_editor.edit(tr("Frame rate"), [&](Project &p) {
        p.fps = {num, den};
        // Every edge moves to the nearest frame of the new rate. Rounding edges
        // rather than lengths keeps neighbours touching.
        for (Track &t : p.tracks)
            for (Clip &c : t.clips) {
                const Ticks end = p.fps.snap(c.end()), length = c.duration;
                c.start = p.fps.snap(c.start);
                c.duration = std::max(end - c.start, p.fps.frame());
                if (c.duration > length && c.type == ClipType::Media && ops::maxDuration(p, c) < c.duration)
                    c.srcIn = std::max<Ticks>(0, c.srcIn - (c.duration - length));
            }
        for (Marker &m : p.markers)
            m.t = p.fps.snap(m.t);
        ops::normalize(p);
    });
}

void Studio::rename(const QString &name)
{
    m_editor.edit(tr("Rename"), [&](Project &p) { p.name = name; });
}

// --- Properties -------------------------------------------------------------

bool Studio::eachSelected(const QString &label, const std::function<void(Project &, Clip &)> &f, const QString &merge)
{
    const QStringList ids = m_selection;
    return m_editor.edit(label, [&](Project &p) {
        for (const QString &id : ids)
            if (const ClipRef r = p.find(id); r && !p.tracks[r.track].locked)
                f(p, p.tracks[r.track].clips[r.clip]);
    }, merge);
}

const Param *Studio::findParam(const Clip &c, const QString &id)
{
    const auto in = [](const ParamMap &m, const QString &k) { auto it = m.constFind(k); return it == m.constEnd() ? nullptr : &*it; };
    if (id.startsWith("fx:")) {
        const QStringList s = id.split(':');
        for (const Effect &e : c.effects)
            if (e.uid == s[1])
                return in(e.params, s.value(2));
        return nullptr;
    }
    return id.startsWith("tr:") ? in(c.transition.params, id.mid(3)) : in(c.params, id);
}

double Studio::defaultOf(const Clip &c, const QString &id)
{
    const auto in = [](const EffectSpec *s, const QString &k) {
        if (s)
            for (const ParamSpec &p : s->params)
                if (p.id == k)
                    return p.def;
        const ParamSpec *own = clipParamSpec(k); // a filter carries the colour settings
        return k == "intensity" ? 1. : own ? own->def : 0.;
    };
    if (id.startsWith("fx:")) {
        const QStringList s = id.split(':');
        for (const Effect &e : c.effects)
            if (e.uid == s[1])
                return in(effectSpec(e.type), s.value(2));
        return 0;
    }
    if (id.startsWith("tr:"))
        return in(effectSpec(c.transition.type, true), id.mid(3));
    const ParamSpec *s = clipParamSpec(id);
    return s ? s->def : 0;
}

Param *Studio::makeParam(Clip &c, const QString &id)
{
    if (!findParam(c, id)) {
        Param fresh;
        fresh.v = defaultOf(c, id);
        if (id.startsWith("fx:")) {
            const QStringList s = id.split(':');
            Effect *found = nullptr;
            for (Effect &e : c.effects)
                if (e.uid == s[1])
                    found = &e;
            if (!found)
                return nullptr;
            found->params.insert(s.value(2), fresh);
        } else if (id.startsWith("tr:")) {
            if (c.transition.type.isEmpty())
                return nullptr;
            c.transition.params.insert(id.mid(3), fresh);
        } else if (clipParamSpec(id)) {
            c.params.insert(id, fresh);
        } else {
            return nullptr;
        }
    }
    if (id.startsWith("fx:")) {
        const QStringList s = id.split(':');
        for (Effect &e : c.effects)
            if (e.uid == s[1])
                return &e.params[s.value(2)];
    }
    return id.startsWith("tr:") ? &c.transition.params[id.mid(3)] : &c.params[id];
}

double Studio::param(const QString &id) const
{
    const Clip *c = currentClip();
    if (!c)
        return 0;
    const Param *p = findParam(*c, id);
    return p ? p->at(localTime(*c)) : defaultOf(*c, id);
}

void Studio::setParams(const QVariantMap &values)
{
    if (values.isEmpty())
        return;
    const QString first = values.firstKey();
    const ParamSpec *spec = clipParamSpec(first);
    eachSelected(spec ? spec->label : tr("Adjust"), [&](Project &p, Clip &c) {
        for (auto it = values.begin(); it != values.end(); ++it)
            if (Param *a = makeParam(c, it.key())) {
                if (a->animated())
                    a->setKey(localTime(c), it.value().toDouble(), p.fps.frame() / 2);
                else
                    a->v = it.value().toDouble();
            }
    }, values.keys().join(','));
}

void Studio::setParam(const QString &id, double value) { setParams({{id, value}}); }

void Studio::resetParams(const QStringList &ids)
{
    eachSelected(tr("Reset"), [&](Project &, Clip &c) {
        for (const QString &id : ids) {
            if (id.startsWith("fx:") || id.startsWith("tr:")) {
                if (Param *a = findParam(c, id) ? makeParam(c, id) : nullptr)
                    *a = Param{defaultOf(c, id), {}};
            } else {
                c.params.remove(id);
            }
        }
    });
}

int Studio::keyState(const QString &id) const
{
    const Clip *c = currentClip();
    const Param *p = c ? findParam(*c, id) : nullptr;
    if (!p || !p->animated())
        return 0;
    return p->keyIndexNear(localTime(*c), project().fps.frame() / 2) >= 0 ? 2 : 1;
}

void Studio::toggleKey(const QString &id)
{
    // Several ids separated by commas act as one, e.g. "x,y".
    const QStringList ids = id.split(',');
    const Clip *cur = currentClip();
    if (!cur)
        return;
    const bool remove = keyState(ids.first()) == 2;
    eachSelected(remove ? tr("Remove keyframe") : tr("Add keyframe"), [&](Project &p, Clip &c) {
        for (const QString &one : ids) {
            Param *a = makeParam(c, one);
            if (!a)
                continue;
            const Ticks t = localTime(c), tol = p.fps.frame() / 2;
            if (!remove) {
                a->setKey(t, a->at(t), tol);
            } else if (const int k = a->keyIndexNear(t, tol); k >= 0) {
                a->v = a->at(t);
                a->keys.removeAt(k);
            }
        }
    });
}

void Studio::toKey(const QString &id, int direction)
{
    const Clip *c = currentClip();
    const Param *p = c ? findParam(*c, id.section(',', 0, 0)) : nullptr;
    if (!p)
        return;
    const Ticks now = localTime(*c), tol = project().fps.frame() / 2;
    Ticks best = -1;
    for (const Keyframe &k : p->keys)
        if (direction > 0 ? k.t > now + tol && (best < 0 || k.t < best) : k.t < now - tol && k.t > best)
            best = k.t;
    if (best >= 0)
        seek(toSeconds(c->start + best));
}

static const char *const kEasings[] = {"linear", "easeIn", "easeOut", "easeInOut", "hold"};

QString Studio::keyEasing(const QString &id) const
{
    const Clip *c = currentClip();
    const Param *p = c ? findParam(*c, id.section(',', 0, 0)) : nullptr;
    const int k = p ? p->keyIndexNear(localTime(*c), project().fps.frame() / 2) : -1;
    return k < 0 ? QString() : QString::fromLatin1(kEasings[int(p->keys[k].easing)]);
}

void Studio::setKeyEasing(const QString &id, const QString &easing)
{
    int e = 3;
    for (int i = 0; i < 5; ++i)
        if (easing == QLatin1String(kEasings[i]))
            e = i;
    eachSelected(tr("Keyframe easing"), [&](Project &p, Clip &c) {
        for (const QString &one : id.split(','))
            if (Param *a = findParam(c, one) ? makeParam(c, one) : nullptr)
                if (const int k = a->keyIndexNear(localTime(c), p.fps.frame() / 2); k >= 0)
                    a->keys[k].easing = Easing(e);
    });
}

void Studio::clearKeys()
{
    eachSelected(tr("Remove all keyframes"), [&](Project &, Clip &c) {
        const Ticks t = localTime(c);
        const auto flatten = [&](ParamMap &m) {
            for (Param &a : m)
                if (a.animated())
                    a = Param{a.at(t), {}};
        };
        flatten(c.params);
        for (Effect &e : c.effects)
            flatten(e.params);
    });
}

bool Studio::applyField(Project &p, Clip &c, const QString &f, const QVariant &v)
{
    const auto anim = [&](Animation &a, bool length) {
        if (length)
            a.duration = std::clamp<Ticks>(fromSeconds(v.toDouble()), p.fps.frame(), std::max(p.fps.frame(), c.duration));
        else
            a.type = v.toString();
    };
    if (f == "name") c.name = v.toString();
    else if (f == "reverse") c.reverse = v.toBool();
    else if (f == "keepPitch") c.keepPitch = v.toBool();
    else if (f == "flipH") c.flipH = v.toBool();
    else if (f == "flipV") c.flipV = v.toBool();
    else if (f == "blend") c.blend = v.toString() == "normal" ? QString() : v.toString();
    else if (f == "maskType") c.mask.type = v.toString();
    else if (f == "maskInvert") c.mask.invert = v.toBool();
    else if (f == "chromaKey") c.chromaKey = v.toBool();
    else if (f == "chromaColor") c.chromaColor = v.toString();
    else if (f == "lut") c.lut = v.toString();
    else if (f == "muted") c.muted = v.toBool();
    else if (f == "animIn") anim(c.animIn, false);
    else if (f == "animOut") anim(c.animOut, false);
    else if (f == "animLoop") anim(c.animLoop, false);
    else if (f == "animInDuration") anim(c.animIn, true);
    else if (f == "animOutDuration") anim(c.animOut, true);
    else if (f == "animLoopDuration") anim(c.animLoop, true);
    else if (f == "transition") c.transition = v.toString().isEmpty() ? Transition{} : c.transition;
    else if (f == "transitionDuration") c.transition.duration = std::max(p.fps.frame() * 2, p.fps.snap(fromSeconds(v.toDouble())));
    else if (f.startsWith("curve.")) {
        if (v.toString().isEmpty()) c.curves.remove(f.mid(6));
        else c.curves[f.mid(6)] = v.toString();
    } else if (f.startsWith("text.")) {
        TextStyle &s = c.text;
        const QString k = f.mid(5);
        static const QHash<QString, double TextStyle::*> numbers{{"size", &TextStyle::size}, {"strokeWidth", &TextStyle::strokeWidth}, {"shadowOpacity", &TextStyle::shadowOpacity},
            {"shadowDistance", &TextStyle::shadowDistance}, {"shadowBlur", &TextStyle::shadowBlur}, {"shadowAngle", &TextStyle::shadowAngle}, {"glow", &TextStyle::glow},
            {"bgOpacity", &TextStyle::bgOpacity}, {"bgRadius", &TextStyle::bgRadius}, {"bgPadding", &TextStyle::bgPadding}, {"letterSpacing", &TextStyle::letterSpacing},
            {"lineSpacing", &TextStyle::lineSpacing}, {"maxWidth", &TextStyle::maxWidth}};
        static const QHash<QString, bool TextStyle::*> flags{{"bold", &TextStyle::bold}, {"italic", &TextStyle::italic}, {"underline", &TextStyle::underline}, {"uppercase", &TextStyle::uppercase}};
        static const QHash<QString, QString TextStyle::*> strings{{"font", &TextStyle::font}, {"color", &TextStyle::color}, {"color2", &TextStyle::color2}, {"strokeColor", &TextStyle::strokeColor},
            {"shadowColor", &TextStyle::shadowColor}, {"glowColor", &TextStyle::glowColor}, {"bgColor", &TextStyle::bgColor}, {"align", &TextStyle::align}, {"wordMode", &TextStyle::wordMode},
            {"highlightColor", &TextStyle::highlightColor}};
        if (k == "text") {
            s.text = v.toString();
            retimeWords(c);
        } else if (auto n = numbers.constFind(k); n != numbers.constEnd()) s.*(*n) = v.toDouble();
        else if (auto b = flags.constFind(k); b != flags.constEnd()) s.*(*b) = v.toBool();
        else if (auto t = strings.constFind(k); t != strings.constEnd()) s.*(*t) = v.toString();
        else return false;
    } else if (clipParamSpec(f)) {
        c.params[f].v = v.toDouble();
    } else {
        return false;
    }
    return true;
}

// After a caption is corrected by hand its words keep their timing where the
// count still matches; otherwise the time is shared out by word length.
void Studio::retimeWords(Clip &c)
{
    if (c.text.words.isEmpty())
        return;
    const QStringList now = c.text.text.simplified().split(' ', Qt::SkipEmptyParts);
    if (now.size() == c.text.words.size()) {
        for (int i = 0; i < now.size(); ++i)
            c.text.words[i].text = now[i];
        return;
    }
    const Ticks from = c.text.words.first().start, to = c.text.words.last().end;
    qint64 letters = 0, done = 0;
    for (const QString &w : now)
        letters += w.size() + 1;
    c.text.words.clear();
    for (const QString &w : now) {
        const Ticks a = from + (to - from) * done / letters;
        done += w.size() + 1;
        c.text.words.append({w, a, from + (to - from) * done / letters});
    }
}

void Studio::set(const QString &field, const QVariant &value)
{
    if (field == "text.text") { // only ever one clip's words
        const QString id = m_selection.value(0);
        m_editor.edit(tr("Edit text"), [&](Project &p) {
            if (Clip *c = p.clip(id))
                applyField(p, *c, field, value);
        }, field);
        return;
    }
    if (!eachSelected(tr("Change"), [&](Project &p, Clip &c) {
            if (!field.startsWith("text.") || c.type == ClipType::Text)
                applyField(p, c, field, value);
        }, field))
        return;
}

static QVariantMap describe(const ParamSpec &s)
{
    return {{"id", s.id}, {"label", s.label}, {"min", s.min}, {"max", s.max}, {"def", s.def}, {"scale", s.scale}, {"unit", s.unit}, {"keyable", s.keyable}};
}

QVariantList Studio::paramSpecs(const QString &group) const
{
    QVariantList out;
    for (const ParamSpec &s : clipParamSpecs())
        if (s.group == group)
            out.append(describe(s));
    return out;
}

// --- Effects ----------------------------------------------------------------

QVariantMap Studio::effectInfo(const QString &type, bool transition) const
{
    if (type == "filter")
        return {{"type", type}, {"label", tr("Filter")}, {"category", "Filter"}, {"colors", QVariantList()},
                {"params", QVariantList{QVariantMap{{"id", "intensity"}, {"label", tr("Intensity")}, {"min", 0.}, {"max", 1.}, {"def", 1.}, {"scale", 100.}, {"unit", "%"}, {"keyable", true}}}}};
    const EffectSpec *s = effectSpec(type, transition);
    if (!s)
        return {};
    QVariantList params, colors;
    for (const ParamSpec &p : s->params) {
        params.append(describe(p));
        if (transition) { // a transition has one setting for its whole length
            QVariantMap m = params.last().toMap();
            m["keyable"] = false;
            params.last() = m;
        }
    }
    for (const EffectSpec::Color &c : s->colors)
        colors.append(QVariantMap{{"id", c.id}, {"label", c.label}, {"value", c.def}});
    return {{"type", s->id}, {"label", s->label}, {"category", s->category}, {"params", params}, {"colors", colors}};
}

QVariantList Studio::effectCatalog(bool transitions) const
{
    QVariantList out;
    for (const EffectSpec &s : effectSpecs())
        if (s.transition == transitions)
            out.append(QVariantMap{{"id", s.id}, {"label", s.label}, {"category", s.category}});
    return out;
}

QVariantList Studio::animationCatalog(const QString &slot, bool text) const
{
    const int want = slot == "in" ? AnimationSpec::In : slot == "out" ? AnimationSpec::Out : AnimationSpec::Loop;
    QVariantList out{QVariantMap{{"id", ""}, {"label", tr("None")}}};
    for (const AnimationSpec &s : animationSpecs())
        if ((s.slots_ & want) && (text || !s.textOnly))
            out.append(QVariantMap{{"id", s.id}, {"label", s.label}});
    return out;
}

void Studio::addEffect(const QString &type, const QString &clipId)
{
    const EffectSpec *spec = effectSpec(type);
    if (!spec)
        return;
    if (!clipId.isEmpty())
        select(clipId);
    if (!currentClip()) {
        addEffectClip(type);
        return;
    }
    if (!eachSelected(tr("Add %1").arg(spec->label), [&](Project &p, Clip &c) {
            if (const ClipRef r = p.find(c.id); p.tracks[r.track].kind == TrackKind::Audio)
                return;
            Effect e = makeEffect(*spec);
            e.uid = newId();
            c.effects.append(e);
        }))
        emit toast(tr("Effects can be added to pictures and text."));
}

void Studio::removeEffect(const QString &uid)
{
    eachSelected(tr("Remove effect"), [&](Project &, Clip &c) { c.effects.removeIf([&](const Effect &e) { return e.uid == uid; }); });
}

void Studio::moveEffect(const QString &uid, int by)
{
    eachSelected(tr("Reorder effects"), [&](Project &, Clip &c) {
        for (int i = 0; i < c.effects.size(); ++i)
            if (c.effects[i].uid == uid) {
                c.effects.move(i, std::clamp<int>(i + by, 0, int(c.effects.size()) - 1));
                return;
            }
    });
}

void Studio::enableEffect(const QString &uid, bool on)
{
    eachSelected(on ? tr("Turn effect on") : tr("Turn effect off"), [&](Project &, Clip &c) {
        for (Effect &e : c.effects)
            if (e.uid == uid)
                e.enabled = on;
    });
}

void Studio::setEffectColor(const QString &uid, const QString &id, const QString &color)
{
    eachSelected(tr("Colour"), [&](Project &, Clip &c) {
        if (uid == "tr" && !c.transition.type.isEmpty())
            c.transition.colors[id] = color;
        for (Effect &e : c.effects)
            if (e.uid == uid)
                e.colors[id] = color;
    }, uid + id);
}

void Studio::addTransition(const QString &type, const QString &clipId)
{
    const EffectSpec *spec = effectSpec(type, true);
    if (!spec)
        return;
    // Without a chosen clip: the cut nearest to the playhead, preferring selected clips.
    QString target = clipId;
    if (target.isEmpty()) {
        double best = 1e18;
        for (const Track &t : project().tracks)
            for (int i = 1; i < t.clips.size(); ++i)
                if (t.kind == TrackKind::Video && t.clips[i - 1].end() == t.clips[i].start) {
                    double d = std::abs(double(t.clips[i].start - m_position));
                    if (!m_selection.contains(t.clips[i].id) && !m_selection.contains(t.clips[i - 1].id))
                        d += 1e15;
                    if (d < best) {
                        best = d;
                        target = t.clips[i].id;
                    }
                }
    }
    bool done = false;
    m_editor.edit(tr("Add %1").arg(spec->label), [&](Project &p) {
        const ClipRef r = p.find(target);
        if (!r || r.clip == 0)
            return;
        Track &t = p.tracks[r.track];
        Clip &c = t.clips[r.clip];
        if (t.kind != TrackKind::Video || t.clips[r.clip - 1].end() != c.start)
            return;
        const Ticks length = c.transition.type.isEmpty() ? p.fps.snap(kSecond / 2) : c.transition.duration;
        c.transition = makeTransition(*spec, length);
        done = true;
    });
    if (done)
        selectNew({target});
    else
        emit toast(tr("A transition needs two clips that touch each other."));
}

void Studio::transitionToAll()
{
    const Clip *c = currentClip();
    if (!c || c->transition.type.isEmpty())
        return;
    const Transition tr_ = c->transition;
    const int track = project().find(c->id).track;
    m_editor.edit(tr("Transition on all cuts"), [&](Project &p) {
        QList<Clip> &clips = p.tracks[track].clips;
        for (int i = 1; i < clips.size(); ++i)
            if (clips[i - 1].end() == clips[i].start)
                clips[i].transition = tr_;
    });
}

void Studio::applyLook(const QVariantMap &values)
{
    eachSelected(tr("Apply look"), [&](Project &, Clip &c) {
        for (const ParamSpec &s : clipParamSpecs())
            if (s.group == "color" || s.group == "lift" || s.group == "gamma" || s.group == "gain" || s.group == "hsl") {
                if (values.contains(s.id)) c.params[s.id] = Param{values[s.id].toDouble(), {}};
                else c.params.remove(s.id);
            }
        c.curves.clear();
        for (const char *k : {"rgb", "r", "g", "b"})
            if (const QString v = values.value(QStringLiteral("curve.") + k).toString(); !v.isEmpty())
                c.curves[k] = v;
        c.lut = values.value("lut").toString();
        if (values.contains("lutAmount"))
            c.params["lutAmount"] = Param{values["lutAmount"].toDouble(), {}};
    });
}

QVariantMap Studio::currentLook() const
{
    QVariantMap out;
    const Clip *c = currentClip();
    if (!c)
        return out;
    for (const ParamSpec &s : clipParamSpecs())
        if ((s.group == "color" || s.group == "lift" || s.group == "gamma" || s.group == "gain" || s.group == "hsl" || s.group == "lut") && c->params.contains(s.id))
            out[s.id] = c->value(s.id, localTime(*c));
    for (auto it = c->curves.begin(); it != c->curves.end(); ++it)
        out[QStringLiteral("curve.") + it.key()] = it.value();
    if (!c->lut.isEmpty())
        out["lut"] = c->lut;
    return out;
}

Effect Studio::filterEffect(const QString &label, const QVariantMap &look)
{
    Effect e;
    e.uid = newId();
    e.type = "filter";
    e.params["intensity"].v = 1;
    if (!label.isEmpty())
        e.colors["name"] = label;
    for (auto it = look.begin(); it != look.end(); ++it)
        if (it.key().startsWith("curve.") || it.key() == "lut")
            e.colors[it.key()] = it.value().toString();
        else
            e.params[it.key()].v = it.value().toDouble();
    if (look.contains("lut") && !look.contains("lutAmount"))
        e.params["lutAmount"].v = 1;
    return e;
}

void Studio::addFilter(const QString &label, const QVariantMap &look, const QString &clipId)
{
    if (!clipId.isEmpty())
        select(clipId);
    if (!currentClip()) {
        addFilterClip(label, look);
        return;
    }
    if (!eachSelected(tr("Filter %1").arg(label), [&](Project &p, Clip &c) {
            if (const ClipRef r = p.find(c.id); p.tracks[r.track].kind == TrackKind::Audio)
                return;
            // One filter at a time; choosing another one swaps it.
            for (Effect &e : c.effects)
                if (e.type == "filter") {
                    const double strength = e.params.value("intensity").v;
                    const QString uid = e.uid;
                    e = filterEffect(label, look);
                    e.uid = uid;
                    e.params["intensity"].v = strength;
                    return;
                }
            c.effects.append(filterEffect(label, look));
        }))
        return;
}

void Studio::addFilterClip(const QString &label, const QVariantMap &look, double seconds)
{
    QString id;
    m_editor.edit(tr("Filter %1").arg(label), [&](Project &p) {
        Clip c;
        c.type = ClipType::Effect;
        c.name = label;
        c.duration = p.fps.snap(3 * kSecond);
        c.effects.append(filterEffect(label, look));
        id = ops::addClip(p, c, -1, at(seconds), m_editor.options);
    });
    selectNew({id});
}

// The most common strongly coloured value along the border of the clip's picture.
void Studio::detectKeyColor()
{
    const Clip *c = currentClip();
    const Media *m = c ? project().mediaById(c->mediaId) : nullptr;
    if (!m)
        return;
    const QImage img = makeThumbnail(m->path, m->kind == MediaKind::Image, c->sourceTime(localTime(*c)), 180);
    QHash<int, int> votes;
    QHash<int, std::array<qint64, 3>> sums;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x) {
            if (x > img.width() / 12 && x < img.width() * 11 / 12 && y > img.height() / 10)
                continue;
            const QColor q = img.pixelColor(x, y);
            if (q.hsvSaturation() < 70 || q.value() < 40)
                continue;
            const int bin = q.hsvHue() / 15;
            ++votes[bin];
            sums[bin][0] += q.red();
            sums[bin][1] += q.green();
            sums[bin][2] += q.blue();
        }
    int best = -1;
    for (auto it = votes.begin(); it != votes.end(); ++it)
        if (best < 0 || it.value() > votes[best])
            best = it.key();
    if (best < 0 || votes[best] < 50) {
        emit toast(tr("No clear background colour was found."));
        return;
    }
    const int n = votes[best];
    set("chromaColor", QColor(int(sums[best][0] / n), int(sums[best][1] / n), int(sums[best][2] / n)).name(QColor::HexArgb));
}

double Studio::sourceTime(const QString &id, double local) const
{
    const Clip *c = project().clip(id);
    return c ? std::max(0., toSeconds(c->sourceTime(fromSeconds(local)))) : 0;
}

QString Studio::cutNear(double seconds, double tolerance, int track) const
{
    QString best;
    double d = tolerance;
    for (int t = 0; t < project().tracks.size(); ++t) {
        const Track &tr = project().tracks[t];
        if (tr.kind != TrackKind::Video || (track >= 0 && t != track))
            continue;
        for (int i = 1; i < tr.clips.size(); ++i)
            if (const double e = std::abs(toSeconds(tr.clips[i].start) - seconds); tr.clips[i - 1].end() == tr.clips[i].start && e < d) {
                d = e;
                best = tr.clips[i].id;
            }
        // Dropped in the middle of a clip: use the nearer of its two ends.
        if (track >= 0 && best.isEmpty())
            for (int i = 0; i < tr.clips.size(); ++i)
                if (tr.clips[i].contains(fromSeconds(seconds))) {
                    const bool right = fromSeconds(seconds) - tr.clips[i].start > tr.clips[i].duration / 2;
                    const int k = right ? i + 1 : i;
                    if (k > 0 && k < tr.clips.size() && tr.clips[k - 1].end() == tr.clips[k].start)
                        best = tr.clips[k].id;
                }
    }
    return best;
}

// --- Preview ----------------------------------------------------------------

QSizeF Studio::boxSize(const Clip &c) const
{
    if (c.type == ClipType::Text)
        return m_text.render(c, localTime(c), {project().width, project().height}, 0.25).textBox;
    return SceneBuilder::layerSize(project(), c);
}

QVariantMap Studio::box() const
{
    const Clip *c = currentClip();
    if (!c || c->type == ClipType::Effect || !c->contains(m_position))
        return {};
    const ClipRef r = project().find(c->id);
    if (project().tracks[r.track].kind == TrackKind::Audio || project().tracks[r.track].hidden)
        return {};
    const QSizeF s = boxSize(*c);
    return {{"x", param("x")}, {"y", param("y")}, {"scale", param("scale")}, {"rotation", param("rotation")},
            {"w", s.width() / project().width}, {"h", s.height() / project().height}, {"locked", project().tracks[r.track].locked}};
}

QString Studio::clipAt(double x, double y) const
{
    const Project &p = project();
    for (const Track &t : p.tracks) { // topmost first
        if (t.hidden || t.locked || t.kind == TrackKind::Audio || t.kind == TrackKind::Effect)
            continue;
        for (const Clip &c : t.clips) {
            if (!c.contains(m_position))
                continue;
            const Ticks l = localTime(c);
            const double s = c.value("scale", l);
            QTransform m;
            m.translate((0.5 + c.value("x", l)) * p.width, (0.5 + c.value("y", l)) * p.height);
            m.rotate(c.value("rotation", l));
            m.scale(s, s);
            const QPointF q = m.inverted().map(QPointF(x * p.width, y * p.height));
            const QSizeF size = boxSize(c);
            if (std::abs(q.x()) <= size.width() / 2 && std::abs(q.y()) <= size.height() / 2)
                return c.id;
        }
    }
    return {};
}

} // namespace cutora
