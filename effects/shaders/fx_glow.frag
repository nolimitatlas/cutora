#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 blurLine(sampler2D s, vec2 p, vec2 d, float r)
{
    // r: radius in picture heights; samples are spread so wide blurs stay smooth
    vec4 sum = vec4(0.0);
    float w = 0.0;
    for (int i = -12; i <= 12; ++i) {
        float x = float(i) / 12.0, g = exp(-4.5 * x * x);
        sum += texture(s, p + d * x * r) * g;
        w += g;
    }
    return sum / w;
}

void main()
{
    if (PASS == 0) {
        vec4 c = texture(tex0, uv);
        o = vec4(c.rgb * smoothstep(P(1), P(1) + 0.25, luma(c.rgb)), c.a);
    } else if (PASS < 3) {
        o = blurLine(tex0, uv, PASS == 1 ? vec2(1.0 / ASPECT, 0.0) : vec2(0.0, 1.0), 0.02 + P(2) * 0.2);
    } else {
        vec4 c = texture(tex1, uv);
        vec3 g = texture(tex0, uv).rgb * P(0) * 1.4;
        o = vec4(min(c.rgb + g * u.c[0].rgb * (c.a - c.rgb * 0.5), vec3(c.a)), c.a);
    }
}
