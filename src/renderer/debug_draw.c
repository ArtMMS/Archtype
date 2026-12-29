/* Debug drawing (see debug_draw.h): lines collected on the CPU, copied into */
/* this frame's part of a mapped vertex buffer at end, and drawn with a      */
/* line-list pipeline: one with the depth test, one on top of everything.    */
/* The shapes made of lines are in debug_shapes.c.                           */

#include "archtype/renderer/debug_draw.h"
#include "renderer/renderer_internal.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* SPIR-V of the debug shaders, compiled from src/renderer/shaders/ by CMake */
static const uint32_t k_vertex_shader[] =
#include "embedded/debug.vert.inc"
;

static const uint32_t k_fragment_shader[] =
#include "embedded/debug.frag.inc"
;

#define AT_DEBUG_DEFAULT_LINES 32768u
#define AT_DEBUG_MAX_LINES     (1u << 22)

/* Lists of lines: depth tested, and on top of everything */
#define AT_DEBUG_TESTED  0
#define AT_DEBUG_ON_TOP  1
#define AT_DEBUG_LISTS   2

/* 16 bytes: position and sRGB color */
typedef struct at_debug_vertex {
    float   position[3];
    uint8_t color[4];
} at_debug_vertex;

struct at_debug_draw {
    at_renderer     *renderer;
    at_pipeline     *pipelines[AT_DEBUG_LISTS];

    /* One per frame in flight, written by the CPU, read by the GPU */
    at_vk_buffer     vertex_buffers[AT_VK_FRAMES_IN_FLIGHT];
    uint32_t         max_vertices;      /* Per frame                         */
    uint32_t         frame_vertex_count; /* Sent to the GPU this frame so far */
    uint64_t         frame_number;       /* Renderer frame of that count      */

    /* Collected since begin */
    at_debug_vertex *staged[AT_DEBUG_LISTS];
    uint32_t         staged_count[AT_DEBUG_LISTS];
    at_camera3d      camera;
    uint32_t         list;               /* Where new lines go                */

    bool             active;
    bool             full_warned;
    bool             inactive_warned;
};

/* ------------------------------------------------------------------------ */
/* Creation and destruction                                                  */
/* ------------------------------------------------------------------------ */

static at_pipeline *create_pipeline(at_renderer *renderer, at_shader *vertex_shader,
                                    at_shader *fragment_shader, bool on_top) {
    at_pipeline_desc desc;
    memset(&desc, 0, sizeof(desc));
    desc.vertex_shader   = vertex_shader;
    desc.fragment_shader = fragment_shader;

    desc.vertex_layout.stride                 = sizeof(at_debug_vertex);
    desc.vertex_layout.attribute_count        = 2;
    desc.vertex_layout.attributes[0].location = 0;
    desc.vertex_layout.attributes[0].format   = AT_VERTEX_FORMAT_FLOAT3;
    desc.vertex_layout.attributes[0].offset   = (uint32_t)offsetof(at_debug_vertex, position);
    desc.vertex_layout.attributes[1].location = 1;
    desc.vertex_layout.attributes[1].format   = AT_VERTEX_FORMAT_UBYTE4_NORM;
    desc.vertex_layout.attributes[1].offset   = (uint32_t)offsetof(at_debug_vertex, color);

    desc.topology           = AT_PRIMITIVE_LINES;
    desc.push_constant_size = sizeof(at_mat4); /* The camera's view projection */
    desc.cull_mode          = AT_CULL_NONE;
    desc.blend_mode         = AT_BLEND_ALPHA;
    desc.depth_test         = !on_top;
    desc.depth_write        = false; /* Lines don't hide anything */

    return at_pipeline_create(renderer, &desc);
}

at_debug_draw *at_debug_draw_create(at_renderer *renderer, uint32_t max_lines) {
    if (!renderer) {
        return NULL;
    }
    if (max_lines == 0) {
        max_lines = AT_DEBUG_DEFAULT_LINES;
    }
    if (max_lines > AT_DEBUG_MAX_LINES) {
        max_lines = AT_DEBUG_MAX_LINES;
    }

    at_debug_draw *debug = (at_debug_draw *)calloc(1, sizeof(*debug));
    if (!debug) {
        fprintf(stderr, "[archtype] Failed to allocate the debug drawing\n");
        return NULL;
    }
    debug->renderer     = renderer;
    debug->max_vertices = max_lines * 2;

    bool ok = true;
    for (uint32_t i = 0; ok && i < AT_DEBUG_LISTS; ++i) {
        debug->staged[i] = (at_debug_vertex *)malloc((size_t)debug->max_vertices *
                                                     sizeof(at_debug_vertex));
        ok = debug->staged[i] != NULL;
    }

    VkDeviceSize bytes = (VkDeviceSize)debug->max_vertices * sizeof(at_debug_vertex);
    for (uint32_t i = 0; ok && i < AT_VK_FRAMES_IN_FLIGHT; ++i) {
        ok = at_vk_buffer_create_host(&debug->vertex_buffers[i], &renderer->allocator, bytes,
                                      VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    }

    if (ok) {
        at_shader *vertex_shader   = at_shader_create(renderer, k_vertex_shader,
                                                      sizeof(k_vertex_shader));
        at_shader *fragment_shader = at_shader_create(renderer, k_fragment_shader,
                                                      sizeof(k_fragment_shader));
        ok = vertex_shader && fragment_shader;
        for (uint32_t i = 0; ok && i < AT_DEBUG_LISTS; ++i) {
            debug->pipelines[i] = create_pipeline(renderer, vertex_shader, fragment_shader,
                                                  i == AT_DEBUG_ON_TOP);
            ok = debug->pipelines[i] != NULL;
        }
        at_shader_destroy(renderer, vertex_shader);
        at_shader_destroy(renderer, fragment_shader);
    }

    if (!ok) {
        at_debug_draw_destroy(debug);
        return NULL;
    }

    fprintf(stderr, "[archtype] Debug drawing created (%u lines per frame)\n",
            (unsigned)max_lines);
    return debug;
}

void at_debug_draw_destroy(at_debug_draw *debug) {
    if (!debug) {
        return;
    }

    at_renderer *renderer = debug->renderer;

    /* The GPU may still be reading this frame's vertices */
    vkDeviceWaitIdle(renderer->context.device);

    for (uint32_t i = 0; i < AT_DEBUG_LISTS; ++i) {
        at_pipeline_destroy(renderer, debug->pipelines[i]);
        free(debug->staged[i]);
    }
    for (uint32_t i = 0; i < AT_VK_FRAMES_IN_FLIGHT; ++i) {
        at_vk_buffer_destroy(&debug->vertex_buffers[i], &renderer->allocator);
    }
    free(debug);
}

/* ------------------------------------------------------------------------ */
/* Begin and end                                                             */
/* ------------------------------------------------------------------------ */

void at_debug_draw_begin(at_debug_draw *debug, const at_camera3d *camera) {
    if (!debug) {
        return;
    }
    if (debug->active) {
        fprintf(stderr, "[archtype] at_debug_draw_begin called twice without end\n");
        return;
    }

    at_renderer *renderer = debug->renderer;
    if (!renderer->frame_started) {
        fprintf(stderr, "[archtype] at_debug_draw_begin must be called between "
                        "at_renderer_begin_frame and at_renderer_end_frame\n");
        return;
    }

    /* A new frame: its part of the buffer is free again (begin_frame */
    /* waited for the GPU to finish with it)                          */
    if (debug->frame_number != renderer->frame_number) {
        debug->frame_number       = renderer->frame_number;
        debug->frame_vertex_count = 0;
    }

    debug->camera = camera ? *camera : at_camera3d_make();
    for (uint32_t i = 0; i < AT_DEBUG_LISTS; ++i) {
        debug->staged_count[i] = 0;
    }
    debug->list   = AT_DEBUG_TESTED;
    debug->active = true;
}

/* Copies one list after what this frame already sent, and draws it */
static void draw_list(at_debug_draw *debug, uint32_t list, const at_mat4 *view_projection) {
    uint32_t count = debug->staged_count[list];
    if (count == 0) {
        return;
    }

    at_renderer  *renderer = debug->renderer;
    at_vk_buffer *buffer   = &debug->vertex_buffers[at_renderer_frame_index(renderer)];
    uint32_t      first    = debug->frame_vertex_count;

    at_debug_vertex *gpu = (at_debug_vertex *)buffer->mapped;
    memcpy(&gpu[first], debug->staged[list], (size_t)count * sizeof(at_debug_vertex));
    at_vk_buffer_flush(buffer, &renderer->allocator,
                       (VkDeviceSize)first * sizeof(at_debug_vertex),
                       (VkDeviceSize)count * sizeof(at_debug_vertex));
    debug->frame_vertex_count += count;

    at_renderer_bind_pipeline(renderer, debug->pipelines[list]);
    at_renderer_push_constants(renderer, view_projection, sizeof(*view_projection));

    /* The draw starts at the vertex buffer's start: bind it from this */
    /* list's first vertex                                             */
    VkDeviceSize offset = (VkDeviceSize)first * sizeof(at_debug_vertex);
    vkCmdBindVertexBuffers(at_renderer_command_buffer(renderer), 0, 1, &buffer->handle,
                           &offset);
    at_renderer_draw(renderer, count);
}

void at_debug_draw_end(at_debug_draw *debug) {
    if (!debug) {
        return;
    }
    if (!debug->active) {
        fprintf(stderr, "[archtype] at_debug_draw_end called without begin\n");
        return;
    }
    debug->active = false;

    VkExtent2D extent          = at_renderer_current_extent(debug->renderer);
    at_mat4    view_projection = at_camera3d_view_projection(&debug->camera,
                                                             (float)extent.width,
                                                             (float)extent.height);

    /* Depth tested first, then what goes on top of everything */
    draw_list(debug, AT_DEBUG_TESTED, &view_projection);
    draw_list(debug, AT_DEBUG_ON_TOP, &view_projection);

    for (uint32_t i = 0; i < AT_DEBUG_LISTS; ++i) {
        debug->staged_count[i] = 0;
    }
}

uint32_t at_debug_draw_get_line_count(const at_debug_draw *debug) {
    if (!debug) {
        return 0;
    }
    uint32_t staged = debug->staged_count[AT_DEBUG_TESTED] + debug->staged_count[AT_DEBUG_ON_TOP];
    return (debug->frame_vertex_count + staged) / 2;
}

/* ------------------------------------------------------------------------ */
/* Lines                                                                     */
/* ------------------------------------------------------------------------ */

void at_debug_draw_set_on_top(at_debug_draw *debug, bool on_top) {
    if (debug) {
        debug->list = on_top ? AT_DEBUG_ON_TOP : AT_DEBUG_TESTED;
    }
}

static uint8_t to_byte(float value) {
    return (uint8_t)(at_clampf(value, 0.0f, 1.0f) * 255.0f + 0.5f);
}

void at_debug_draw_line(at_debug_draw *debug, at_vec3 from, at_vec3 to, at_color color) {
    if (!debug) {
        return;
    }
    if (!debug->active) {
        if (!debug->inactive_warned) {
            fprintf(stderr, "[archtype] Debug lines must be drawn between at_debug_draw_begin "
                            "and at_debug_draw_end\n");
            debug->inactive_warned = true;
        }
        return;
    }

    /* Room in this frame: what was sent, what both lists hold, and 2 more */
    uint32_t used = debug->frame_vertex_count + debug->staged_count[AT_DEBUG_TESTED] +
                    debug->staged_count[AT_DEBUG_ON_TOP];
    if (used + 2 > debug->max_vertices) {
        if (!debug->full_warned) {
            fprintf(stderr, "[archtype] Too many debug lines this frame (max %u): the rest "
                            "are left out\n", (unsigned)(debug->max_vertices / 2));
            debug->full_warned = true;
        }
        return;
    }

    uint8_t rgba[4] = { to_byte(color.r), to_byte(color.g), to_byte(color.b), to_byte(color.a) };

    at_debug_vertex *out = &debug->staged[debug->list][debug->staged_count[debug->list]];
    out[0].position[0] = from.x;
    out[0].position[1] = from.y;
    out[0].position[2] = from.z;
    out[1].position[0] = to.x;
    out[1].position[1] = to.y;
    out[1].position[2] = to.z;
    memcpy(out[0].color, rgba, sizeof(rgba));
    memcpy(out[1].color, rgba, sizeof(rgba));
    debug->staged_count[debug->list] += 2;
}
