#pragma once
#include "../analysis/motion.h"
#include "../analysis/sounds.h"
#include "operations.h"

// Turns what the analyses found in a file into changes of the project.
namespace cutora::ops {

// The moment within a clip at which `source` (a time in its file) is shown;
// -1 if the clip does not show it.
Ticks localAt(const Clip &c, Ticks source);
// Splits several clips at the same moment. Right halves that belonged together
// still do, but no longer with the left ones. Returns the right halves.
QStringList splitTogether(Project &p, const QStringList &ids, Ticks at);
// Splits a clip, and the sound that belongs to it, at moments of its file.
int splitAtSource(Project &p, const QString &id, const std::vector<Ticks> &moments);
// Cuts stretches of the file out of a clip and closes the gaps. Returns the time saved.
Ticks removeSource(Project &p, const QString &id, const std::vector<Span> &spans, const Options &o);
int markBeats(Project &p, const QString &id, const std::vector<Ticks> &beats, int every);
// Moves `id` so that both clips sound at the same time. `shift` as from soundOffset(reference, id).
bool lineUp(Project &p, const QString &reference, const QString &id, Ticks shift);

struct Follow {
    bool size = true, turn = false;
};
// Lets clip `id` move with an object in clip `base`, starting from its place at the time `now`.
bool follow(Project &p, const QString &id, const QString &base, const ObjectTrack &track, Ticks now, const Follow &f, const Steady *steady = nullptr);

} // namespace cutora::ops
