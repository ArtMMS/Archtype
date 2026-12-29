/* Wireframe of the 3D renderer (see renderer3d.h): meshes drawn as their */
/* triangles' edges with polygonMode LINE, in one color, after the pass's */
/* other meshes.                                                          */

#include "renderer/renderer3d_internal.h"

#include <string.h>

/* SPIR-V of the wireframe shaders, compiled from src/renderer/shaders/ by CMake */
static const uint32_t k_wire_vertex_shader[] =
#include "embedded/wireframe.vert.inc"
;

static const uint32_t k_wire_fragment_shader[] =
#include "embedded/wireframe.frag.inc"
;

/* Must match "push_constant Wire" in the wireframe shaders */
typedef struct at_wire_constants {
    at_mat4 model;
    float   color[4]; /* sRGB, alpha */
} at_wire_constants;

/* ------------------------------------------------------------------------ */
/* Creation and destruction                                                  */
/* ------------------------------------------------------------------------ */

static at_pipeline *create_pipeline(at_renderer *renderer, at_shader *vertex_shader,
                                    at_shader *fragment_shader, bool double_sided) {
    at_pipeline_desc desc;
    memset(&desc, 0, sizeof(desc));
    desc.vertex_shader   = vertex_shader;
    desc.fragment_shader = fragment_shader;
    desc.vertex_layout   = at_mesh_vertex_layout();

    /* Set 0, binding 0: the pass's uniform buffer (its camera) */
    desc.bindings[0].set     = 0;
    desc.bindings[0].binding = 0;
    desc.bindings[0].type    = AT_BINDING_UNIFORM_BUFFER;
    desc.binding_count       = 1;

    desc.push_constant_size = sizeof(at_wire_constants);
    desc.wireframe          = true;
    desc.cull_mode          = double_sided ? AT_CULL_NONE : AT_CULL_BACK; /* Front edges */
    desc.blend_mode         = AT_BLEND_ALPHA;
    desc.depth_test         = true;
    desc.depth_write        = true;

    return at_pipeline_create(renderer, &desc);
}

bool at_r3d_create_wireframe(at_renderer3d *renderer3d) {
    at_renderer *renderer = renderer3d->renderer;

    renderer3d->wireframe_mode  = AT_WIREFRAME_OFF;
    renderer3d->wireframe_color = at_color_rgba(0.05f, 0.05f, 0.05f, 0.8f);

    if (!at_renderer_supports_wireframe(renderer)) {
        return true; /* Meshes are always filled */
    }

    at_shader *vertex_shader   = at_shader_create(renderer, k_wire_vertex_shader,
                                                  sizeof(k_wire_vertex_shader));
    at_shader *fragment_shader = at_shader_create(renderer, k_wire_fragment_shader,
                                                  sizeof(k_wire_fragment_shader));

    bool ok = vertex_shader && fragment_shader;
    for (uint32_t i = 0; ok && i < 2; ++i) {
        renderer3d->wire_pipelines[i] = create_pipeline(renderer, vertex_shader,
                                                        fragment_shader, i == 1);
        ok = renderer3d->wire_pipelines[i] != NULL;
    }

    at_shader_destroy(renderer, vertex_shader);
    at_shader_destroy(renderer, fragment_shader);
    return ok;
}

void at_r3d_destroy_wireframe(at_renderer3d *renderer3d) {
    for (uint32_t i = 0; i < 2; ++i) {
        at_pipeline_destroy(renderer3d->renderer, renderer3d->wire_pipelines[i]);
        renderer3d->wire_pipelines[i] = NULL;
    }
}

/* ------------------------------------------------------------------------ */
/* Drawing                                                                   */
/* ------------------------------------------------------------------------ */

bool at_r3d_wire_only(const at_renderer3d *renderer3d, const at_draw_item3d *item) {
    return renderer3d->wire_pipelines[0] &&
           (renderer3d->wireframe_mode == AT_WIREFRAME_ONLY || item->material.wireframe);
}

void at_r3d_draw_wireframe(at_renderer3d *renderer3d) {
    if (!renderer3d->wire_pipelines[0]) {
        return;
    }

    at_renderer *renderer = renderer3d->renderer;
    bool         overlay  = renderer3d->wireframe_mode == AT_WIREFRAME_OVERLAY;
    int          bound    = -1;

    for (uint32_t i = 0; i < renderer3d->item_count; ++i) {
        const at_draw_item3d *item      = &renderer3d->items[i];
        bool                  wire_only = at_r3d_wire_only(renderer3d, item);
        if (!wire_only && !overlay) {
            continue;
        }

        int variant = item->material.double_sided ? 1 : 0;
        if (variant != bound) {
            at_renderer_bind_pipeline(renderer, renderer3d->wire_pipelines[variant]);
            bound = variant;
        }

        at_color color = wire_only ? item->material.base_color : renderer3d->wireframe_color;

        at_wire_constants constants;
        constants.model    = item->model;
        constants.color[0] = color.r;
        constants.color[1] = color.g;
        constants.color[2] = color.b;
        constants.color[3] = color.a;
        at_renderer_push_constants(renderer, &constants, sizeof(constants));
        at_mesh_draw(renderer, item->mesh);

        renderer3d->stats.draw_calls++;
    }
}

/* ------------------------------------------------------------------------ */
/* Settings                                                                  */
/* ------------------------------------------------------------------------ */

void at_renderer3d_set_wireframe(at_renderer3d *renderer3d, at_wireframe_mode mode,
                                 at_color color) {
    if (!renderer3d) {
        return;
    }
    renderer3d->wireframe_mode  = mode;
    renderer3d->wireframe_color = color;
}

at_wireframe_mode at_renderer3d_get_wireframe(const at_renderer3d *renderer3d) {
    return renderer3d ? renderer3d->wireframe_mode : AT_WIREFRAME_OFF;
}
