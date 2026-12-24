#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    vec2 c = vec2(P(1), P(2)), k = vec2(ASPECT, 1.0);
    float m = length(max(c, 1.0 - c) * k), s = 0.003 + P(0) * 0.4;
    float r = io(PROGRESS) * (m + 2.0 * s) - s;
    o = mix(to(uv), from(uv), smoothstep(r - s, r + s, length((uv - c) * k)));
}
