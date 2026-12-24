#pragma once
#include "../model/project.h"
#include <QSet>

// Editing operations: plain functions that change a Project. Undo, autosave and
// change notification live in Editor, so each function only has to be correct.
namespace cutora::ops {

struct Options {
    bool magnet = true;  // main track stays free of gaps
    bool linkage = true; // clips above and below travel with the main clip they start on
};

Track newTrack(TrackKind kind);
TrackKind trackKindFor(const Project &p, const Clip &c);
bool accepts(const Track &t, TrackKind kind);
bool hasRoom(const Track &t, Ticks start, Ticks duration, const QSet<QString> &ignore = {});
// A track of the right kind with room, creating one in the usual place if needed.
int trackWithRoom(Project &p, TrackKind kind, Ticks start, Ticks duration, int preferred = -1, const QSet<QString> &ignore = {});
void insertSorted(Track &t, const Clip &c);
void pruneEmptyTracks(Project &p);

// Longest the clip can be with the source material it has (images and text: unlimited).
Ticks maxDuration(const Project &p, const Clip &c);

Clip clipFromMedia(const Project &p, const Media &m, Ticks duration = 0);
// Puts a clip on the timeline; returns its id.
QString addClip(Project &p, Clip c, int track, Ticks at, const Options &o);
QString split(Project &p, const QString &clipId, Ticks at); // id of the right half, empty if not possible
void remove(Project &p, const QStringList &ids, bool closeGap, const Options &o);
void move(Project &p, const QStringList &ids, const QString &leader, Ticks newStart, int targetTrack, const Options &o);
void trimStart(Project &p, const QString &id, Ticks newStart, const Options &o);
void trimEnd(Project &p, const QString &id, Ticks newEnd, const Options &o);
void setSpeed(Project &p, const QString &id, double speed, const Options &o);
void setSpeedCurve(Project &p, const QString &id, const QList<QPointF> &curve, const Options &o);
QStringList duplicate(Project &p, const QStringList &ids, const Options &o);
QStringList paste(Project &p, const QList<Clip> &clips, const QList<TrackKind> &kinds, Ticks at, const Options &o);
QString freezeFrame(Project &p, const QString &id, Ticks at, Ticks duration, const Options &o);
QString detachAudio(Project &p, const QString &id);
void replaceMedia(Project &p, const QString &id, const Media &m);
void normalize(Project &p); // sorts, removes stale transitions, clamps

} // namespace cutora::ops
