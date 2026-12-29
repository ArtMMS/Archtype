#ifndef ARCHTYPE_RENDERER_INTERNAL_H
#define ARCHTYPE_RENDERER_INTERNAL_H

/* Renderer internals shared by the files in src/renderer/. */
/* Not part of the public API.                              */

#include "archtype/renderer/renderer.h"
#include "archtype/renderer/buffer.h"
#include "archtype/renderer/pipeline.h"
#include "archtype/renderer/render_pass.h"
#include "archtype/renderer/render_target.h"
#include "archtype/renderer/texture.h"

#include "renderer/vulkan/vk_allocator.h"
#include "renderer/vulkan/vk_buffer.h"
#include "renderer/vulkan/vk_context.h"
#include "renderer/vulkan/vk_descriptors.h"
#include "renderer/vulkan/vk_frame.h"
#include "renderer/vulkan/vk_image.h"
#include "renderer/vulkan/vk_swapchain.h"
#include "renderer/vulkan/vk_upload.h"

struct at_renderer {
    at_window         *window;
    bool               vsync;
    float              clear_color[4]; /* sRGB, as given by the user */

    /* The GPU was lost and the window was asked to close (once) */
    bool               device_lost_handled;

    /* Frames started so far (0 before the first one). Lets other parts of */
    /* the renderer notice that a new frame began.                         */
    uint64_t           frame_number;

    /* Per-frame state, reset by begin_frame */
    bool               frame_started;
    at_pipeline       *bound_pipeline;
    bool               index_buffer_bound;

    /* Where draws go: the screen (swapchain image) or a render target. The */
    /* screen is started at the first draw of the frame, so other images    */
    /* can be drawn into before it. A depth pass (e.g. a shadow map) pauses */
    /* whichever is being drawn into while it lasts.                        */
    bool               screen_begun;     /* Started (and cleared) this frame   */
    bool               screen_active;    /* Being drawn into right now         */
    at_render_target  *target;           /* Current render target, or NULL     */
    bool               target_active;    /* Its rendering is open right now    */
    at_vk_image       *depth_pass_image; /* Target of the depth pass, or NULL  */

    /* Identifies what draws go to: changes with every render target begun, */
    /* and is the frame's screen_id while drawing to the screen. Lets other */
    /* parts of the renderer do something once per destination (the sky).  */
    uint64_t           destination_id;
    uint64_t           screen_id;
    uint64_t           destination_counter;

    /* Passes (render_pass.c). Outside passes, draws go to the screen. */
    bool               pass_open;
    char               screen_pass_name[AT_PASS_NAME_MAX]; /* "screen" outside   */
                                                           /* passes             */
    char               target_pass_name[AT_PASS_NAME_MAX];

    /* Stats of the frame being recorded and of the last one, and the entry */
    /* that draws are counted in (-1: none yet)                             */
    at_renderer_stats  stats;
    at_renderer_stats  last_stats;
    int32_t            stat_index;
    bool               label_open; /* A debug label is open (validation on) */

    /* Frame times (render_pass.c): a ring of the last ones, in ms */
    double             frame_start;  /* at_platform_get_time of the last frame */
    float              frame_times[AT_RENDERER_FRAME_HISTORY];
    uint32_t           frame_time_count;
    uint32_t           frame_time_next;

    /* Resources by set and binding, and which sets changed since the */
    /* last draw (their descriptor sets must be rebuilt)              */
    at_buffer         *bound_buffers[AT_MAX_DESCRIPTOR_SETS][AT_MAX_BINDINGS];
    at_texture        *bound_textures[AT_MAX_DESCRIPTOR_SETS][AT_MAX_BINDINGS];
    bool               descriptors_dirty[AT_MAX_DESCRIPTOR_SETS];

    /* Window size used to build the current swapchain, to detect resizes */
    uint32_t           swapchain_width;
    uint32_t           swapchain_height;

    at_vk_context      context;
    at_vk_allocator    allocator;
    at_vk_upload       upload;
    at_vk_swapchain    swapchain;
    at_vk_image        depth_image;  /* Same size as the swapchain, recreated with it */
    VkFormat           depth_format; /* Format of depth_image, used by every pipeline */
    at_vk_frames       frames;
    at_vk_descriptors  descriptors;
};

struct at_shader {
    VkShaderModule module;
};

struct at_pipeline {
    VkPipeline            handle;
    VkPipelineLayout      layout;

    /* One layout per set, from 0 to the highest set used. A set with no */
    /* bindings (skipped by the shaders) gets an empty layout.           */
    VkDescriptorSetLayout set_layouts[AT_MAX_DESCRIPTOR_SETS];
    uint32_t              set_count;           /* 0 if the pipeline has no bindings */

    uint32_t              binding_count;
    at_binding_desc       bindings[AT_MAX_PIPELINE_BINDINGS];
    uint32_t              push_constant_size;
};

struct at_buffer {
    at_vk_buffer   buffer;
    at_buffer_type type;
    at_index_type  index_type;
    size_t         size;         /* Size requested by the user                   */
    VkDeviceSize   frame_stride; /* Uniform buffers: distance between the copies */
};

struct at_texture {
    at_vk_image image;
    VkSampler   sampler;
};

struct at_render_target {
    at_texture  *color;       /* Same format as the screen; what shaders sample */
    at_vk_image  depth;       /* Same format as the screen's depth buffer       */
    float        clear_color[4]; /* sRGB, as given by the user                  */
    at_texture_options options;  /* For the sampler, when resized               */
    bool         depth_ready;    /* The depth buffer was drawn into (it has a   */
                                 /* layout to keep): false until the first pass */
};

/* Command buffer being recorded for the current frame. */
static inline VkCommandBuffer at_renderer_command_buffer(const at_renderer *renderer) {
    return renderer->frames.frames[renderer->frames.current].command_buffer;
}

/* Frame in flight being recorded (0 .. AT_VK_FRAMES_IN_FLIGHT - 1). */
static inline uint32_t at_renderer_frame_index(const at_renderer *renderer) {
    return renderer->frames.current;
}

/* Size of what draws go to now: the current render target, or the screen. */
static inline VkExtent2D at_renderer_current_extent(const at_renderer *renderer) {
    return renderer->target ? renderer->target->color->image.extent
                            : renderer->swapchain.extent;
}

/* ------------------------------------------------------------------------ */
/* Destinations (renderer.c and render_target.c)                             */
/* ------------------------------------------------------------------------ */

/* Viewport and scissor covering an image of this size */
void at_renderer_set_viewport(at_renderer *renderer, VkExtent2D extent);

/* Starts drawing into the screen now: clearing it, or going on where it  */
/* stopped (always clearing the first time in a frame)                    */
void at_renderer_begin_screen(at_renderer *renderer, bool clear);

/* Stops the rendering into the screen or the render target for now (they  */
/* go on where they stopped at the next draw), e.g. to draw a shadow map.  */
void at_renderer_pause_destination(at_renderer *renderer);

/* Starts drawing into target: clearing it, or keeping its last picture */
/* (and depth buffer, once it has one). Sets it as the current target.  */
void at_render_target_start(at_renderer *renderer, at_render_target *target, bool keep);

/* Goes on drawing into the current render target after a pause */
void at_render_target_resume(at_renderer *renderer, at_render_target *target);

/* Ends drawing into the current render target, leaves its texture ready */
/* for shaders and sends draws back to the screen                        */
void at_render_target_finish(at_renderer *renderer);

/* ------------------------------------------------------------------------ */
/* Stats and debug labels (render_pass.c)                                    */
/* ------------------------------------------------------------------------ */

/* A new stretch of drawing into one image: a stats entry, and a debug  */
/* label around it (opened before its rendering begins)                 */
void at_renderer_open_stat(at_renderer *renderer, const char *name, VkExtent2D extent,
                           bool depth_only);

/* Closes the debug label (after its rendering ended) */
void at_renderer_close_stat(at_renderer *renderer);

/* Counts a draw call in the frame and the current entry */
void at_renderer_count_draw(at_renderer *renderer);

/* At begin_frame and end_frame. reset_stats also measures how long the */
/* last frame took.                                                     */
void at_renderer_reset_stats(at_renderer *renderer);
void at_renderer_finish_stats(at_renderer *renderer);

/* clear_color as the target's images expect it (linear when sRGB) */
void at_renderer_linear_color(const at_renderer *renderer, const float srgb[4],
                              float linear[4]);

/* ------------------------------------------------------------------------ */
/* Depth passes (renderer.c): drawing into a depth image instead of the     */
/* screen, e.g. a shadow map. Only between begin_frame and end_frame.       */
/* ------------------------------------------------------------------------ */

/* Starts drawing into target (a depth image the size it was created with, */
/* with DEPTH_STENCIL_ATTACHMENT and SAMPLED usage), cleared to 1. Draws go */
/* there until at_renderer_end_depth_pass; the screen or render target is   */
/* paused meanwhile, and goes on where it stopped at the next draw after    */
/* it. name shows in the stats and debuggers.                               */
bool at_renderer_begin_depth_pass(at_renderer *renderer, at_vk_image *target,
                                  const char *name);

/* Finishes the depth pass and makes its image readable by shaders */
/* (VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL).                      */
void at_renderer_end_depth_pass(at_renderer *renderer);

/* ------------------------------------------------------------------------ */
/* Pipelines (pipeline.c)                                                    */
/* ------------------------------------------------------------------------ */

/* A pipeline that only writes depth, for depth passes into images of     */
/* depth_format: no color, and the fragment shader may be NULL. Its depth */
/* bias is dynamic: set it with vkCmdSetDepthBias after binding it.       */
at_pipeline *at_pipeline_create_depth_only(at_renderer *renderer, const at_pipeline_desc *desc,
                                           VkFormat depth_format);

#endif /* ARCHTYPE_RENDERER_INTERNAL_H */
