#version 450

// Engine shader for the 3D renderer's sky: compiled into the library at
// build time.

#define SKY_GRADIENT 1.0
#define SKY_TEXTURES 2.0

// Set 1: the six faces, +X, -X, +Y, -Y, +Z, -Z (white when not used)
layout(set = 1, binding = 0) uniform sampler2D face_px;
layout(set = 1, binding = 1) uniform sampler2D face_nx;
layout(set = 1, binding = 2) uniform sampler2D face_py;
layout(set = 1, binding = 3) uniform sampler2D face_ny;
layout(set = 1, binding = 4) uniform sampler2D face_pz;
layout(set = 1, binding = 5) uniform sampler2D face_nz;

// Must match at_sky_constants in renderer3d.c. Colors are linear.
layout(push_constant) uniform Sky {
    vec4 right;     // Camera right,   w: tan(fov / 2) * aspect
    vec4 up;        // Camera up,      w: tan(fov / 2)
    vec4 forward;   // Camera forward, w: type (1 gradient, 2 textures)
    vec4 zenith;    // rgb: zenith color (gradient) or tint (textures), w: rotation
    vec4 horizon;   // rgb, w: cos of the sun's radius where the disk is fully bright
    vec4 ground;    // rgb
    vec4 to_sun;    // xyz: toward the sun (unit), w: cos of the sun's radius
    vec4 sun_color; // rgb, w: glow
} sky;

layout(location = 0) in vec2 in_ndc;

layout(location = 0) out vec4 out_color;

vec3 gradient(vec3 direction) {
    float height = direction.y;

    // Above the horizon: pale near it, deep at the top. Below: the ground,
    // blending in just under the horizon.
    vec3 color = height >= 0.0
               ? mix(sky.horizon.rgb, sky.zenith.rgb, pow(height, 0.5))
               : mix(sky.horizon.rgb, sky.ground.rgb, clamp(-height * 6.0, 0.0, 1.0));

    // The sun: a disk with a soft edge, and a halo that fades around it
    float facing = max(dot(direction, sky.to_sun.xyz), 0.0);
    float disk   = smoothstep(sky.to_sun.w, sky.horizon.w, facing);
    float glow   = sky.sun_color.w * (pow(facing, 256.0) + 0.15 * pow(facing, 12.0));
    return color + sky.sun_color.rgb * (disk + glow);
}

// The face a direction points at, and where on it (as in Vulkan cubemaps)
vec3 faces(vec3 d) {
    vec3 a = abs(d);
    vec2 uv;

    // Read with an explicit level, outside the derivatives' reach: faces
    // have no mipmaps, and neighboring pixels may read different faces
    if (a.x >= a.y && a.x >= a.z) {
        if (d.x > 0.0) {
            uv = vec2(-d.z, -d.y) / a.x * 0.5 + 0.5;
            return textureLod(face_px, uv, 0.0).rgb;
        }
        uv = vec2(d.z, -d.y) / a.x * 0.5 + 0.5;
        return textureLod(face_nx, uv, 0.0).rgb;
    }
    if (a.y >= a.z) {
        if (d.y > 0.0) {
            uv = vec2(d.x, d.z) / a.y * 0.5 + 0.5;
            return textureLod(face_py, uv, 0.0).rgb;
        }
        uv = vec2(d.x, -d.z) / a.y * 0.5 + 0.5;
        return textureLod(face_ny, uv, 0.0).rgb;
    }
    if (d.z > 0.0) {
        uv = vec2(d.x, -d.y) / a.z * 0.5 + 0.5;
        return textureLod(face_pz, uv, 0.0).rgb;
    }
    uv = vec2(-d.x, -d.y) / a.z * 0.5 + 0.5;
    return textureLod(face_nz, uv, 0.0).rgb;
}

void main() {
    // The direction this pixel looks at (screen y grows downward)
    vec3 direction = normalize(sky.forward.xyz
                             + sky.right.xyz * (in_ndc.x * sky.right.w)
                             - sky.up.xyz * (in_ndc.y * sky.up.w));

    // The sky turns the other way of its rotation, so it looks turned
    float c = cos(sky.zenith.w);
    float s = sin(sky.zenith.w);
    direction = vec3(c * direction.x - s * direction.z, direction.y,
                     s * direction.x + c * direction.z);

    vec3 color = sky.forward.w > 1.5 ? faces(direction) * sky.zenith.rgb : gradient(direction);
    out_color  = vec4(color, 1.0);
}