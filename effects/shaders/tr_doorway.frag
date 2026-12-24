#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    float k = io(PROGRESS), x = abs(uv.x - 0.5) * 2.0;
    vec2 p = vec2(uv.x + (uv.x < 0.5 ? k : -k) * 0.5, uv.y);
    o = x > k ? from(p) : to(turn(uv, 0.0, 0.6 + 0.4 * k)) * vec4(vec3(0.4 + 0.6 * k), 1.0);
}
