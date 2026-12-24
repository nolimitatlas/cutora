#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    float v = 1.0 - abs(PROGRESS * 2.0 - 1.0), n = fbm(uv * vec2(ASPECT, 1.0) * 1.8 + vec2(TIME * 0.9, SEED * 9.0));
    float b = smoothstep(1.6 - v * 1.6, 1.95 - v * 1.6, n + 0.35 + 0.25 * uv.x);
    vec4 c = mix(from(uv), to(uv), smoothstep(0.42, 0.58, PROGRESS));
    vec3 h = mix(vec3(0.9, 0.18, 0.02), vec3(1.0, 0.85, 0.45), b);
    o = vec4(mix(c.rgb, h * c.a, clamp(b * 1.3, 0.0, 1.0) * P(0)), c.a);
}
