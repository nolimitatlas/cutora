#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
vec4 from(vec2 p) { return texture(tex0, p); }
vec4 to(vec2 p) { return texture(tex1, p); }
float io(float x) { return x < 0.5 ? 4.0 * x * x * x : 1.0 - pow(-2.0 * x + 2.0, 3.0) / 2.0; }

void main()
{
    float a = radians(P(0));
    vec2 d = vec2(cos(a), -sin(a));
    d /= max(abs(d.x), abs(d.y));
    vec2 p = uv + d * (1.0 - io(PROGRESS));
    bool in1 = all(greaterThanEqual(p, vec2(0.0))) && all(lessThanEqual(p, vec2(1.0)));
    o = in1 ? to(p) : from(uv) * vec4(vec3(1.0 - 0.3 * PROGRESS), 1.0);
}
