#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    float v = 1.0 - abs(PROGRESS * 2.0 - 1.0), n = mix(400.0, mix(60.0, 8.0, P(0)), sqrt(v));
    vec2 g = vec2(floor(n * ASPECT), floor(n)), p = v > 0.02 ? (floor(uv * g) + 0.5) / g : uv;
    o = mix(from(p), to(p), smoothstep(0.45, 0.55, PROGRESS));
}
