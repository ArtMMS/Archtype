#version 450

// Engine shader for the 3D renderer's wireframe: meshes drawn as their
// triangles' edges.

// Set 0: the pass's uniform buffer; only the camera at its start is read
layout(set = 0, binding = 0) uniform Frame {
    mat4 view_projection;
} frame;

layout(push_constant) uniform Wire {
    mat4 model;
    vec4 color; // sRGB, alpha
} wire;

layout(location = 0) in vec3 in_position;

void main() {
    vec4 position = frame.view_projection * (wire.model * vec4(in_position, 1.0));

    // A little closer to the camera, so the edges win over the filled
    // surface they lie on (with AT_WIREFRAME_OVERLAY)
    position.z -= 0.0002 * position.w;
    gl_Position = position;
}
