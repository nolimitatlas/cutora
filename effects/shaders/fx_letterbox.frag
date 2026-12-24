#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec4 c = texture(tex0, uv);
    float h = max(0.5 - 0.5 * ASPECT / P(0), 0.0), w = max(0.5 - 0.5 * P(0) / ASPECT, 0.0) * step(h, 0.0);
    float k = P(1) > 0.0 ? smoothstep(0.0, P(1), TIME) : 1.0;
    float m = step(h * k, uv.y) * step(uv.y, 1.0 - h * k);
    o = mix(vec4(u.c[0].rgb, 1.0), c, m);
}
