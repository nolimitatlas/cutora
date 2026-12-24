#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    float r = (1.0 - abs(PROGRESS * 2.0 - 1.0)) * P(0) * 0.12, m = smoothstep(0.3, 0.7, PROGRESS), j = hash2(uv * u.res.xy) * 6.2831;
    vec4 s = vec4(0.0);
    for (int i = 0; i < 40; ++i) {
        float a = float(i) * 2.39996 + j, d = sqrt((float(i) + 0.5) / 40.0) * r;
        vec2 p = uv + vec2(cos(a) / ASPECT, sin(a)) * d;
        s += mix(from(p), to(p), m);
    }
    o = s / 40.0;
}
