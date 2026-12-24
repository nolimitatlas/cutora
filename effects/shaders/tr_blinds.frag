#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    float a = radians(P(1));
    float x = dot((uv - 0.5) * vec2(ASPECT, 1.0), vec2(cos(a), -sin(a))) + 2.0;
    o = mix(from(uv), to(uv), step(fract(x * P(0) * 0.6), PROGRESS));
}
