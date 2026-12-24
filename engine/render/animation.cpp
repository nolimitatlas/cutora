#include "animation.h"
#include <algorithm>

namespace cutora {

const QList<AnimationSpec> &animationSpecs()
{
    using S = AnimationSpec;
    static const QList<S> specs{
        {"fade", "Fade"}, {"pop", "Pop"}, {"zoom_in", "Grow"}, {"zoom_out", "Shrink"},
        {"slide_up", "Slide up"}, {"slide_down", "Slide down"}, {"slide_left", "Slide left"}, {"slide_right", "Slide right"},
        {"spin", "Spin"}, {"drop", "Drop"}, {"swing", "Swing"},
        {"typewriter", "Typewriter", S::In | S::Out, true}, {"letters_rise", "Letters rise", S::In | S::Out, true},
        {"letters_pop", "Letters pop", S::In | S::Out, true}, {"letters_spin", "Letters spin", S::In | S::Out, true},
        {"words_pop", "Words pop", S::In | S::Out, true}, {"words_fade", "Words fade", S::In | S::Out, true},
        {"words_drop", "Words drop", S::In | S::Out, true},
        {"pulse", "Pulse", S::Loop}, {"float", "Float", S::Loop}, {"wiggle", "Wiggle", S::Loop}, {"jitter", "Jitter", S::Loop},
        {"heartbeat", "Heartbeat", S::Loop}, {"blink", "Blink", S::Loop}, {"rotate", "Rotate", S::Loop},
        {"letters_wave", "Letter wave", S::Loop, true}, {"letters_jump", "Letter jump", S::Loop, true},
    };
    return specs;
}

namespace {
double outBack(double t) { const double c = 1.70158, u = t - 1; return 1 + (c + 1) * u * u * u + c * u * u; }
double outBounce(double t)
{
    const double n = 7.5625, d = 2.75;
    if (t < 1 / d) return n * t * t;
    if (t < 2 / d) { t -= 1.5 / d; return n * t * t + 0.75; }
    if (t < 2.5 / d) { t -= 2.25 / d; return n * t * t + 0.9375; }
    t -= 2.625 / d;
    return n * t * t + 0.984375;
}

// State at progress k: 0 fully away, 1 at rest.
void apply(AnimState &s, const QString &type, double k)
{
    const double e = ease(Easing::EaseOut, k), fade = std::min(1.0, k * 2.5);
    if (type == "fade") { s.opacity *= k; }
    else if (type == "pop") { s.scale *= std::max(0.0, outBack(k)); s.opacity *= fade; }
    else if (type == "zoom_in") { s.scale *= 0.4 + 0.6 * e; s.opacity *= fade; }
    else if (type == "zoom_out") { s.scale *= 1.8 - 0.8 * e; s.opacity *= fade; }
    else if (type == "slide_up") { s.dy += (1 - e) * 0.6; s.opacity *= fade; }
    else if (type == "slide_down") { s.dy -= (1 - e) * 0.6; s.opacity *= fade; }
    else if (type == "slide_left") { s.dx += (1 - e) * 0.6; s.opacity *= fade; }
    else if (type == "slide_right") { s.dx -= (1 - e) * 0.6; s.opacity *= fade; }
    else if (type == "spin") { s.rotation -= (1 - e) * 180; s.scale *= 0.2 + 0.8 * e; s.opacity *= fade; }
    else if (type == "drop") { s.dy -= (1 - outBounce(k)) * 0.7; }
    else if (type == "swing") { s.rotation += std::sin(k * 12) * (1 - e) * 25; s.opacity *= fade; }
}
} // namespace

double animProgress(const Clip &c, Ticks local, bool in)
{
    const Animation &a = in ? c.animIn : c.animOut;
    if (a.type.isEmpty() || a.duration <= 0)
        return 1;
    // In and out share the clip when it is shorter than both together.
    const Ticks d = std::min(a.duration, (c.animIn.type.isEmpty() || c.animOut.type.isEmpty()) ? c.duration : c.duration / 2);
    return std::clamp(double(in ? local : c.duration - local) / double(std::max<Ticks>(d, 1)), 0.0, 1.0);
}

AnimState evalAnimation(const Clip &c, Ticks local)
{
    AnimState s;
    if (!c.animIn.type.isEmpty())
        apply(s, c.animIn.type, animProgress(c, local, true));
    if (!c.animOut.type.isEmpty())
        apply(s, c.animOut.type, animProgress(c, local, false));
    if (!c.animLoop.type.isEmpty()) {
        const QString &l = c.animLoop.type;
        const double t = toSeconds(local) / std::max(0.05, toSeconds(c.animLoop.duration)); // in periods
        const double w = std::sin(t * 2 * M_PI);
        if (l == "pulse") s.scale *= 1 + 0.06 * w;
        else if (l == "float") s.dy += 0.02 * w;
        else if (l == "wiggle") s.rotation += 5 * w;
        else if (l == "jitter") {
            const double f = std::floor(toSeconds(local) * 15);
            s.dx += 0.006 * std::sin(f * 12.9898);
            s.dy += 0.006 * std::sin(f * 78.233);
            s.rotation += 1.2 * std::sin(f * 37.719);
        } else if (l == "heartbeat") {
            const double x = t - std::floor(t);
            s.scale *= 1 + 0.12 * (std::exp(-std::pow((x - 0.1) * 14, 2)) + 0.7 * std::exp(-std::pow((x - 0.32) * 14, 2)));
        } else if (l == "blink") s.opacity *= 0.5 + 0.5 * std::cos(t * 2 * M_PI);
        else if (l == "rotate") s.rotation += 360 * (t - std::floor(t));
    }
    return s;
}

} // namespace cutora
