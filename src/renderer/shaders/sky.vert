#version 450

// Engine shader for the 3D renderer's sky: compiled into the library at
// build time.
//
// One triangle that covers the whole screen (no vertex buffer: the corners
// come from gl_VertexIndex), at the far end of the depth range. With the
// depth test (less or equal), it only shows where no opaque mesh was drawn.

layout(location = 0) out vec2 out_ndc; // Screen position, -1 to 1

void main() {
    // (-1, -1), (3, -1), (-1, 3): the screen fits inside
    vec2 corner = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    vec2 ndc    = corner * 2.0 - 1.0;

    out_ndc     = ndc;
    gl_Position = vec4(ndc, 1.0, 1.0); // Depth 1: as far as possible
}