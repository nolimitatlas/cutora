#pragma once
#include "../model/project.h"

namespace cutora {

struct AnimationSpec {
    QString id, label;
    enum Slot { In = 1, Out = 2, Loop = 4 };
    int slots_ = In | Out;
    bool textOnly = false; // works on letters or words
};
const QList<AnimationSpec> &animationSpecs();

// Offsets are fractions of the canvas; everything combines with the clip's own transform.
struct AnimState {
    double dx = 0, dy = 0, scale = 1, rotation = 0, opacity = 1;
};
// Animations that move the clip as a whole. Text-only ones are left to the text renderer.
AnimState evalAnimation(const Clip &c, Ticks local);
// How far an in/out animation has come: 0 hidden, 1 settled.
double animProgress(const Clip &c, Ticks local, bool in);

} // namespace cutora
