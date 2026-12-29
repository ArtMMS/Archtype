#version 450

// Engine shader for the 3D renderer's shadows: compiled into the library at
// build time. Draws meshes as seen from the light into the shadow map: only
// their depth, so there is no fragment shader.

// Per mesh: light projection * light view * model
layout(push_constant) uniform Caster {
    mat4 light_model_view_projection;
} caster;

// at_vertex3d: only the position is needed
layout(location = 0) in vec3 in_position;

void main() {
    gl_Position = caster.light_model_view_projection * vec4(in_position, 1.0);
}
