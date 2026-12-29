/* The sky of the 3D renderer (see renderer3d_internal.h and sky.h) */

#include "renderer/renderer3d_internal.h"

#include <stdio.h>
#include <string.h>

/* SPIR-V of the sky shaders, compiled from src/renderer/shaders/ by CMake */
static const uint32_t k_sky_vertex_shader[] =
#include "embedded/sky.vert.inc"
;

static const uint32_t k_sky_fragment_shader[] =
#include "embedded/sky.frag.inc"
;

/* The sky, in push constants (128 bytes). Must match "push_constant Sky" */
/* in sky.frag. Colors are linear.                                        */
typedef struct at_sky_constants {
    float right[4];     /* Camera right,   w: tan(fov / 2) * aspect              */
    float up[4];        /* Camera up,      w: tan(fov / 2)                       */
    float forward[4];   /* Camera forward, w: type (1 gradient, 2 textures)      */
    float zenith[4];    /* rgb: zenith (gradient) or tint (textures), w: rotation */
    float horizon[4];   /* rgb, w: cos of the radius where the sun is fully lit  */
    float ground[4];    /* rgb                                                   */
    float to_sun[4];    /* xyz: toward the sun, w: cos of the sun's radius       */
    float sun_color[4]; /* rgb, w: glow                                          */
} at_sky_constants;

/* ------------------------------------------------------------------------ */
/* Creation and destruction                                                  */
/* ------------------------------------------------------------------------ */

/* No vertex buffer, depth tested (it is drawn at the far end, so it only */
/* shows where nothing was drawn) and not written                         */
bool at_r3d_create_sky(at_renderer3d *renderer3d) {
    at_renderer *renderer = renderer3d->renderer;

    at_shader *vertex_shader   = at_shader_create(renderer, k_sky_vertex_shader,
                                                  sizeof(k_sky_vertex_shader));
    at_shader *fragment_shader = at_shader_create(renderer, k_sky_fragment_shader,
                                                  sizeof(k_sky_fragment_shader));

    if (vertex_shader && fragment_shader) {
        at_pipeline_desc desc;
        memset(&desc, 0, sizeof(desc));
        desc.vertex_shader   = vertex_shader;
        desc.fragment_shader = fragment_shader;

        /* Set 0: the pass's uniform buffer, like the mesh pipelines (unused */
        /* by the sky); set 1: the six faces                                 */
        desc.bindings[0].set     = 0;
        desc.bindings[0].binding = 0;
        desc.bindings[0].type    = AT_BINDING_UNIFORM_BUFFER;
        for (uint32_t i = 0; i < AT_SKY_FACE_COUNT; ++i) {
            desc.bindings[1 + i].set     = 1;
            desc.bindings[1 + i].binding = i;
            desc.bindings[1 + i].type    = AT_BINDING_TEXTURE;
            desc.bindings[1 + i].stages  = AT_SHADER_STAGE_FRAGMENT;
        }
        desc.binding_count = 1 + AT_SKY_FACE_COUNT;

        desc.push_constant_size = sizeof(at_sky_constants);
        desc.cull_mode          = AT_CULL_NONE;
        desc.blend_mode         = AT_BLEND_NONE;
        desc.depth_test         = true;
        desc.depth_write        = false;

        renderer3d->sky_pipeline = at_pipeline_create(renderer, &desc);
    }

    /* The pipeline keeps what it needs */
    at_shader_destroy(renderer, vertex_shader);
    at_shader_destroy(renderer, fragment_shader);

    /* No sky until one is set: the clear color shows */
    renderer3d->sky      = at_sky_make_gradient();
    renderer3d->sky.type = AT_SKY_NONE;

    return renderer3d->sky_pipeline != NULL;
}

void at_r3d_destroy_sky(at_renderer3d *renderer3d) {
    at_pipeline_destroy(renderer3d->renderer, renderer3d->sky_pipeline);
    renderer3d->sky_pipeline = NULL;
}

/* ------------------------------------------------------------------------ */
/* Drawing                                                                   */
/* ------------------------------------------------------------------------ */

/* The sky's push constants for the pass's camera */
static void fill_sky(const at_renderer3d *renderer3d, float aspect, at_sky_constants *out) {
    const at_sky      *sky    = &renderer3d->sky;
    const at_camera3d *camera = &renderer3d->camera;

    float   tan_half = tanf(at_clampf(camera->fov_y, 0.01f, AT_PI - 0.01f) * 0.5f);
    at_vec3 right    = at_camera3d_right(camera);
    at_vec3 up       = at_camera3d_up(camera);
    at_vec3 forward  = at_camera3d_forward(camera);

    at_r3d_set4(out->right, right.x, right.y, right.z, tan_half * aspect);
    at_r3d_set4(out->up, up.x, up.y, up.z, tan_half);
    at_r3d_set4(out->forward, forward.x, forward.y, forward.z,
                sky->type == AT_SKY_TEXTURES ? 2.0f : 1.0f);

    at_color top = sky->type == AT_SKY_TEXTURES ? sky->tint : sky->zenith;
    at_r3d_linear_color(out->zenith, top, 1.0f, sky->rotation);
    at_r3d_linear_color(out->ground, sky->ground, 1.0f, 0.0f);

    /* The disk: fully bright inside 80% of its radius, fading to the edge. */
    /* No disk: cosines no direction can reach.                              */
    float size      = at_clampf(sky->sun_size, 0.0f, AT_PI * 0.5f);
    float cos_outer = size > 0.0f ? cosf(size) : 2.0f;
    float cos_inner = size > 0.0f ? cosf(size * 0.8f) : 3.0f;
    at_r3d_linear_color(out->horizon, sky->horizon, 1.0f, cos_inner);

    at_vec3 to_sun = at_vec3_scale(at_r3d_unit_direction(sky->sun_direction), -1.0f);
    at_r3d_set4(out->to_sun, to_sun.x, to_sun.y, to_sun.z, cos_outer);
    at_r3d_linear_color(out->sun_color, sky->sun_color, 1.0f, at_maxf(sky->sun_glow, 0.0f));
}

void at_r3d_draw_sky(at_renderer3d *renderer3d, float aspect) {
    at_renderer *renderer = renderer3d->renderer;

    at_renderer_bind_pipeline(renderer, renderer3d->sky_pipeline);
    for (uint32_t i = 0; i < AT_SKY_FACE_COUNT; ++i) {
        at_texture *face = renderer3d->sky.type == AT_SKY_TEXTURES && renderer3d->sky.faces[i]
                         ? renderer3d->sky.faces[i]
                         : renderer3d->white_texture;
        at_renderer_bind_texture_in_set(renderer, 1, i, face);
    }

    at_sky_constants constants;
    fill_sky(renderer3d, aspect, &constants);
    at_renderer_push_constants(renderer, &constants, sizeof(constants));
    at_renderer_draw(renderer, 3); /* One triangle covering the screen */
}

/* ------------------------------------------------------------------------ */
/* Settings                                                                  */
/* ------------------------------------------------------------------------ */

void at_renderer3d_set_sky(at_renderer3d *renderer3d, const at_sky *sky) {
    if (!renderer3d) {
        return;
    }
    if (!sky) {
        renderer3d->sky.type = AT_SKY_NONE;
        return;
    }

    renderer3d->sky = *sky;
    if (sky->type == AT_SKY_TEXTURES) {
        for (uint32_t i = 0; i < AT_SKY_FACE_COUNT; ++i) {
            if (!sky->faces[i]) {
                fprintf(stderr, "[archtype] Sky face %u is missing: it is drawn white\n",
                        (unsigned)i);
            }
        }
    }
}

at_sky at_renderer3d_get_sky(const at_renderer3d *renderer3d) {
    if (!renderer3d) {
        at_sky none = at_sky_make_gradient();
        none.type   = AT_SKY_NONE;
        return none;
    }
    return renderer3d->sky;
}
