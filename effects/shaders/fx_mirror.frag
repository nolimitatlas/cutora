#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    int m = int(P(0) + 0.5);
    vec2 p = uv;
    if (m != 1) p.x = 0.5 - abs(p.x - 0.5);
    if (m != 0) p.y = 0.5 - abs(p.y - 0.5);
    o = texture(tex0, p);
}
