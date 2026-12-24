#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec3 at(float t)
{
    vec2 q = vec2(noise(vec2(t * 9.0, SEED * 50.0)), noise(vec2(t * 9.0, SEED * 50.0 + 40.0))) - 0.5;
    return vec3(q * P(0) * 0.16, (noise(vec2(t * 7.0, SEED * 50.0 + 80.0)) - 0.5) * P(0) * P(2) * 0.35);
}
void main()
{
    vec4 s = vec4(0.0);
    float t = TIME * P(1);
    for (int i = 0; i < 8; ++i) {
        vec3 k = at(t - P(3) * 0.05 * float(i) / 8.0);
        s += texture(tex0, turn(uv, k.z, 1.0 + P(0) * 0.12) + k.xy * vec2(1.0 / ASPECT, 1.0));
    }
    o = s / 8.0;
}
