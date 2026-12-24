#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    float b = fract(TIME * P(1) / 60.0) * 60.0 / P(1), k = exp(-b * 7.0) * P(0);
    vec2 j = (vec2(noise(vec2(TIME * 40.0, 3.0)), noise(vec2(TIME * 40.0, 9.0))) - 0.5) * k * 0.12;
    vec2 p = turn(uv, (noise(vec2(TIME * 30.0, 5.0)) - 0.5) * k * 0.15, 1.0 + k * 0.35) + j;
    vec2 d = (uv - 0.5) * k * 0.05;
    vec4 c = texture(tex0, p);
    c.r = texture(tex0, p + d).r;
    c.b = texture(tex0, p - d).b;
    o = lit(c, vec3(k * k * 0.8));
}
