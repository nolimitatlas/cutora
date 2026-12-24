#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    vec2 q = (uv - 0.5) * vec2(ASPECT, 1.0);
    float a = atan(q.x, -q.y) / (2.0 * PI);
    a = a < 0.0 ? a + 1.0 : a;
    float s = 0.002 + P(0) * 0.2, k = PROGRESS * (1.0 + 2.0 * s) - s;
    o = mix(to(uv), from(uv), smoothstep(k - s, k + s, a));
}
