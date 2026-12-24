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
    float x = dot(uv - 0.5, d) / (abs(d.x) + abs(d.y)) + 0.5, k = PROGRESS * 1.6 - 0.3;
    vec4 c = mix(to(uv), from(uv), smoothstep(k - 0.05, k + 0.05, x));
    o = lit(c, u.c[0].rgb * exp(-pow((x - k) * 9.0, 2.0)) * 1.4);
}
