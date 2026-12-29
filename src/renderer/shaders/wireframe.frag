#version 450

// Engine shader for the 3D renderer's wireframe. The color is sRGB; the
// sRGB swapchain expects linear values.

layout(push_constant) uniform Wire {
    mat4 model;
    vec4 color;
} wire;

layout(location = 0) out vec4 out_color;

vec3 srgb_to_linear(vec3 c) {
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}

void main() {
    out_color = vec4(srgb_to_linear(wire.color.rgb), wire.color.a);
}
