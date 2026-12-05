#version 450
// The GE's pixel stage on the GPU, step 2: the primitive's colour. Blending, the depth
// test and the write masks are pipeline state.
layout(location = 0) in vec4 v_color;
layout(location = 0) out vec4 o_color;

void main()
{
    o_color = v_color;
}
