#ifndef ARCHTYPE_RENDERER_INTERNAL_H
#define ARCHTYPE_RENDERER_INTERNAL_H

/* Renderer internals shared by the files in src/renderer/. */
/* Not part of the public API.                              */

#include "archtype/renderer/renderer.h"
#include "archtype/renderer/buffer.h"
#include "archtype/renderer/pipeline.h"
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

    /* Frames started so far (0 before the first one). Lets other parts of */
    /* the renderer notice that a new frame began.                         */
    uint64_t           frame_number;

    /* Per-frame state, reset by begin_frame */
    bool               frame_started;
    at_pipeline       *bound_pipeline;
    bool               index_buffer_bound;

    /* Where draws go. The screen (swapchain image) is started at the first */
    /* draw of the frame, so other images can be drawn into before it; a    */
    /* depth pass (e.g. a shadow map) pauses it while it lasts.             */
    bool               screen_begun;     /* Started (and cleared) this frame   */
    bool               screen_active;    /* Being drawn into right now         */
    at_vk_image       *depth_pass_image; /* Target of the depth pass, or NULL  */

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

/* Command buffer being recorded for the current frame. */
static inline VkCommandBuffer at_renderer_command_buffer(const at_renderer *renderer) {
    return renderer->frames.frames[renderer->frames.current].command_buffer;
}

/* Frame in flight being recorded (0 .. AT_VK_FRAMES_IN_FLIGHT - 1). */
static inline uint32_t at_renderer_frame_index(const at_renderer *renderer) {
    return renderer->frames.current;
}

/* ------------------------------------------------------------------------ */
/* Depth passes (renderer.c): drawing into a depth image instead of the     */
/* screen, e.g. a shadow map. Only between begin_frame and end_frame.       */
/* ------------------------------------------------------------------------ */

/* Starts drawing into target (a depth image the size it was created with, */
/* with DEPTH_STENCIL_ATTACHMENT and SAMPLED usage), cleared to 1. Draws go */
/* there until at_renderer_end_depth_pass; the screen is paused meanwhile,  */
/* and goes on where it stopped at the next draw after it.                  */
bool at_renderer_begin_depth_pass(at_renderer *renderer, at_vk_image *target);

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