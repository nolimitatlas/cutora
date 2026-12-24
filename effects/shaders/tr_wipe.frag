#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    float a = radians(P(0));
    vec2 d = vec2(cos(a), -sin(a));
    float x = dot(uv - 0.5, d) / (abs(d.x) + abs(d.y)) + 0.5, s = 0.002 + P(1) * 0.3;
    float k = PROGRESS * (1.0 + 2.0 * s) - s;
    o = mix(to(uv), from(uv), smoothstep(k - s, k + s, x));
}
