/* Shadows of the 3D renderer's directional light (see renderer3d_internal.h */
/* and shadows.h)                                                            */

#include "renderer/renderer3d_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* SPIR-V of the shadow shader (depth only: no fragment shader) */
static const uint32_t k_shadow_vertex_shader[] =
#include "embedded/shadow.vert.inc"
;

#define AT_SHADOW_MIN_RESOLUTION 256u
#define AT_SHADOW_MAX_RESOLUTION 8192u

/* Per mesh, in push constants. Must match "push_constant Caster" in */
/* shadow.vert.                                                      */
typedef struct at_shadow_constants {
    at_mat4 light_model_view_projection;
} at_shadow_constants;

/* ------------------------------------------------------------------------ */
/* Shadow map                                                                */
/* ------------------------------------------------------------------------ */

/* The sampler compares instead of reading: each lookup answers "is this */
/* point as close to the light as what the map holds?" (1 lit, 0 in      */
/* shadow), blended between the 4 nearest pixels when the GPU can. Past  */
/* the edges, the border reads as the far plane: lit.                    */
static bool create_shadow_sampler(at_renderer3d *renderer3d, at_texture *map) {
    VkFilter filter = renderer3d->shadow_linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;

    VkSamplerCreateInfo info;
    memset(&info, 0, sizeof(info));
    info.sType         = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter     = filter;
    info.minFilter     = filter;
    info.mipmapMode    = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    info.addressModeU  = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    info.addressModeV  = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    info.addressModeW  = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    info.borderColor   = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    info.compareEnable = VK_TRUE;
    info.compareOp     = VK_COMPARE_OP_LESS_OR_EQUAL;
    info.minLod        = 0.0f;
    info.maxLod        = 0.0f;

    VkResult result = vkCreateSampler(renderer3d->renderer->context.device, &info, NULL,
                                      &map->sampler);
    if (result != VK_SUCCESS) {
        AT_VK_LOG_ERROR("vkCreateSampler", result);
        return false;
    }
    return true;
}

/* A shadow map of resolution x resolution, ready to be sampled (shaders */
/* may read it before anything is drawn into it)                         */
static at_texture *create_shadow_map(at_renderer3d *renderer3d, uint32_t resolution) {
    at_renderer *renderer = renderer3d->renderer;

    at_texture *map = (at_texture *)calloc(1, sizeof(*map));
    if (!map) {
        fprintf(stderr, "[archtype] Failed to allocate the shadow map\n");
        return NULL;
    }

    bool ok = at_vk_image_create(&map->image, &renderer->allocator, &renderer->context,
                                 resolution, resolution, renderer3d->shadow_format,
                                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                                     VK_IMAGE_USAGE_SAMPLED_BIT)
           && at_vk_image_set_layout(&map->image, &renderer->upload, &renderer->context,
                                     VK_IMAGE_LAYOUT_UNDEFINED,
                                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
           && create_shadow_sampler(renderer3d, map);

    if (!ok) {
        fprintf(stderr, "[archtype] Failed to create a %ux%u shadow map\n",
                (unsigned)resolution, (unsigned)resolution);
        at_texture_destroy(renderer, map);
        return NULL;
    }
    return map;
}

/* ------------------------------------------------------------------------ */
/* Creation and destruction                                                  */
/* ------------------------------------------------------------------------ */

bool at_r3d_create_shadows(at_renderer3d *renderer3d) {
    at_renderer *renderer = renderer3d->renderer;

    renderer3d->shadows         = at_shadow_settings_make();
    renderer3d->shadows.enabled = false; /* Off until set */
    renderer3d->shadow_format   = at_vk_choose_shadow_format(&renderer->context,
                                                             &renderer3d->shadow_linear);
    if (renderer3d->shadow_format == VK_FORMAT_UNDEFINED) {
        return false;
    }

    at_shader *vertex_shader = at_shader_create(renderer, k_shadow_vertex_shader,
                                                sizeof(k_shadow_vertex_shader));
    if (vertex_shader) {
        /* Only depth: every face, so thin and one-sided meshes cast too */
        at_pipeline_desc desc;
        memset(&desc, 0, sizeof(desc));
        desc.vertex_shader      = vertex_shader;
        desc.vertex_layout      = at_mesh_vertex_layout();
        desc.push_constant_size = sizeof(at_shadow_constants);
        desc.cull_mode          = AT_CULL_NONE;
        desc.depth_test         = true;
        desc.depth_write        = true;

        renderer3d->shadow_pipeline = at_pipeline_create_depth_only(renderer, &desc,
                                                                    renderer3d->shadow_format);
        at_shader_destroy(renderer, vertex_shader);
    }

    /* Until shadows are turned on, a 1 x 1 map: the shaders' binding */
    /* needs an image, even when they don't read it                   */
    renderer3d->shadow_map        = create_shadow_map(renderer3d, 1);
    renderer3d->shadow_resolution = 1;

    return renderer3d->shadow_pipeline && renderer3d->shadow_map;
}

void at_r3d_destroy_shadows(at_renderer3d *renderer3d) {
    at_texture_destroy(renderer3d->renderer, renderer3d->shadow_map);
    at_pipeline_destroy(renderer3d->renderer, renderer3d->shadow_pipeline);
    renderer3d->shadow_map      = NULL;
    renderer3d->shadow_pipeline = NULL;
}

void at_r3d_update_shadow_map(at_renderer3d *renderer3d) {
    if (!renderer3d->shadows.enabled) {
        return;
    }

    uint32_t resolution = renderer3d->shadows.resolution;
    if (resolution < AT_SHADOW_MIN_RESOLUTION) {
        resolution = AT_SHADOW_MIN_RESOLUTION;
    }
    if (resolution > AT_SHADOW_MAX_RESOLUTION) {
        resolution = AT_SHADOW_MAX_RESOLUTION;
    }
    if (resolution == renderer3d->shadow_resolution) {
        return;
    }

    /* Waits for the GPU: the old map may still be read by frames in flight */
    at_texture *map = create_shadow_map(renderer3d, resolution);
    if (!map) {
        renderer3d->shadows.enabled = false;
        fprintf(stderr, "[archtype] Shadows turned off\n");
        return;
    }
    at_texture_destroy(renderer3d->renderer, renderer3d->shadow_map);
    renderer3d->shadow_map        = map;
    renderer3d->shadow_resolution = resolution;
    fprintf(stderr, "[archtype] Shadow map: %ux%u\n", (unsigned)resolution,
            (unsigned)resolution);
}

/* ------------------------------------------------------------------------ */
/* Fitting the shadow map to the camera                                      */
/* ------------------------------------------------------------------------ */

/* The light's view and projection: an orthographic box around a sphere  */
/* that holds what the camera sees up to distance, looking the way the   */
/* light travels. The sphere's size doesn't change as the camera turns,  */
/* and the box moves in whole shadow map pixels, so shadow edges don't   */
/* shimmer while the camera moves. *texel gets one pixel's size in the   */
/* world.                                                                */
static at_mat4 fit_light(const at_camera3d *camera, float aspect, at_vec3 light_direction,
                         float distance, uint32_t resolution, float *texel) {
    float tan_half    = tanf(at_clampf(camera->fov_y, 0.01f, AT_PI - 0.01f) * 0.5f);
    float half_height = distance * tan_half;
    float half_width  = half_height * aspect;
    float middle      = distance * 0.5f;

    /* From the middle of the view to the corners at its far end */
    float radius = sqrtf(middle * middle + half_width * half_width + half_height * half_height);
    radius       = ceilf(radius * 4.0f) * 0.25f;

    at_vec3 center = at_vec3_add(camera->position,
                                 at_vec3_scale(at_camera3d_forward(camera), middle));

    at_vec3 up   = fabsf(light_direction.y) > 0.99f ? at_vec3_make(0.0f, 0.0f, 1.0f)
                                                    : at_vec3_up();
    at_mat4 view = at_mat4_look_at(at_vec3_zero(), light_direction, up);

    /* The center in the light's space, snapped to whole pixels */
    at_vec4 c    = at_mat4_mul_vec4(view, at_vec4_from_vec3(center, 1.0f));
    float   size = 2.0f * radius / (float)resolution;
    float   cx   = floorf(c.x / size) * size;
    float   cy   = floorf(c.y / size) * size;

    /* Depth: from well before the sphere (things between the light and */
    /* the view cast shadows into it) to its far side                   */
    float   depth      = -c.z;
    at_mat4 projection = at_mat4_ortho(cx - radius, cx + radius, cy - radius, cy + radius,
                                       depth - radius * 3.0f, depth + radius);

    *texel = size;
    return at_mat4_mul(projection, view);
}

/* ------------------------------------------------------------------------ */
/* Drawing                                                                   */
/* ------------------------------------------------------------------------ */

static bool casts_shadow(const at_renderer3d *renderer3d, const at_draw_item3d *item) {
    return !(item->pipeline & AT_PIPELINE3D_TRANSPARENT) && item->material.cast_shadows
        && item->material.alpha_cutoff <= 0.0f && !at_r3d_wire_only(renderer3d, item);
}

void at_r3d_render_shadows(at_renderer3d *renderer3d, float aspect, at_frame_uniforms3d *frame) {
    at_renderer              *renderer = renderer3d->renderer;
    const at_shadow_settings *settings = &renderer3d->shadows;

    frame->light_counts[3] = 0; /* No shadows, unless cast below */
    if (!settings->enabled || renderer3d->shadow_resolution <= 1) {
        return;
    }

    /* The first directional light that casts them */
    at_directional_light        sun;
    const at_directional_light *lights = NULL;
    uint32_t count = at_r3d_directional_lights(renderer3d, &lights, &sun);
    uint32_t index = count;
    for (uint32_t i = 0; i < count; ++i) {
        if (lights[i].cast_shadows && lights[i].intensity > 0.0f) {
            index = i;
            break;
        }
    }
    if (index == count) {
        return;
    }

    float distance = at_clampf(settings->distance, 1.0f, at_maxf(renderer3d->camera.far_z, 1.0f));
    float texel    = 0.0f;
    at_mat4 matrix = fit_light(&renderer3d->camera, aspect,
                               at_r3d_unit_direction(lights[index].direction), distance,
                               renderer3d->shadow_resolution, &texel);

    /* Draw every opaque caster, as seen from the light, into the map */
    if (!at_renderer_begin_depth_pass(renderer, &renderer3d->shadow_map->image,
                                      "shadow map")) {
        return;
    }
    at_renderer_bind_pipeline(renderer, renderer3d->shadow_pipeline);
    vkCmdSetDepthBias(at_renderer_command_buffer(renderer), at_maxf(settings->depth_bias, 0.0f),
                      0.0f, at_maxf(settings->slope_bias, 0.0f));

    for (uint32_t i = 0; i < renderer3d->item_count; ++i) {
        const at_draw_item3d *item = &renderer3d->items[i];
        if (!casts_shadow(renderer3d, item)) {
            continue;
        }

        at_shadow_constants constants;
        constants.light_model_view_projection = at_mat4_mul(matrix, item->model);
        at_renderer_push_constants(renderer, &constants, sizeof(constants));
        at_mesh_draw(renderer, item->mesh);
        renderer3d->stats.shadow_casters++;
    }

    at_renderer_end_depth_pass(renderer);

    /* What the mesh shaders need to read it */
    float softness = (float)(settings->softness > 2 ? 2 : settings->softness);
    frame->shadow_matrix = matrix;
    at_r3d_set4(frame->shadow_params, 1.0f / (float)renderer3d->shadow_resolution,
                at_maxf(settings->normal_bias, 0.0f) * texel, softness,
                at_clampf(settings->strength, 0.0f, 1.0f));
    at_r3d_set4(frame->shadow_range, distance, distance * 0.85f, 0.0f, 0.0f);
    frame->light_counts[3] = index + 1;
}

/* ------------------------------------------------------------------------ */
/* Settings                                                                  */
/* ------------------------------------------------------------------------ */

void at_renderer3d_set_shadows(at_renderer3d *renderer3d, const at_shadow_settings *settings) {
    if (!renderer3d) {
        return;
    }
    if (!settings) {
        renderer3d->shadows.enabled = false;
        return;
    }
    renderer3d->shadows = *settings;
}

at_shadow_settings at_renderer3d_get_shadows(const at_renderer3d *renderer3d) {
    if (!renderer3d) {
        at_shadow_settings off = at_shadow_settings_make();
        off.enabled            = false;
        return off;
    }
    return renderer3d->shadows;
}
