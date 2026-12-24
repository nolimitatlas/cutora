#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec2 q = (uv - 0.5) * vec2(ASPECT, 1.0);
    float n = floor(P(0)), s = 2.0 * PI / n, a = atan(q.y, q.x) + TIME * P(1) * 0.3;
    a = abs(mod(a, s) - s * 0.5) - TIME * P(1) * 0.1;
    o = texture(tex0, vec2(cos(a), sin(a)) * length(q) / vec2(ASPECT, 1.0) + 0.5);
}
