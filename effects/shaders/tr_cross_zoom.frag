#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    float k = PROGRESS, b = pow(1.0 - abs(k * 2.0 - 1.0), 1.5) * P(0), m = smoothstep(0.35, 0.65, k), j = hash2(uv * u.res.xy);
    vec4 s = vec4(0.0);
    for (int i = 0; i < 20; ++i) {
        vec2 p = 0.5 + (uv - 0.5) * (1.0 - b * 0.8 * (float(i) + j) / 20.0);
        s += mix(from(p), to(p), m);
    }
    o = s / 20.0;
}
