#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    vec2 n = vec2(floor(P(0) * ASPECT + 0.5), floor(P(0)));
    vec2 g = floor(uv * n), f = abs(fract(uv * n) - 0.5) * 2.0;
    float d = hash2(g + SEED * 50.0) * 0.6, k = clamp((PROGRESS - d) / 0.4, 0.0, 1.0);
    o = mix(from(uv), to(uv), step(max(f.x, f.y), k) * step(1e-4, k));
}
