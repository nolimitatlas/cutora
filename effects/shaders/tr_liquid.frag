#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    vec2 q = uv * vec2(ASPECT, 1.0) * 3.0 + SEED * 7.0;
    vec2 n = vec2(fbm(q), fbm(q + 11.0)) - 0.47;
    float k = io(PROGRESS);
    o = mix(from(uv + n * k * P(0) * 0.9), to(uv - n * (1.0 - k) * P(0) * 0.9), smoothstep(0.2, 0.8, PROGRESS));
}
