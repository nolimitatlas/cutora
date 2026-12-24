#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    float n = fbm(uv * vec2(ASPECT, 1.0) * mix(14.0, 2.0, P(0)) + SEED * 9.0) / 0.9375;
    float s = 0.02 + P(1) * 0.4, k = PROGRESS * (1.0 + 2.0 * s) - s;
    o = mix(from(uv), to(uv), 1.0 - smoothstep(k - s, k + s, n));
}
