#version 450

// Engine shader for debug drawing: lines in the world, 1 pixel wide.

layout(push_constant) uniform Debug {
    mat4 view_projection;
} debug_constants;

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec4 in_color; // sRGB, 0 to 1

layout(location = 0) out vec4 out_color;

void main() {
    out_color   = in_color;
    gl_Position = debug_constants.view_projection * vec4(in_position, 1.0);
}
