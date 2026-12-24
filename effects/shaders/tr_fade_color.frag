#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    vec4 k = vec4(u.c[0].rgb, 1.0);
    o = PROGRESS < 0.5 ? mix(from(uv), k, smoothstep(0.0, 0.45, PROGRESS)) : mix(k, to(uv), smoothstep(0.55, 1.0, PROGRESS));
}
