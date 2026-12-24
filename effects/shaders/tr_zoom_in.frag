#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    float k = PROGRESS;
    vec4 s = vec4(0.0);
    for (int i = 0; i < 16; ++i) {
        float j = float(i) / 16.0 * 0.12 * P(0) * (1.0 - abs(k * 2.0 - 1.0));
        s += k < 0.5 ? from(turn(uv, 0.0, 1.0 + pow(k * 2.0, 3.0) * 3.0 * P(0) + j * 6.0))
                     : to(turn(uv, 0.0, 1.0 - pow(2.0 - k * 2.0, 3.0) * 0.6 * P(0) + j * 2.0));
    }
    o = s / 16.0;
}
