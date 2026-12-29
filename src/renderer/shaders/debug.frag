#version 450

// Engine shader for debug drawing. Colors are given in sRGB; the sRGB
// swapchain expects linear values and converts them back.

layout(location = 0) in vec4 in_color;

layout(location = 0) out vec4 out_color;

vec3 srgb_to_linear(vec3 c) {
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}

void main() {
    out_color = vec4(srgb_to_linear(in_color.rgb), in_color.a);
}
