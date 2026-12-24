#pragma once
#include "../model/project.h"

namespace cutora {

struct Cue {
    Ticks start = 0, end = 0;
    QString text;
};
// Reads SubRip (.srt) and WebVTT cue blocks; formatting tags are dropped.
QList<Cue> parseSubtitles(const QString &text);
QString writeSrt(const QList<Cue> &cues);

// Puts cues on a text track of their own. `style` is the look they share.
QStringList addCues(Project &p, const QList<Cue> &cues, const Clip &style);
// All text clips that are switched on, in order of appearance.
QList<Cue> collectCues(const Project &p);

} // namespace cutora
