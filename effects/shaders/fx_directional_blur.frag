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

void main() { float a = radians(P(1)); o = blurLine(tex0, uv, vec2(cos(a) / ASPECT, -sin(a)), P(0) * 0.2); }
