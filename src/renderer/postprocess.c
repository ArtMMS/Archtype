/* Post-processing (see postprocess.h). Built only on the public renderer */
/* API: a pipeline with no vertex buffer that draws one triangle covering */
/* the image, sampling the source texture with color effects.             */

#include "archtype/renderer/postprocess.h"
#include "archtype/math/scalar.h"
#include "archtype/renderer/pipeline.h"
#include "archtype/renderer/shader.h"
#include "archtype/renderer/texture.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* SPIR-V of the shaders, compiled from src/renderer/shaders/ by CMake */
static const uint32_t k_vertex_shader[] =
#include "embedded/fullscreen.vert.inc"
;

static const uint32_t k_fragment_shader[] =
#include "embedded/postprocess.frag.inc"
;

/* Must match "push_constant Post" in postprocess.frag */
typedef struct at_post_constants {
    float tint[4];
    float fade[4];
    float params[4];  /* exposure, contrast, saturation, vignette */
    float params2[4]; /* pixel size, fringe                       */
} at_post_constants;

struct at_postprocess {
    at_renderer *renderer;
    at_pipeline *pipeline;
};

at_postprocess *at_postprocess_create(at_renderer *renderer) {
    if (!renderer) {
        return NULL;
    }

    at_postprocess *postprocess = (at_postprocess *)calloc(1, sizeof(*postprocess));
    if (!postprocess) {
        fprintf(stderr, "[archtype] Failed to allocate the post-processing\n");
        return NULL;
    }
    postprocess->renderer = renderer;

    at_shader *vertex_shader   = at_shader_create(renderer, k_vertex_shader,
                                                  sizeof(k_vertex_shader));
    at_shader *fragment_shader = at_shader_create(renderer, k_fragment_shader,
                                                  sizeof(k_fragment_shader));

    if (vertex_shader && fragment_shader) {
        at_pipeline_desc desc;
        memset(&desc, 0, sizeof(desc));
        desc.vertex_shader   = vertex_shader;
        desc.fragment_shader = fragment_shader;

        /* Set 0, binding 0: the source texture. No vertex buffer. */
        desc.bindings[0].set     = 0;
        desc.bindings[0].binding = 0;
        desc.bindings[0].type    = AT_BINDING_TEXTURE;
        desc.bindings[0].stages  = AT_SHADER_STAGE_FRAGMENT;
        desc.binding_count       = 1;

        desc.push_constant_size = sizeof(at_post_constants);
        desc.cull_mode          = AT_CULL_NONE;
        desc.blend_mode         = AT_BLEND_NONE; /* Replaces what is under it */
        desc.depth_test         = false;
        desc.depth_write        = false;

        postprocess->pipeline = at_pipeline_create(renderer, &desc);
    }

    /* The pipeline keeps what it needs */
    at_shader_destroy(renderer, vertex_shader);
    at_shader_destroy(renderer, fragment_shader);

    if (!postprocess->pipeline) {
        at_postprocess_destroy(postprocess);
        return NULL;
    }
    return postprocess;
}

void at_postprocess_destroy(at_postprocess *postprocess) {
    if (!postprocess) {
        return;
    }
    at_pipeline_destroy(postprocess->renderer, postprocess->pipeline);
    free(postprocess);
}

static void set4(float out[4], float x, float y, float z, float w) {
    out[0] = x;
    out[1] = y;
    out[2] = z;
    out[3] = w;
}

void at_postprocess_draw(at_postprocess *postprocess, at_texture *source,
                         const at_post_settings *settings) {
    if (!postprocess || !source) {
        return;
    }

    at_post_settings none = at_post_settings_make();
    if (!settings) {
        settings = &none;
    }

    at_post_constants constants;
    set4(constants.tint, settings->tint.r, settings->tint.g, settings->tint.b, 1.0f);
    set4(constants.fade, settings->fade_color.r, settings->fade_color.g,
         settings->fade_color.b, at_clampf(settings->fade, 0.0f, 1.0f));
    set4(constants.params, at_maxf(settings->exposure, 0.0f), at_maxf(settings->contrast, 0.0f),
         at_maxf(settings->saturation, 0.0f), at_clampf(settings->vignette, 0.0f, 1.0f));
    set4(constants.params2, at_maxf(settings->pixel_size, 1.0f),
         at_maxf(settings->fringe, 0.0f), 0.0f, 0.0f);

    at_renderer *renderer = postprocess->renderer;
    at_renderer_bind_pipeline(renderer, postprocess->pipeline);
    at_renderer_bind_texture(renderer, 0, source);
    at_renderer_push_constants(renderer, &constants, sizeof(constants));
    at_renderer_draw(renderer, 3); /* One triangle covering the image */
}
