#version 440
layout(location = 0) out vec2 uv;
layout(std140, binding = 0) uniform U { vec4 res; vec4 t; vec4 p[30]; } u;
void main()
{
    // One triangle that covers the target. t.w is +1 or -1 so that row 0 of the
    // target is always the top of the picture, whatever the graphics API.
    vec2 q = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    gl_Position = vec4(q * 2.0 - 1.0, 0.0, 1.0);
    uv = vec2(q.x, u.t.w > 0.0 ? 1.0 - q.y : q.y);
}
