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
    if (PASS < 2) {
        o = blurLine(tex0, uv, PASS == 0 ? vec2(1.0 / ASPECT, 0.0) : vec2(0.0, 1.0), 0.06);
    } else {
        vec4 c = texture(tex1, uv), b = texture(tex0, uv);
        vec3 s = c.a - (c.a - c.rgb) * (1.0 - b.rgb * 0.9);
        o = vec4(mix(c.rgb, mix(s, b.rgb, 0.25), P(0)), c.a);
    }
}
