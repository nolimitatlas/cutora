#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main()
{
    float t = TIME, line = floor(uv.y * 260.0);
    float wob = (noise(vec2(line * 0.06, t * 3.0)) - 0.5) * 0.008 + (noise(vec2(line, t * 40.0)) - 0.5) * 0.0025;
    float band = smoothstep(0.03, 0.0, abs(uv.y - fract(t * 0.13 + SEED)));
    float head = smoothstep(0.965, 1.0, uv.y);
    vec2 p = uv + vec2((wob + band * 0.02 * (hash2(vec2(line, floor(t * 30.0))) - 0.3) + head * 0.06 * noise(vec2(line * 0.5, t * 20.0))) * P(0), 0.0);
    vec4 c = texture(tex0, p);
    vec3 b = vec3(0.0);
    for (int i = 0; i < 8; ++i)
        b += texture(tex0, p - vec2(float(i) * 0.0022 * P(2) / ASPECT * 2.0, 0.0)).rgb;
    b /= 8.0;
    float y = luma(c.rgb) * 0.7 + 0.3 * luma(texture(tex0, p + vec2(0.0015, 0.0)).rgb);
    vec3 v = vec3(y) + (b - luma(b)) * 1.15;
    v *= 1.0 - 0.10 * step(0.5, fract(uv.y * 240.0));
    v += (hash2(vec2(uv.x * 320.0, line) + floor(t * 30.0) * 17.0) - 0.5) * P(1) * 0.3;
    v += band * step(0.75, hash2(vec2(floor(uv.x * 90.0), line) + floor(t * 30.0))) * P(1) * 0.7;
    v = v * vec3(1.02, 0.98, 0.94) + vec3(0.03, 0.02, 0.05);
    o = vec4(mix(c.rgb, clamp(v, 0.0, 1.0) * c.a, P(0)), c.a);
}
