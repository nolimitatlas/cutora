#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    float b = fract(TIME * P(1) / 60.0) * 60.0 / P(1);
    vec4 c = texture(tex0, uv);
    o = c + (vec4(u.c[0].rgb * c.a, c.a) - c) * exp(-b * 9.0) * P(0);
}
