#version 440
#extension GL_GOOGLE_include_directive : enable
#include "fx.glsl"
void main() { vec4 c = texture(tex0, uv); o = vec4(mix(c.rgb, vec3(c.a) - c.rgb, P(0)), c.a); }
