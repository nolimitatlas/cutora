#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    float f = floor(TIME * P(1) * 15.0), on = step(1.0 - P(0), noise(vec2(TIME * P(1) * 2.0, SEED * 20.0)) * 1.1);
    float roll = on * fract(f * 0.37) * step(0.6, hash1(f)) * 0.5;
    vec4 c = texture(tex0, vec2(uv.x + (noise(vec2(uv.y * 30.0, f)) - 0.5) * 0.1 * on, fract(uv.y + roll)));
    float n = hash2(uv * u.res.xy * 0.5 + f * 13.0);
    o = vec4(mix(c.rgb, vec3(n) * c.a, on * P(0) * 0.7), c.a);
}
