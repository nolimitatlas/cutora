#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    float v = 1.0 - abs(PROGRESS * 2.0 - 1.0), r = length((uv - 0.5) * vec2(ASPECT, 1.0)), k = max(1.0 - r, 0.0);
    vec2 p = turn(uv, P(0) * 14.0 * k * k * v * v, 1.0);
    o = mix(from(p), to(p), smoothstep(0.35, 0.65, PROGRESS));
}
