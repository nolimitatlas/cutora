#include "models.h"

namespace cutora {

namespace {
// Brings `rows` in line with `next` with the fewest signals. Order is kept for
// rows that stay; new ones are appended.
template<class Row, class Id, class Remove, class Insert, class Change>
void sync(QList<Row> &rows, const QList<Row> &next, Id id, Remove remove, Insert insert, Change change)
{
    QHash<QString, int> at;
    for (int i = 0; i < next.size(); ++i)
        at.insert(id(next[i]), i);
    for (int i = int(rows.size()) - 1; i >= 0; --i)
        if (!at.contains(id(rows[i])))
            remove(i);
    QSet<QString> have;
    for (int i = 0; i < rows.size(); ++i) {
        have.insert(id(rows[i]));
        const Row &n = next[at.value(id(rows[i]))];
        if (!(rows[i] == n)) {
            rows[i] = n;
            change(i);
        }
    }
    for (const Row &n : next)
        if (!have.contains(id(n)))
            insert(n);
}

enum ClipRole { IdRole = Qt::UserRole, KindRole, NameRole, PathRole, TextRole, TransitionRole, TransitionDurationRole, SourceKeyRole, TrackRole, StartRole,
                DurationRole, SpeedRole, SelectedRole, MutedRole, MissingRole, ReverseRole, GroupedRole, StillRole, AudibleRole, EffectsRole, AspectRole, KeysRole };
enum MediaRole { MIdRole = Qt::UserRole, MKindRole, MNameRole, MPathRole, MDurationRole, MInfoRole, MUsedRole, MMissingRole, MProxyRole };
} // namespace

QHash<int, QByteArray> ClipModel::roleNames() const
{
    return {{IdRole, "clipId"}, {KindRole, "kind"}, {NameRole, "name"}, {PathRole, "path"}, {TextRole, "label"}, {TransitionRole, "transition"},
            {TransitionDurationRole, "transitionDuration"}, {SourceKeyRole, "sourceKey"}, {TrackRole, "track"}, {StartRole, "start"},
            {DurationRole, "duration"}, {SpeedRole, "speed"}, {SelectedRole, "selected"}, {MutedRole, "muted"}, {MissingRole, "missing"},
            {ReverseRole, "reverse"}, {GroupedRole, "grouped"}, {StillRole, "still"}, {AudibleRole, "audible"}, {EffectsRole, "effects"},
            {AspectRole, "aspect"}, {KeysRole, "keys"}};
}

QVariant ClipModel::data(const QModelIndex &i, int role) const
{
    if (!i.isValid() || i.row() >= m_rows.size())
        return {};
    const Row &r = m_rows[i.row()];
    switch (role) {
    case IdRole: return r.id;
    case KindRole: return r.kind;
    case NameRole: return r.name;
    case PathRole: return r.path;
    case TextRole: return r.text;
    case TransitionRole: return r.transition;
    case TransitionDurationRole: return r.transitionDuration;
    case SourceKeyRole: return r.sourceKey;
    case TrackRole: return r.track;
    case StartRole: return r.start;
    case DurationRole: return r.duration;
    case SpeedRole: return r.speed;
    case SelectedRole: return r.selected;
    case MutedRole: return r.muted;
    case MissingRole: return r.missing;
    case ReverseRole: return r.reverse;
    case GroupedRole: return r.grouped;
    case StillRole: return r.still;
    case AudibleRole: return r.audible;
    case EffectsRole: return r.effects;
    case AspectRole: return r.aspect;
    case KeysRole: return r.keys;
    }
    return {};
}

void ClipModel::update(const Project &p, const QSet<QString> &selection, const QSet<QString> &missing)
{
    QList<Row> next;
    for (int t = 0; t < p.tracks.size(); ++t)
        for (const Clip &c : p.tracks[t].clips) {
            Row r;
            r.id = c.id;
            r.track = t;
            r.name = c.name;
            r.start = toSeconds(c.start);
            r.duration = toSeconds(c.duration);
            r.speed = c.averageSpeed();
            r.selected = selection.contains(c.id);
            r.muted = c.muted;
            r.reverse = c.reverse;
            r.grouped = !c.groupId.isEmpty();
            r.effects = int(c.effects.size());
            r.transition = c.transition.type;
            r.transitionDuration = c.transition.type.isEmpty() ? 0 : toSeconds(c.transition.duration);
            if (c.type == ClipType::Text) {
                r.kind = QStringLiteral("text");
                r.text = c.text.text.simplified();
            } else if (c.type == ClipType::Effect) {
                r.kind = QStringLiteral("effect");
                r.text = c.name;
            } else {
                r.text = c.name;
                r.kind = p.tracks[t].kind == TrackKind::Audio ? QStringLiteral("audio") : QStringLiteral("video");
                if (const Media *m = p.mediaById(c.mediaId)) {
                    r.path = m->path;
                    r.still = m->kind == MediaKind::Image;
                    r.audible = m->hasAudio && !c.freeze;
                    r.aspect = m->height > 0 ? double(m->width) / m->height : 1;
                    r.missing = missing.contains(m->path);
                }
                r.sourceKey = QStringLiteral("%1 %2 %3 %4 %5 %6").arg(c.mediaId).arg(c.srcIn).arg(c.speed).arg(c.reverse).arg(c.freeze).arg(c.duration);
                for (const QPointF &q : c.speedCurve)
                    r.sourceKey += QStringLiteral(" %1,%2").arg(q.x()).arg(q.y());
            }
            QSet<Ticks> keys;
            for (const Param &a : c.params)
                for (const Keyframe &k : a.keys)
                    keys.insert(k.t);
            for (const Effect &e : c.effects)
                for (const Param &a : e.params)
                    for (const Keyframe &k : a.keys)
                        keys.insert(k.t);
            QList<Ticks> sorted(keys.begin(), keys.end());
            std::sort(sorted.begin(), sorted.end());
            for (Ticks k : sorted)
                r.keys.append(toSeconds(k));
            next.append(r);
        }
    sync(m_rows, next, [](const Row &r) { return r.id; },
         [&](int i) { beginRemoveRows({}, i, i); m_rows.removeAt(i); endRemoveRows(); },
         [&](const Row &r) { beginInsertRows({}, int(m_rows.size()), int(m_rows.size())); m_rows.append(r); endInsertRows(); },
         [&](int i) { emit dataChanged(index(i), index(i)); });
}

QHash<int, QByteArray> MediaModel::roleNames() const
{
    return {{MIdRole, "mediaId"}, {MKindRole, "kind"}, {MNameRole, "name"}, {MPathRole, "path"}, {MDurationRole, "duration"},
            {MInfoRole, "info"}, {MUsedRole, "used"}, {MMissingRole, "missing"}, {MProxyRole, "hasProxy"}};
}

QVariant MediaModel::data(const QModelIndex &i, int role) const
{
    if (!i.isValid() || i.row() >= m_rows.size())
        return {};
    const Row &r = m_rows[i.row()];
    const Media &m = r.media;
    switch (role) {
    case MIdRole: return m.id;
    case MKindRole: return m.kind == MediaKind::Video ? QStringLiteral("video") : m.kind == MediaKind::Audio ? QStringLiteral("audio") : QStringLiteral("image");
    case MNameRole: return m.name;
    case MPathRole: return m.path;
    case MDurationRole: return m.kind == MediaKind::Image ? 0. : toSeconds(m.duration);
    case MInfoRole: {
        QStringList s;
        if (m.width > 0)
            s << QStringLiteral("%1 × %2").arg(m.width).arg(m.height);
        if (m.fps > 0)
            s << QStringLiteral("%1 fps").arg(QString::number(m.fps, 'g', 4));
        if (!m.codec.isEmpty())
            s << m.codec;
        return s.join(QStringLiteral(" · "));
    }
    case MUsedRole: return r.used;
    case MMissingRole: return r.missing;
    case MProxyRole: return !m.proxy.isEmpty();
    }
    return {};
}

void MediaModel::update(const Project &p, const QSet<QString> &missing)
{
    QSet<QString> used;
    for (const Track &t : p.tracks)
        for (const Clip &c : t.clips)
            used.insert(c.mediaId);
    QList<Row> next;
    for (const Media &m : p.media)
        next.append({m, used.contains(m.id), missing.contains(m.path)});
    sync(m_rows, next, [](const Row &r) { return r.media.id; },
         [&](int i) { beginRemoveRows({}, i, i); m_rows.removeAt(i); endRemoveRows(); },
         [&](const Row &r) { beginInsertRows({}, int(m_rows.size()), int(m_rows.size())); m_rows.append(r); endInsertRows(); },
         [&](int i) { emit dataChanged(index(i), index(i)); });
}

} // namespace cutora
