#version 450
// A triangle covering the whole target (vertex 0..2), with texture coordinates 0..1
// over the visible part. The GPU renderer's step 1: the finished picture, drawn.
layout(location = 0) out vec2 v_uv;

void main()
{
    vec2 p = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    v_uv = vec2(p.x, 1.0 - p.y); // SDL_GPU: clip-space y is up, texture v is down
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
