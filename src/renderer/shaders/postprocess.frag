#version 450

// Engine shader for at_postprocess: draws a texture over the whole image,
// with color effects. Must match at_post_constants in postprocess.c.

layout(set = 0, binding = 0) uniform sampler2D source;

layout(push_constant) uniform Post {
    vec4 tint;    // rgb: multiplies the color (display values), w unused
    vec4 fade;    // rgb: color to fade to (display values), a: how much
    vec4 params;  // x: exposure, y: contrast, z: saturation, w: vignette
    vec4 params2; // x: pixel size (in source pixels), y: color fringe
                  // (pixels at the edges), zw unused
} post;

layout(location = 0) in vec2 in_uv;

layout(location = 0) out vec4 out_color;

// The texture holds linear colors (sRGB textures are read as linear). The
// adjustments work on values as they look on screen, close to sRGB.
vec3 to_display(vec3 c) { return pow(max(c, vec3(0.0)), vec3(1.0 / 2.2)); }
vec3 to_linear(vec3 c)  { return pow(max(c, vec3(0.0)), vec3(2.2)); }

void main() {
    vec2 size = vec2(textureSize(source, 0));
    vec2 uv   = in_uv;

    // Pixelate: every block of pixels takes the color of its center
    if (post.params2.x > 1.0) {
        vec2 cell = post.params2.x / size;
        uv = (floor(uv / cell) + 0.5) * cell;
    }

    // Color fringe: red and blue pulled apart toward the edges, like a
    // cheap lens (chromatic aberration)
    vec3 color;
    if (post.params2.y > 0.0) {
        vec2 offset = (uv - 0.5) * 2.0 * post.params2.y / size;
        color.r = textureLod(source, uv + offset, 0.0).r;
        color.g = textureLod(source, uv, 0.0).g;
        color.b = textureLod(source, uv - offset, 0.0).b;
    } else {
        color = textureLod(source, uv, 0.0).rgb;
    }

    // Exposure in linear light, the rest as seen on screen
    color *= post.params.x;
    vec3 shown = to_display(color);

    shown = (shown - 0.5) * post.params.y + 0.5;                  // Contrast
    float gray = dot(shown, vec3(0.2126, 0.7152, 0.0722));
    shown = mix(vec3(gray), shown, post.params.z);                // Saturation
    shown *= post.tint.rgb;                                       // Tint

    // Vignette: darker toward the corners (0 at the center)
    float edge = smoothstep(0.35, 1.0, length(in_uv - 0.5) * 1.41421);
    shown *= 1.0 - edge * post.params.w;

    shown = mix(shown, post.fade.rgb, post.fade.a);               // Fade

    out_color = vec4(to_linear(clamp(shown, 0.0, 1.0)), 1.0);
}
