#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    if (PASS == 0) {
        vec4 c = texture(tex0, uv);
        o = vec4(c.rgb * smoothstep(P(1), P(1) + 0.2, luma(c.rgb)), c.a);
    } else if (PASS == 1) {
        vec4 s = vec4(0.0);
        for (int i = -16; i <= 16; ++i)
            s += texture(tex0, uv + vec2(float(i) / 16.0 * 0.25, 0.0)) * exp(-abs(float(i)) / 6.0);
        o = s / 11.3;
    } else {
        o = lit(texture(tex1, uv), luma(texture(tex0, uv).rgb) * u.c[0].rgb * P(0) * 1.4);
    }
}
