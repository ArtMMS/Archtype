#version 450

// Engine shader: one triangle that covers the whole image being drawn, with
// texture coordinates from (0, 0) at the top-left to (1, 1) at the
// bottom-right of the image. No vertex buffer: draw 3 vertices.

layout(location = 0) out vec2 out_uv;

void main() {
    // Vertices 0, 1, 2 -> uv (0, 0), (2, 0), (0, 2): a triangle twice the
    // size of the image, so the image is exactly its covered half
    vec2 uv     = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    out_uv      = uv;
    gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0); // Vulkan: -1 is the top
}
