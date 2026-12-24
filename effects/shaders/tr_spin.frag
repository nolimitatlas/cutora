#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    float k = io(PROGRESS), v = 1.0 - abs(PROGRESS * 2.0 - 1.0);
    vec4 s = vec4(0.0);
    for (int i = 0; i < 16; ++i) {
        float a = P(0) * 2.0 * PI, j = (float(i) / 15.0 - 0.5) * v * v * P(1) * 0.8;
        s += PROGRESS < 0.5 ? from(turn(uv, a * k + j, 1.0 + v * 0.5)) : to(turn(uv, a * (k - 1.0) + j, 1.0 + v * 0.5));
    }
    o = s / 16.0;
}
