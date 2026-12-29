/* 3D renderer: creation, begin/end, sorting and drawing meshes. Lights, the */
/* sky, shadows and sprites are in renderer3d_lights.c, _sky.c, _shadows.c   */
/* and _sprites.c.                                                           */

#include "renderer/renderer3d_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* SPIR-V of the 3D shaders, compiled from src/renderer/shaders/ by CMake */
/* (archtype_embed_shaders), as C arrays.                                 */
static const uint32_t k_vertex_shader[] =
#include "embedded/renderer3d.vert.inc"
;

static const uint32_t k_fragment_shader[] =
#include "embedded/renderer3d.frag.inc"
;

/* Per mesh, in push constants: 128 bytes, the most every GPU allows.   */
/* Must match "push_constant Object" in the 3D shaders. The material's  */
/* textures go in set 1.                                                */
typedef struct at_object_constants3d {
    at_mat4 model;
    float   base_color[4];   /* sRGB rgb, alpha                                */
    float   emissive[4];     /* sRGB rgb, w = strength                         */
    float   params[4];       /* specular, shininess, alpha cutoff, and w:      */
                             /* normal map strength (0 = none), -1 = unlit     */
    float   uv_transform[4]; /* xy = scale, zw = offset                        */
} at_object_constants3d;

/* ------------------------------------------------------------------------ */
/* Helpers                                                                   */
/* ------------------------------------------------------------------------ */

bool at_r3d_check_active(at_renderer3d *renderer3d) {
    if (renderer3d->active) {
        return true;
    }
    if (!renderer3d->inactive_warned) {
        fprintf(stderr, "[archtype] 3D lights and meshes must be added between "
                        "at_renderer3d_begin and at_renderer3d_end\n");
        renderer3d->inactive_warned = true;
    }
    return false;
}

static bool grow_items(at_renderer3d *renderer3d) {
    if (renderer3d->item_count < renderer3d->item_capacity) {
        return true;
    }

    uint32_t        capacity = renderer3d->item_capacity ? renderer3d->item_capacity * 2
                                                         : AT_RENDERER3D_INITIAL_ITEMS;
    at_draw_item3d *items    = (at_draw_item3d *)realloc(renderer3d->items,
                                                         capacity * sizeof(*items));
    if (!items) {
        fprintf(stderr, "[archtype] Out of memory collecting 3D meshes\n");
        return false;
    }

    renderer3d->items         = items;
    renderer3d->item_capacity = capacity;
    return true;
}

static int compare_pointers(const void *a, const void *b) {
    uintptr_t x = (uintptr_t)a;
    uintptr_t y = (uintptr_t)b;
    return x < y ? -1 : (x > y ? 1 : 0);
}

/* Opaque first, sorted to change pipelines and textures as little as   */
/* possible; then transparent, from the farthest to the nearest. Ties   */
/* keep the order they were drawn in.                                   */
static int compare_items(const void *a, const void *b) {
    const at_draw_item3d *x = (const at_draw_item3d *)a;
    const at_draw_item3d *y = (const at_draw_item3d *)b;

    bool x_transparent = (x->pipeline & AT_PIPELINE3D_TRANSPARENT) != 0;
    bool y_transparent = (y->pipeline & AT_PIPELINE3D_TRANSPARENT) != 0;
    if (x_transparent != y_transparent) {
        return x_transparent ? 1 : -1;
    }

    if (x_transparent) {
        if (x->distance != y->distance) {
            return x->distance > y->distance ? -1 : 1;
        }
    } else {
        if (x->pipeline != y->pipeline) {
            return x->pipeline < y->pipeline ? -1 : 1;
        }
        int order = compare_pointers(x->material.base_texture, y->material.base_texture);
        if (order == 0) {
            order = compare_pointers(x->material.normal_texture, y->material.normal_texture);
        }
        if (order != 0) {
            return order;
        }
    }

    return x->sequence < y->sequence ? -1 : (x->sequence > y->sequence ? 1 : 0);
}

static void fill_object(const at_draw_item3d *item, at_object_constants3d *object) {
    const at_material *material = &item->material;

    /* Unlit surfaces use no normals, so the same value says both */
    float normal_strength = material->normal_texture ? at_maxf(material->normal_strength, 0.0f)
                                                     : 0.0f;
    float w = material->unlit ? -1.0f : normal_strength;

    object->model = item->model;
    at_r3d_set4(object->base_color, material->base_color.r, material->base_color.g,
                material->base_color.b, material->base_color.a);
    at_r3d_set4(object->emissive, material->emissive.r, material->emissive.g,
                material->emissive.b, at_maxf(material->emissive_strength, 0.0f));
    at_r3d_set4(object->params, at_maxf(material->specular, 0.0f),
                at_maxf(material->shininess, 1.0f), material->alpha_cutoff, w);
    at_r3d_set4(object->uv_transform, material->uv_scale.x, material->uv_scale.y,
                material->uv_offset.x, material->uv_offset.y);
}

/* ------------------------------------------------------------------------ */
/* Creation and destruction                                                  */
/* ------------------------------------------------------------------------ */

static at_pipeline *create_pipeline(at_renderer *renderer, at_shader *vertex_shader,
                                    at_shader *fragment_shader, uint32_t variant) {
    bool double_sided = (variant & AT_PIPELINE3D_DOUBLE_SIDED) != 0;
    bool transparent  = (variant & AT_PIPELINE3D_TRANSPARENT) != 0;
    bool additive     = (variant & AT_PIPELINE3D_ADDITIVE) != 0;

    at_pipeline_desc desc;
    memset(&desc, 0, sizeof(desc));
    desc.vertex_shader   = vertex_shader;
    desc.fragment_shader = fragment_shader;
    desc.vertex_layout   = at_mesh_vertex_layout();

    /* Set 0: the pass's camera and lights (vertex and fragment), and the */
    /* shadow map                                                         */
    desc.bindings[0].set     = 0;
    desc.bindings[0].binding = 0;
    desc.bindings[0].type    = AT_BINDING_UNIFORM_BUFFER;

    desc.bindings[1].set     = 0;
    desc.bindings[1].binding = 1;
    desc.bindings[1].type    = AT_BINDING_TEXTURE;
    desc.bindings[1].stages  = AT_SHADER_STAGE_FRAGMENT;

    /* Set 1: the material's textures (color, normal map) */
    desc.bindings[2].set     = 1;
    desc.bindings[2].binding = 0;
    desc.bindings[2].type    = AT_BINDING_TEXTURE;
    desc.bindings[2].stages  = AT_SHADER_STAGE_FRAGMENT;

    desc.bindings[3].set     = 1;
    desc.bindings[3].binding = 1;
    desc.bindings[3].type    = AT_BINDING_TEXTURE;
    desc.bindings[3].stages  = AT_SHADER_STAGE_FRAGMENT;
    desc.binding_count       = 4;

    desc.push_constant_size = sizeof(at_object_constants3d);
    desc.cull_mode          = double_sided ? AT_CULL_NONE : AT_CULL_BACK;
    desc.blend_mode         = additive ? AT_BLEND_ADDITIVE
                            : (transparent ? AT_BLEND_ALPHA : AT_BLEND_NONE);
    desc.depth_test         = true;
    desc.depth_write        = !transparent; /* Transparent: don't hide what comes later */

    return at_pipeline_create(renderer, &desc);
}

static bool create_pipelines(at_renderer3d *renderer3d) {
    at_renderer *renderer = renderer3d->renderer;

    at_shader *vertex_shader   = at_shader_create(renderer, k_vertex_shader,
                                                  sizeof(k_vertex_shader));
    at_shader *fragment_shader = at_shader_create(renderer, k_fragment_shader,
                                                  sizeof(k_fragment_shader));

    bool ok = vertex_shader && fragment_shader;
    for (uint32_t variant = 0; ok && variant < AT_PIPELINE3D_COUNT; ++variant) {
        if ((variant & AT_PIPELINE3D_ADDITIVE) && !(variant & AT_PIPELINE3D_TRANSPARENT)) {
            continue; /* Never used: additive is always transparent too */
        }
        renderer3d->pipelines[variant] = create_pipeline(renderer, vertex_shader,
                                                         fragment_shader, variant);
        ok = renderer3d->pipelines[variant] != NULL;
    }

    /* The pipelines keep what they need */
    at_shader_destroy(renderer, vertex_shader);
    at_shader_destroy(renderer, fragment_shader);
    return ok;
}

/* 1 x 1 textures bound when a material has none: white for the color, */
/* and a flat normal map (pointing straight out, never read: strength  */
/* is 0 then), since every binding of a set needs a texture            */
static bool create_default_textures(at_renderer3d *renderer3d) {
    static const uint8_t white[4] = { 255, 255, 255, 255 };
    static const uint8_t flat[4]  = { 128, 128, 255, 255 };

    at_texture_options options;
    memset(&options, 0, sizeof(options));
    options.filter = AT_TEXTURE_FILTER_NEAREST;

    renderer3d->white_texture = at_texture_create(renderer3d->renderer, 1, 1, white, &options);

    options.color_space      = AT_TEXTURE_COLOR_SPACE_LINEAR;
    renderer3d->flat_texture = at_texture_create(renderer3d->renderer, 1, 1, flat, &options);

    return renderer3d->white_texture && renderer3d->flat_texture;
}

static bool create_frame_buffers(at_renderer3d *renderer3d) {
    at_buffer_desc desc;
    memset(&desc, 0, sizeof(desc));
    desc.type = AT_BUFFER_UNIFORM;
    desc.size = sizeof(at_frame_uniforms3d);

    for (uint32_t i = 0; i < AT_RENDERER3D_MAX_PASSES; ++i) {
        renderer3d->frame_buffers[i] = at_buffer_create(renderer3d->renderer, &desc);
        if (!renderer3d->frame_buffers[i]) {
            return false;
        }
    }
    return true;
}

at_renderer3d *at_renderer3d_create(at_renderer *renderer) {
    if (!renderer) {
        fprintf(stderr, "[archtype] at_renderer3d_create needs a renderer\n");
        return NULL;
    }

    at_renderer3d *renderer3d = (at_renderer3d *)calloc(1, sizeof(*renderer3d));
    if (!renderer3d) {
        fprintf(stderr, "[archtype] Failed to allocate the 3D renderer\n");
        return NULL;
    }

    renderer3d->renderer = renderer;
    renderer3d->camera   = at_camera3d_make();

    /* A soft bluish sky over a dark ground */
    renderer3d->ambient_sky       = at_color_rgb(0.44f, 0.47f, 0.54f);
    renderer3d->ambient_ground    = at_color_rgb(0.25f, 0.235f, 0.22f);
    renderer3d->ambient_intensity = 1.0f;

    if (!create_pipelines(renderer3d) || !create_default_textures(renderer3d) ||
        !create_frame_buffers(renderer3d) || !grow_items(renderer3d) ||
        !at_r3d_create_sky(renderer3d) || !at_r3d_create_shadows(renderer3d) ||
        !at_r3d_create_sprites(renderer3d) || !at_r3d_create_wireframe(renderer3d)) {
        at_renderer3d_destroy(renderer3d);
        return NULL;
    }

    fprintf(stderr, "[archtype] 3D renderer created\n");
    return renderer3d;
}

void at_renderer3d_destroy(at_renderer3d *renderer3d) {
    if (!renderer3d) {
        return;
    }

    at_renderer *renderer = renderer3d->renderer;

    at_r3d_destroy_wireframe(renderer3d);
    at_r3d_destroy_sprites(renderer3d);
    at_r3d_destroy_shadows(renderer3d);
    at_r3d_destroy_sky(renderer3d);
    for (uint32_t i = 0; i < AT_RENDERER3D_MAX_PASSES; ++i) {
        at_buffer_destroy(renderer, renderer3d->frame_buffers[i]);
    }
    at_texture_destroy(renderer, renderer3d->flat_texture);
    at_texture_destroy(renderer, renderer3d->white_texture);
    for (uint32_t variant = 0; variant < AT_PIPELINE3D_COUNT; ++variant) {
        at_pipeline_destroy(renderer, renderer3d->pipelines[variant]);
    }
    free(renderer3d->items);
    free(renderer3d);
}

/* ------------------------------------------------------------------------ */
/* Begin and end                                                             */
/* ------------------------------------------------------------------------ */

void at_renderer3d_begin(at_renderer3d *renderer3d, const at_camera3d *camera) {
    if (!renderer3d) {
        return;
    }

    at_renderer *renderer = renderer3d->renderer;

    if (renderer3d->active) {
        fprintf(stderr, "[archtype] at_renderer3d_begin called twice without end\n");
        return;
    }
    if (!renderer->frame_started) {
        fprintf(stderr, "[archtype] at_renderer3d_begin must be called between "
                        "at_renderer_begin_frame and at_renderer_end_frame\n");
        return;
    }

    /* First begin of a new frame: every pass buffer is free again, and */
    /* the shadow map can change size (nothing of this frame used it)   */
    if (renderer3d->frame_number != renderer->frame_number) {
        renderer3d->frame_number = renderer->frame_number;
        renderer3d->pass_count   = 0;
        memset(&renderer3d->stats, 0, sizeof(renderer3d->stats));
        at_r3d_update_shadow_map(renderer3d);
    }

    renderer3d->camera            = camera ? *camera : at_camera3d_make();
    renderer3d->item_count        = 0;
    renderer3d->directional_count = 0;
    renderer3d->point_count       = 0;
    renderer3d->spot_count        = 0;
    renderer3d->active            = true;
}

void at_renderer3d_end(at_renderer3d *renderer3d) {
    if (!renderer3d) {
        return;
    }
    if (!renderer3d->active) {
        fprintf(stderr, "[archtype] at_renderer3d_end called without begin\n");
        return;
    }
    renderer3d->active = false;

    /* The sky is drawn by the first pass into each destination (the screen */
    /* or a render target): later passes share its depth buffer, so they    */
    /* draw over it                                                         */
    at_renderer *renderer = renderer3d->renderer;
    bool has_sky = renderer3d->sky.type != AT_SKY_NONE
                && renderer3d->sky_destination != renderer->destination_id;
    if (renderer3d->item_count == 0 && !has_sky) {
        return;
    }

    if (renderer3d->pass_count >= AT_RENDERER3D_MAX_PASSES) {
        if (!renderer3d->passes_warned) {
            fprintf(stderr, "[archtype] Too many 3D passes in one frame (max %d): "
                            "drawing skipped\n", AT_RENDERER3D_MAX_PASSES);
            renderer3d->passes_warned = true;
        }
        renderer3d->item_count = 0;
        return;
    }

    at_buffer   *frame_buffer = renderer3d->frame_buffers[renderer3d->pass_count++];
    VkExtent2D   extent       = at_renderer_current_extent(renderer); /* Or render target */
    float        aspect       = extent.height > 0 ? (float)extent.width / (float)extent.height
                                                  : 1.0f;

    /* 1. What every mesh of this pass shares: the camera and the lights */
    at_frame_uniforms3d frame;
    memset(&frame, 0, sizeof(frame));
    frame.view_projection = at_camera3d_view_projection(&renderer3d->camera,
                                                        (float)extent.width,
                                                        (float)extent.height);
    at_r3d_set4(frame.camera_position, renderer3d->camera.position.x,
                renderer3d->camera.position.y, renderer3d->camera.position.z, 1.0f);
    at_r3d_fill_lights(renderer3d, &frame);

    renderer3d->stats.lights += frame.light_counts[0] + frame.light_counts[1]
                              + frame.light_counts[2];

    /* 2. Opaque first, transparent last and back to front */
    qsort(renderer3d->items, renderer3d->item_count, sizeof(at_draw_item3d), compare_items);

    /* 3. Shadows: the opaque meshes, seen from the light, into the shadow */
    /*    map (before the screen, which the next draw starts or resumes)   */
    at_r3d_render_shadows(renderer3d, aspect, &frame);

    at_buffer_update(renderer, frame_buffer, &frame, sizeof(frame), 0);

    /* 4. Draw. Set 0 stays the same for the whole pass; set 1 is only     */
    /*    rebuilt when a texture changes from one mesh to the next. The    */
    /*    sky goes between the opaque and the transparent meshes: it only  */
    /*    fills what the opaque ones left empty, and shows through the     */
    /*    transparent ones.                                                */
    at_renderer_bind_uniform_buffer_in_set(renderer, 0, 0, frame_buffer);
    at_renderer_bind_texture_in_set(renderer, 0, 1, renderer3d->shadow_map);

    if (has_sky) {
        renderer3d->sky_destination = renderer->destination_id;
    }

    bool     sky_drawn      = !has_sky;
    uint32_t bound_pipeline = AT_PIPELINE3D_COUNT; /* None yet */
    for (uint32_t i = 0; i < renderer3d->item_count; ++i) {
        const at_draw_item3d *item = &renderer3d->items[i];

        if (!sky_drawn && (item->pipeline & AT_PIPELINE3D_TRANSPARENT)) {
            at_r3d_draw_sky(renderer3d, aspect);
            sky_drawn      = true;
            bound_pipeline = AT_PIPELINE3D_COUNT; /* The sky's pipeline is bound now */
        }

        if (at_r3d_wire_only(renderer3d, item)) {
            continue; /* Only its edges, drawn at the end */
        }

        if (item->pipeline != bound_pipeline) {
            at_renderer_bind_pipeline(renderer, renderer3d->pipelines[item->pipeline]);
            bound_pipeline = item->pipeline;
        }

        at_texture *base   = item->material.base_texture ? item->material.base_texture
                                                         : renderer3d->white_texture;
        at_texture *normal = item->material.normal_texture ? item->material.normal_texture
                                                           : renderer3d->flat_texture;
        at_renderer_bind_texture_in_set(renderer, 1, 0, base);
        at_renderer_bind_texture_in_set(renderer, 1, 1, normal);

        at_object_constants3d object;
        fill_object(item, &object);
        at_renderer_push_constants(renderer, &object, sizeof(object));
        at_mesh_draw(renderer, item->mesh);

        renderer3d->stats.draw_calls++;
        renderer3d->stats.triangles += at_mesh_get_index_count(item->mesh) / 3;
        if (item->pipeline & AT_PIPELINE3D_TRANSPARENT) {
            renderer3d->stats.transparent++;
        }
    }

    if (!sky_drawn) {
        at_r3d_draw_sky(renderer3d, aspect); /* No transparent meshes in this pass */
    }

    /* 5. Edges: of the meshes drawn as edges only, and over every mesh */
    /*    with AT_WIREFRAME_OVERLAY                                     */
    at_r3d_draw_wireframe(renderer3d);

    renderer3d->item_count = 0;
}

at_renderer3d_stats at_renderer3d_get_stats(const at_renderer3d *renderer3d) {
    at_renderer3d_stats stats;
    memset(&stats, 0, sizeof(stats));
    if (renderer3d) {
        stats = renderer3d->stats;
    }
    return stats;
}

/* ------------------------------------------------------------------------ */
/* Meshes                                                                    */
/* ------------------------------------------------------------------------ */

void at_r3d_add_mesh(at_renderer3d *renderer3d, const at_mesh *mesh, at_mat4 model,
                     const at_material *material, at_vec3 sort_point) {
    if (!renderer3d || !mesh || !at_r3d_check_active(renderer3d) || !grow_items(renderer3d)) {
        return;
    }

    at_draw_item3d *item = &renderer3d->items[renderer3d->item_count];
    item->mesh     = mesh;
    item->model    = model;
    item->material = material ? *material : at_material_make();
    item->sequence = renderer3d->item_count;

    item->pipeline = 0;
    if (item->material.double_sided) {
        item->pipeline |= AT_PIPELINE3D_DOUBLE_SIDED;
    }
    if (item->material.transparent) {
        item->pipeline |= AT_PIPELINE3D_TRANSPARENT;
        if (item->material.additive) {
            item->pipeline |= AT_PIPELINE3D_ADDITIVE;
        }
    }

    at_vec3 offset = at_vec3_sub(sort_point, renderer3d->camera.position);
    item->distance = at_vec3_length_sq(offset);

    renderer3d->item_count++;
}

void at_renderer3d_draw_mesh_ex(at_renderer3d *renderer3d, const at_mesh *mesh, at_mat4 model,
                                const at_material *material) {
    /* Sorted by the object's origin (the translation of its model matrix) */
    at_r3d_add_mesh(renderer3d, mesh, model, material,
                    at_vec3_make(model.m[3][0], model.m[3][1], model.m[3][2]));
}

void at_renderer3d_draw_mesh(at_renderer3d *renderer3d, const at_mesh *mesh, at_mat4 model,
                             at_color color) {
    at_material material = at_material_make();
    material.base_color  = color;
    at_renderer3d_draw_mesh_ex(renderer3d, mesh, model, &material);
}
