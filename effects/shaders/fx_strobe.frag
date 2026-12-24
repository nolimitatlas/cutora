#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main() { vec4 c = texture(tex0, uv); o = vec4(c.rgb * (1.0 - P(0) * step(0.5, fract(TIME * P(1)))), c.a); }
