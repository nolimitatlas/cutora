#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    vec4 c = texture(tex0, uv);
    float l = smoothstep(0.05, 0.95, luma(c.rgb) / max(c.a, 1e-4));
    o = vec4(mix(c.rgb, mix(u.c[0].rgb, u.c[1].rgb, l) * c.a, P(0)), c.a);
}
