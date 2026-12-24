#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    float v = 1.0 - abs(PROGRESS * 2.0 - 1.0);
    vec4 s = vec4(0.0);
    for (int i = 0; i < 8; ++i) {
        float t = TIME - float(i) * 0.004;
        vec2 q = (vec2(noise(vec2(t * 22.0, 1.0)), noise(vec2(t * 22.0, 7.0))) - 0.5) * v * P(0) * 0.35;
        vec2 p = turn(uv, (noise(vec2(t * 18.0, 3.0)) - 0.5) * v * P(0) * 0.5, 1.0 + v * P(0) * 0.35) + q;
        s += PROGRESS < 0.5 ? from(p) : to(p);
    }
    o = s / 8.0;
}
