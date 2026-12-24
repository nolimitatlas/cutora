#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    float v = 1.0 - abs(PROGRESS * 2.0 - 1.0), f = floor(TIME * 24.0);
    float row = floor(uv.y * mix(10.0, 36.0, hash1(f))), h = hash2(vec2(row, f + SEED * 90.0));
    float s = (hash2(vec2(row, f + 5.0)) - 0.5) * step(0.45, h) * v * P(0) * 0.6, k = v * P(0) * 0.05;
    vec2 p = uv + vec2(s, 0.0);
    bool second = h < PROGRESS * 1.2 - 0.1;
    vec4 a = second ? to(p) : from(p);
    a.r = second ? to(p + vec2(k, 0.0)).r : from(p + vec2(k, 0.0)).r;
    a.b = second ? to(p - vec2(k, 0.0)).b : from(p - vec2(k, 0.0)).b;
    o = a;
}
