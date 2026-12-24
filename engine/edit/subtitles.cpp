#include "subtitles.h"
#include "operations.h"
#include <QRegularExpression>
#include <algorithm>

namespace cutora {

static Ticks parseTime(const QRegularExpressionMatch &m, int g)
{
    const QString ms = m.captured(g + 3).leftJustified(3, '0');
    return ((m.captured(g).toLongLong() * 3600 + m.captured(g + 1).toLongLong() * 60 + m.captured(g + 2).toLongLong()) * 1000 + ms.toLongLong()) * (kSecond / 1000);
}

QList<Cue> parseSubtitles(const QString &input)
{
    // The number line before a cue is optional, as are the hours.
    static const QRegularExpression timing(QStringLiteral(R"(^\s*(?:(\d+):)?(\d{1,2}):(\d{2})[,.](\d{1,3})\s*-->\s*(?:(\d+):)?(\d{1,2}):(\d{2})[,.](\d{1,3}))"));
    static const QRegularExpression tags(QStringLiteral(R"(<[^>]*>|\{\\[^}]*\})"));
    QString text = input;
    text.replace("\r\n", "\n").replace('\r', '\n').remove(QChar(0xfeff));
    const QStringList lines = text.split('\n');
    QList<Cue> out;
    for (int i = 0; i < lines.size(); ++i) {
        const auto m = timing.match(lines[i]);
        if (!m.hasMatch())
            continue;
        Cue c{parseTime(m, 1), parseTime(m, 5), {}};
        QStringList body;
        while (++i < lines.size() && !lines[i].trimmed().isEmpty())
            body.append(QString(lines[i]).remove(tags).trimmed());
        c.text = body.join('\n').trimmed();
        if (!c.text.isEmpty() && c.end > c.start)
            out.append(c);
    }
    std::stable_sort(out.begin(), out.end(), [](const Cue &a, const Cue &b) { return a.start < b.start; });
    return out;
}

QString writeSrt(const QList<Cue> &cues)
{
    const auto time = [](Ticks t) {
        const qint64 ms = (t + kSecond / 2000) / (kSecond / 1000);
        return QStringLiteral("%1:%2:%3,%4").arg(ms / 3600000, 2, 10, QLatin1Char('0')).arg(ms / 60000 % 60, 2, 10, QLatin1Char('0')).arg(ms / 1000 % 60, 2, 10, QLatin1Char('0')).arg(ms % 1000, 3, 10, QLatin1Char('0'));
    };
    QString out;
    int n = 0;
    static const QRegularExpression blank(QStringLiteral("\n\\s*\n+")); // an empty line would end the cue
    for (const Cue &c : cues)
        out += QStringLiteral("%1\n%2 --> %3\n").arg(++n).arg(time(c.start), time(c.end)) + QString(c.text).trimmed().replace(blank, "\n") + "\n\n";
    return out;
}

QStringList addCues(Project &p, const QList<Cue> &cues, const Clip &style)
{
    Track t = ops::newTrack(TrackKind::Text);
    QStringList ids;
    for (const Cue &cue : cues) {
        Clip c = style;
        c.id = newId();
        c.type = ClipType::Text;
        c.name = QStringLiteral("Subtitle");
        c.start = p.fps.snap(cue.start);
        c.duration = std::max(p.fps.snap(cue.end) - c.start, p.fps.frame());
        c.text.text = cue.text;
        c.text.words.clear();
        if (!t.clips.isEmpty()) {
            Clip &before = t.clips.last();
            if (c.start <= before.start)
                c.start = before.end();
            else if (before.end() > c.start)
                before.duration = c.start - before.start;
        }
        ids.append(c.id);
        t.clips.append(c);
    }
    if (!ids.isEmpty())
        p.tracks.insert(0, t);
    return ids;
}

QList<Cue> collectCues(const Project &p)
{
    QList<Cue> out;
    for (const Track &t : p.tracks)
        if (t.kind == TrackKind::Text && !t.hidden)
            for (const Clip &c : t.clips)
                if (c.type == ClipType::Text && !c.text.text.trimmed().isEmpty())
                    out.append({c.start, c.end(), c.text.text});
    std::stable_sort(out.begin(), out.end(), [](const Cue &a, const Cue &b) { return a.start < b.start; });
    return out;
}

} // namespace cutora
