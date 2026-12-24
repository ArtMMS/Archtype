#version 450

// Engine shader for the 3D renderer: compiled into the library at build time.

// Set 0: shared by every mesh of a pass. The vertex shader only reads the
// camera at the start of the block; the lights after it are declared in
// renderer3d.frag.
layout(set = 0, binding = 0) uniform Frame {
    mat4 view_projection;
} frame;

// Per mesh: its matrix and its material's parameters
layout(push_constant) uniform Object {
    mat4 model;
    vec4 base_color;   // sRGB rgb, alpha
    vec4 emissive;     // sRGB rgb, w = strength
    vec4 params;       // x = specular, y = shininess, z = alpha cutoff,
                       // w = normal map strength (0 = none), -1 = unlit
    vec4 uv_transform; // xy = scale, zw = offset
} object;

// at_vertex3d (see at_mesh_vertex_layout)
layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_uv;
layout(location = 3) in vec4 in_tangent; // xyz: +u along the surface, w: 1 or -1

layout(location = 0) out vec3 out_world_position;
layout(location = 1) out vec3 out_normal;
layout(location = 2) out vec2 out_uv;
layout(location = 3) out vec4 out_tangent;

void main() {
    vec4 world = object.model * vec4(in_position, 1.0);
    mat3 model = mat3(object.model);

    // Normals turn with the inverse transpose of the model, so they stay
    // perpendicular to the surface when it is scaled more on one axis
    mat3 normal_matrix = transpose(inverse(model));

    // Tangents lie along the surface: they turn with the model itself. A
    // mirrored model (a negative scale) flips which way the bitangent goes.
    float mirrored = determinant(model) < 0.0 ? -1.0 : 1.0;

    out_world_position = world.xyz;
    out_normal         = normal_matrix * in_normal;
    out_uv             = in_uv * object.uv_transform.xy + object.uv_transform.zw;
    out_tangent        = vec4(model * in_tangent.xyz, in_tangent.w * mirrored);
    gl_Position        = frame.view_projection * world;
}