#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    float a = radians(P(0)), k = io(PROGRESS), v = 1.0 - abs(PROGRESS * 2.0 - 1.0);
    vec2 d = vec2(cos(a), -sin(a));
    d /= max(abs(d.x), abs(d.y));
    vec4 s = vec4(0.0);
    for (int i = 0; i < 24; ++i) {
        vec2 q = d * (k + (float(i) / 23.0 - 0.5) * v * v * P(1) * 0.6);
        vec2 p = uv - q, r = p + d;
        s += all(greaterThanEqual(r, vec2(0.0))) && all(lessThanEqual(r, vec2(1.0))) ? to(r) : from(p);
    }
    o = s / 24.0;
}
