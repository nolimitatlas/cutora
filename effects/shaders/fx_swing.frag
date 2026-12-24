#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main() { o = texture(tex0, turn(uv, sin(TIME * P(1) * 2.0 * PI * 0.5) * P(0) * 0.35, 1.0 + P(0) * 0.3)); }
