#include "renderer/renderer_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------ */
/* Helpers                                                                   */
/* ------------------------------------------------------------------------ */

/* sRGB -> linear. sRGB images expect linear values and convert them back */
/* to sRGB when writing, so the color on screen matches the given value.  */
static float srgb_to_linear(float c) {
    if (c <= 0.04045f) {
        return c / 12.92f;
    }
    return powf((c + 0.055f) / 1.055f, 2.4f);
}

static bool is_srgb_format(VkFormat format) {
    return format == VK_FORMAT_B8G8R8A8_SRGB || format == VK_FORMAT_R8G8B8A8_SRGB;
}

/* Depth buffer the size of the swapchain images. The previous one, if */
/* any, must already be destroyed.                                     */
static bool create_depth_image(at_renderer *renderer) {
    bool ok = at_vk_image_create(&renderer->depth_image, &renderer->allocator,
                                 &renderer->context, renderer->swapchain.extent.width,
                                 renderer->swapchain.extent.height, renderer->depth_format,
                                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
    if (!ok) {
        fprintf(stderr, "[archtype] Failed to create the depth buffer\n");
    }
    return ok;
}

static bool recreate_swapchain(at_renderer *renderer, uint32_t width, uint32_t height) {
    /* The GPU may still be using the old images: wait until it is done */
    at_vk_wait_idle(renderer->context.device);

    renderer->frames.out_of_date = false;
    renderer->swapchain_width    = width;
    renderer->swapchain_height   = height;

    /* The depth buffer follows the swapchain size */
    at_vk_image_destroy(&renderer->depth_image, &renderer->allocator, &renderer->context);

    if (!at_vk_swapchain_recreate(&renderer->swapchain, &renderer->context,
                                  width, height, renderer->vsync)) {
        return false;
    }

    if (!create_depth_image(renderer)) {
        /* Try again next frame, with a new swapchain */
        renderer->frames.out_of_date = true;
        return false;
    }
    return true;
}

/* Viewport and scissor are dynamic: they cover the whole image being drawn */
/* into, so pipelines don't need to be recreated when the window is resized. */
void at_renderer_set_viewport(at_renderer *renderer, VkExtent2D extent) {
    VkCommandBuffer command_buffer = at_renderer_command_buffer(renderer);

    VkViewport viewport;
    viewport.x        = 0.0f;
    viewport.y        = 0.0f;
    viewport.width    = (float)extent.width;
    viewport.height   = (float)extent.height;
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;
    vkCmdSetViewport(command_buffer, 0, 1, &viewport);

    VkRect2D scissor;
    scissor.offset.x = 0;
    scissor.offset.y = 0;
    scissor.extent   = extent;
    vkCmdSetScissor(command_buffer, 0, 1, &scissor);
}

static bool check_recording(const at_renderer *renderer, const char *function) {
    if (!renderer->frame_started) {
        fprintf(stderr, "[archtype] %s must be called between begin_frame and end_frame\n",
                function);
        return false;
    }
    return true;
}

static bool check_slot(const char *function, uint32_t set, uint32_t binding) {
    if (set >= AT_MAX_DESCRIPTOR_SETS) {
        fprintf(stderr, "[archtype] %s: set %u out of range (max %d)\n",
                function, set, AT_MAX_DESCRIPTOR_SETS - 1);
        return false;
    }
    if (binding >= AT_MAX_BINDINGS) {
        fprintf(stderr, "[archtype] %s: binding %u out of range (max %d)\n",
                function, binding, AT_MAX_BINDINGS - 1);
        return false;
    }
    return true;
}

static void mark_all_sets_dirty(at_renderer *renderer) {
    for (uint32_t set = 0; set < AT_MAX_DESCRIPTOR_SETS; ++set) {
        renderer->descriptors_dirty[set] = true;
    }
}

static void reset_frame_state(at_renderer *renderer) {
    renderer->bound_pipeline     = NULL;
    renderer->index_buffer_bound = false;
    renderer->screen_begun       = false;
    renderer->screen_active      = false;
    renderer->target             = NULL;
    renderer->target_active      = false;
    renderer->pass_open          = false;
    snprintf(renderer->screen_pass_name, sizeof(renderer->screen_pass_name), "screen");
    renderer->depth_pass_image   = NULL;
    memset(renderer->bound_buffers, 0, sizeof(renderer->bound_buffers));
    memset(renderer->bound_textures, 0, sizeof(renderer->bound_textures));
    mark_all_sets_dirty(renderer);
}

/* Allocates a descriptor set for one set of the bound pipeline from this */
/* frame's pools, points it at the resources bound to that set and binds  */
/* it. Sets without bindings are skipped: the shaders read nothing there. */
static bool prepare_set(at_renderer *renderer, const at_pipeline *pipeline, uint32_t set,
                        uint32_t frame) {
    VkDescriptorBufferInfo buffer_infos[AT_MAX_PIPELINE_BINDINGS];
    VkDescriptorImageInfo  image_infos[AT_MAX_PIPELINE_BINDINGS];
    VkWriteDescriptorSet   writes[AT_MAX_PIPELINE_BINDINGS];
    uint32_t               write_count = 0;
    memset(writes, 0, sizeof(writes));

    for (uint32_t i = 0; i < pipeline->binding_count; ++i) {
        const at_binding_desc *binding = &pipeline->bindings[i];
        if (binding->set != set) {
            continue;
        }

        VkWriteDescriptorSet *write = &writes[write_count];
        write->sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write->dstBinding      = binding->binding;
        write->descriptorCount = 1;

        if (binding->type == AT_BINDING_TEXTURE) {
            at_texture *texture = renderer->bound_textures[set][binding->binding];
            if (!texture) {
                fprintf(stderr, "[archtype] Draw skipped: no texture bound to set %u, "
                                "binding %u\n", set, binding->binding);
                return false;
            }

            image_infos[write_count].sampler     = texture->sampler;
            image_infos[write_count].imageView   = texture->image.view;
            image_infos[write_count].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

            write->descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            write->pImageInfo     = &image_infos[write_count];
        } else {
            at_buffer *buffer = renderer->bound_buffers[set][binding->binding];
            if (!buffer) {
                fprintf(stderr, "[archtype] Draw skipped: no uniform buffer bound to set %u, "
                                "binding %u\n", set, binding->binding);
                return false;
            }

            /* Point at this frame's copy of the uniform buffer */
            buffer_infos[write_count].buffer = buffer->buffer.handle;
            buffer_infos[write_count].offset = buffer->frame_stride * frame;
            buffer_infos[write_count].range  = buffer->size;

            write->descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            write->pBufferInfo    = &buffer_infos[write_count];
        }

        write_count++;
    }

    if (write_count == 0) {
        return true;
    }

    VkDescriptorSet descriptor_set = at_vk_descriptors_allocate(&renderer->descriptors,
                                                                &renderer->context, frame,
                                                                pipeline->set_layouts[set]);
    if (descriptor_set == VK_NULL_HANDLE) {
        return false;
    }

    for (uint32_t i = 0; i < write_count; ++i) {
        writes[i].dstSet = descriptor_set;
    }

    vkUpdateDescriptorSets(renderer->context.device, write_count, writes, 0, NULL);
    vkCmdBindDescriptorSets(at_renderer_command_buffer(renderer),
                            VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->layout,
                            set, 1, &descriptor_set, 0, NULL);
    return true;
}

/* Before a draw: rebuilds the sets of the bound pipeline whose resources */
/* changed since the last draw (all of them after binding a pipeline).    */
static bool prepare_descriptors(at_renderer *renderer) {
    const at_pipeline *pipeline = renderer->bound_pipeline;
    uint32_t           frame    = at_renderer_frame_index(renderer);

    for (uint32_t set = 0; set < pipeline->set_count; ++set) {
        if (!renderer->descriptors_dirty[set]) {
            continue;
        }
        if (!prepare_set(renderer, pipeline, set, frame)) {
            return false;
        }
        renderer->descriptors_dirty[set] = false;
    }
    return true;
}

void at_renderer_linear_color(const at_renderer *renderer, const float srgb[4],
                              float linear[4]) {
    for (int i = 0; i < 3; ++i) {
        linear[i] = is_srgb_format(renderer->swapchain.format) ? srgb_to_linear(srgb[i])
                                                               : srgb[i];
    }
    linear[3] = srgb[3]; /* Alpha is always linear */
}

void at_renderer_begin_screen(at_renderer *renderer, bool clear) {
    if (renderer->depth_pass_image) {
        return;
    }
    if (renderer->screen_active) {
        if (!clear) {
            return; /* Already drawing into it */
        }
        at_renderer_pause_destination(renderer); /* Begun again, clearing */
    }

    /* The first time in a frame it is always cleared: its old contents */
    /* are gone (another frame's)                                       */
    bool resume = renderer->screen_begun && !clear;

    /* Cleared again in the middle of the frame: a new destination (e.g. */
    /* the 3D renderer draws the sky again)                              */
    if (renderer->screen_begun && !resume) {
        renderer->screen_id      = ++renderer->destination_counter;
        renderer->destination_id = renderer->screen_id;
    }

    float linear[4];
    at_renderer_linear_color(renderer, renderer->clear_color, linear);

    at_renderer_open_stat(renderer, renderer->screen_pass_name, renderer->swapchain.extent,
                          false);
    at_vk_frame_begin_screen(&renderer->frames, &renderer->swapchain, &renderer->depth_image,
                             linear, resume);

    renderer->screen_begun  = true;
    renderer->screen_active = true;
    at_renderer_set_viewport(renderer, renderer->swapchain.extent);
}

/* Makes the screen the target of the next draws: starts it (clearing it) */
/* the first time in the frame, or goes on after a pause.                 */
static void ensure_screen(at_renderer *renderer) {
    if (!renderer->screen_active) {
        at_renderer_begin_screen(renderer, false);
    }
}

/* Makes sure the next draw goes somewhere: the depth pass while one is   */
/* open, else the current render target (resumed after a pause), else the */
/* screen                                                                 */
static void ensure_destination(at_renderer *renderer) {
    if (renderer->depth_pass_image) {
        return;
    }
    if (renderer->target) {
        if (!renderer->target_active) {
            at_render_target_resume(renderer, renderer->target);
        }
        return;
    }
    ensure_screen(renderer);
}

void at_renderer_pause_destination(at_renderer *renderer) {
    if (renderer->screen_active) {
        at_vk_frame_pause_screen(&renderer->frames);
        renderer->screen_active = false;
        at_renderer_close_stat(renderer);
    }
    if (renderer->target_active) {
        vkCmdEndRendering(at_renderer_command_buffer(renderer));
        renderer->target_active = false;
        at_renderer_close_stat(renderer);
    }
}

/* Shared checks for every draw call */
static bool prepare_draw(at_renderer *renderer, const char *function) {
    if (!check_recording(renderer, function)) {
        return false;
    }
    ensure_destination(renderer);
    if (!renderer->bound_pipeline) {
        fprintf(stderr, "[archtype] %s called without a bound pipeline\n", function);
        return false;
    }
    return prepare_descriptors(renderer);
}

static void bind_uniform_buffer(at_renderer *renderer, uint32_t set, uint32_t binding,
                                at_buffer *buffer, const char *function) {
    if (!check_recording(renderer, function) || !buffer) {
        return;
    }
    if (buffer->type != AT_BUFFER_UNIFORM) {
        fprintf(stderr, "[archtype] %s: not a uniform buffer\n", function);
        return;
    }
    if (!check_slot(function, set, binding)) {
        return;
    }

    /* The same buffer again: its set doesn't change */
    if (renderer->bound_buffers[set][binding] != buffer) {
        renderer->bound_buffers[set][binding] = buffer;
        renderer->descriptors_dirty[set]      = true;
    }
}

static void bind_texture(at_renderer *renderer, uint32_t set, uint32_t binding,
                         at_texture *texture, const char *function) {
    if (!check_recording(renderer, function) || !texture) {
        return;
    }
    if (!check_slot(function, set, binding)) {
        return;
    }

    if (renderer->bound_textures[set][binding] != texture) {
        renderer->bound_textures[set][binding] = texture;
        renderer->descriptors_dirty[set]       = true;
    }
}

/* ------------------------------------------------------------------------ */
/* Creation and destruction                                                  */
/* ------------------------------------------------------------------------ */

at_renderer *at_renderer_create(const at_renderer_desc *desc) {
    if (!desc || !desc->window) {
        fprintf(stderr, "[archtype] Invalid renderer description\n");
        return NULL;
    }

    at_renderer *renderer = (at_renderer *)calloc(1, sizeof(*renderer));
    if (!renderer) {
        fprintf(stderr, "[archtype] Failed to allocate renderer\n");
        return NULL;
    }

    renderer->window         = desc->window;
    renderer->vsync          = desc->vsync;
    renderer->clear_color[3] = 1.0f; /* Opaque black */

    at_vk_context_desc context_desc;
    context_desc.window            = desc->window;
    context_desc.app_name          = desc->app_name;
    context_desc.enable_validation = desc->enable_validation;

    if (!at_vk_context_init(&renderer->context, &context_desc)) {
        free(renderer);
        return NULL;
    }

    /* A new device: a GPU lost by an earlier renderer is forgotten */
    at_vk_clear_device_lost();

    int32_t width  = 0;
    int32_t height = 0;
    at_window_get_size(desc->window, &width, &height);

    renderer->swapchain_width  = (uint32_t)width;
    renderer->swapchain_height = (uint32_t)height;

    renderer->depth_format = at_vk_choose_depth_format(&renderer->context);

    bool ok = renderer->depth_format != VK_FORMAT_UNDEFINED
           && at_vk_allocator_create(&renderer->allocator, &renderer->context)
           && at_vk_upload_create(&renderer->upload, &renderer->context)
           && at_vk_swapchain_create(&renderer->swapchain, &renderer->context,
                                     renderer->swapchain_width, renderer->swapchain_height,
                                     renderer->vsync)
           && create_depth_image(renderer)
           && at_vk_frames_create(&renderer->frames, &renderer->context)
           && at_vk_descriptors_create(&renderer->descriptors, &renderer->context);

    if (!ok) {
        at_renderer_destroy(renderer);
        return NULL;
    }

    return renderer;
}

void at_renderer_destroy(at_renderer *renderer) {
    if (!renderer) {
        return;
    }

    /* Wait for the GPU before destroying anything it may still be using. */
    /* Destroy in reverse order of creation.                              */
    if (renderer->context.device != VK_NULL_HANDLE) {
        at_vk_wait_idle(renderer->context.device);
        at_vk_descriptors_destroy(&renderer->descriptors, &renderer->context);
        at_vk_frames_destroy(&renderer->frames, &renderer->context);
        at_vk_image_destroy(&renderer->depth_image, &renderer->allocator, &renderer->context);
        at_vk_swapchain_destroy(&renderer->swapchain, &renderer->context);
        at_vk_upload_destroy(&renderer->upload, &renderer->context);
        at_vk_allocator_destroy(&renderer->allocator);
    }

    at_vk_context_shutdown(&renderer->context);
    free(renderer);
}

bool at_renderer_is_device_lost(const at_renderer *renderer) {
    (void)renderer; /* One Vulkan device for the whole program */
    return at_vk_device_lost();
}

void at_renderer_debug_simulate_device_lost(at_renderer *renderer) {
    if (!renderer) {
        return;
    }
    fprintf(stderr, "[archtype] Simulating a lost GPU (at_renderer_debug_simulate_device_lost)\n");
    at_vk_mark_device_lost();
}

bool at_renderer_supports_wireframe(const at_renderer *renderer) {
    return renderer && renderer->context.wireframe_supported;
}

void at_renderer_get_size(const at_renderer *renderer, uint32_t *width, uint32_t *height) {
    VkExtent2D extent = at_renderer_current_extent(renderer);
    if (width) {
        *width = extent.width;
    }
    if (height) {
        *height = extent.height;
    }
}

/* ------------------------------------------------------------------------ */
/* Frame                                                                     */
/* ------------------------------------------------------------------------ */

void at_renderer_set_clear_color(at_renderer *renderer, float r, float g, float b, float a) {
    renderer->clear_color[0] = r;
    renderer->clear_color[1] = g;
    renderer->clear_color[2] = b;
    renderer->clear_color[3] = a;
}

bool at_renderer_begin_frame(at_renderer *renderer) {
    if (renderer->frame_started) {
        fprintf(stderr, "[archtype] at_renderer_begin_frame called twice without end_frame\n");
        return false;
    }

    /* The GPU is gone: nothing can be drawn anymore. The first time, ask */
    /* the window to close, so game loops end instead of spinning.       */
    if (at_vk_device_lost()) {
        if (!renderer->device_lost_handled) {
            renderer->device_lost_handled = true;
            at_window_request_close(renderer->window);
        }
        return false;
    }

    int32_t width  = 0;
    int32_t height = 0;
    at_window_get_size(renderer->window, &width, &height);

    /* Minimized: there is nothing to draw into */
    if (width <= 0 || height <= 0) {
        return false;
    }

    /* Recreate the swapchain if the window was resized, Vulkan reported it */
    /* as out of date, or a previous recreation failed.                    */
    bool size_changed = (uint32_t)width  != renderer->swapchain_width
                     || (uint32_t)height != renderer->swapchain_height;

    if (size_changed || renderer->frames.out_of_date ||
        renderer->swapchain.handle == VK_NULL_HANDLE ||
        renderer->depth_image.handle == VK_NULL_HANDLE) {
        if (!recreate_swapchain(renderer, (uint32_t)width, (uint32_t)height)) {
            return false;
        }
    }

    /* If this fails because the swapchain went out of date, it is */
    /* recreated at the start of the next frame. The screen itself  */
    /* is started (and cleared) at the first draw: see ensure_screen. */
    if (!at_vk_frame_begin(&renderer->frames, &renderer->context, &renderer->swapchain)) {
        return false;
    }

    /* The frame slot is free now (begin waited for it): recycle its sets */
    at_vk_descriptors_reset(&renderer->descriptors, &renderer->context,
                            at_renderer_frame_index(renderer));

    renderer->frame_number++;
    renderer->frame_started = true;
    reset_frame_state(renderer);
    at_renderer_reset_stats(renderer);

    /* A new destination: this frame's screen */
    renderer->screen_id      = ++renderer->destination_counter;
    renderer->destination_id = renderer->screen_id;
    return true;
}

void at_renderer_end_frame(at_renderer *renderer) {
    if (!renderer->frame_started) {
        fprintf(stderr, "[archtype] at_renderer_end_frame called without begin_frame\n");
        return;
    }

    if (renderer->depth_pass_image) {
        fprintf(stderr, "[archtype] A depth pass was still open at end_frame: closed\n");
        at_renderer_end_depth_pass(renderer);
    }
    if (renderer->pass_open) {
        fprintf(stderr, "[archtype] A pass was still open at end_frame: ended\n");
        at_renderer_end_pass(renderer);
    }

    /* Nothing drawn into the screen this frame: it is still cleared. Then */
    /* its rendering is ended (if it is open), so the image can be shown.  */
    if (!renderer->screen_begun) {
        ensure_screen(renderer);
    }
    at_renderer_pause_destination(renderer);
    at_renderer_finish_stats(renderer);

    at_vk_frame_end(&renderer->frames, &renderer->context, &renderer->swapchain);
    renderer->frame_started = false;
    reset_frame_state(renderer);
}

/* ------------------------------------------------------------------------ */
/* Depth passes (internal, see renderer_internal.h)                          */
/* ------------------------------------------------------------------------ */

bool at_renderer_begin_depth_pass(at_renderer *renderer, at_vk_image *target,
                                  const char *name) {
    if (!check_recording(renderer, "at_renderer_begin_depth_pass") || !target) {
        return false;
    }
    if (renderer->depth_pass_image) {
        fprintf(stderr, "[archtype] A depth pass is already open\n");
        return false;
    }

    VkCommandBuffer command_buffer = at_renderer_command_buffer(renderer);

    /* Pause the screen or render target; the next draw after the pass */
    /* resumes it                                                       */
    at_renderer_pause_destination(renderer);

    /* The old contents don't matter: the image is cleared. The barrier   */
    /* also waits for shaders still reading it, from earlier in this      */
    /* frame or from the frame before (it is shared by frames in flight). */
    const VkPipelineStageFlags2 depth_stages = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT
                                             | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    at_vk_cmd_transition_image(command_buffer, target,
                               VK_IMAGE_LAYOUT_UNDEFINED,
                               VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                               VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | depth_stages,
                               VK_ACCESS_2_SHADER_SAMPLED_READ_BIT |
                                   VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                               depth_stages,
                               VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                                   VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);

    VkRenderingAttachmentInfo depth_attachment;
    memset(&depth_attachment, 0, sizeof(depth_attachment));
    depth_attachment.sType                         = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    depth_attachment.imageView                     = target->view;
    depth_attachment.imageLayout                   = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    depth_attachment.loadOp                        = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth_attachment.storeOp                       = VK_ATTACHMENT_STORE_OP_STORE;
    depth_attachment.clearValue.depthStencil.depth = 1.0f;

    VkRenderingInfo rendering_info;
    memset(&rendering_info, 0, sizeof(rendering_info));
    rendering_info.sType             = VK_STRUCTURE_TYPE_RENDERING_INFO;
    rendering_info.renderArea.extent = target->extent;
    rendering_info.layerCount        = 1;
    rendering_info.pDepthAttachment  = &depth_attachment;

    at_renderer_open_stat(renderer, name ? name : "depth", target->extent, true);
    vkCmdBeginRendering(command_buffer, &rendering_info);

    renderer->depth_pass_image = target;
    at_renderer_set_viewport(renderer, target->extent);
    return true;
}

void at_renderer_end_depth_pass(at_renderer *renderer) {
    if (!renderer->frame_started || !renderer->depth_pass_image) {
        fprintf(stderr, "[archtype] at_renderer_end_depth_pass called without a depth pass\n");
        return;
    }

    VkCommandBuffer command_buffer = at_renderer_command_buffer(renderer);
    vkCmdEndRendering(command_buffer);
    at_renderer_close_stat(renderer);

    /* Everything written: shaders can read it now */
    at_vk_cmd_transition_image(command_buffer, renderer->depth_pass_image,
                               VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                               VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT |
                                   VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                               VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                               VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                               VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

    renderer->depth_pass_image = NULL;
}

/* ------------------------------------------------------------------------ */
/* Draw commands                                                             */
/* ------------------------------------------------------------------------ */

void at_renderer_bind_pipeline(at_renderer *renderer, at_pipeline *pipeline) {
    if (!check_recording(renderer, "at_renderer_bind_pipeline") || !pipeline) {
        return;
    }

    vkCmdBindPipeline(at_renderer_command_buffer(renderer), VK_PIPELINE_BIND_POINT_GRAPHICS,
                      pipeline->handle);
    renderer->bound_pipeline = pipeline;

    /* Its sets have their own layouts: build all of them at the next draw */
    mark_all_sets_dirty(renderer);
}

void at_renderer_bind_vertex_buffer(at_renderer *renderer, at_buffer *buffer) {
    if (!check_recording(renderer, "at_renderer_bind_vertex_buffer") || !buffer) {
        return;
    }
    if (buffer->type != AT_BUFFER_VERTEX) {
        fprintf(stderr, "[archtype] at_renderer_bind_vertex_buffer: not a vertex buffer\n");
        return;
    }

    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(at_renderer_command_buffer(renderer), 0, 1,
                           &buffer->buffer.handle, &offset);
}

void at_renderer_bind_index_buffer(at_renderer *renderer, at_buffer *buffer) {
    if (!check_recording(renderer, "at_renderer_bind_index_buffer") || !buffer) {
        return;
    }
    if (buffer->type != AT_BUFFER_INDEX) {
        fprintf(stderr, "[archtype] at_renderer_bind_index_buffer: not an index buffer\n");
        return;
    }

    VkIndexType index_type = buffer->index_type == AT_INDEX_UINT32 ? VK_INDEX_TYPE_UINT32
                                                                   : VK_INDEX_TYPE_UINT16;
    vkCmdBindIndexBuffer(at_renderer_command_buffer(renderer), buffer->buffer.handle, 0,
                         index_type);
    renderer->index_buffer_bound = true;
}

void at_renderer_bind_uniform_buffer(at_renderer *renderer, uint32_t binding,
                                     at_buffer *buffer) {
    bind_uniform_buffer(renderer, 0, binding, buffer, "at_renderer_bind_uniform_buffer");
}

void at_renderer_bind_uniform_buffer_in_set(at_renderer *renderer, uint32_t set,
                                            uint32_t binding, at_buffer *buffer) {
    bind_uniform_buffer(renderer, set, binding, buffer,
                        "at_renderer_bind_uniform_buffer_in_set");
}

void at_renderer_bind_texture(at_renderer *renderer, uint32_t binding, at_texture *texture) {
    bind_texture(renderer, 0, binding, texture, "at_renderer_bind_texture");
}

void at_renderer_bind_texture_in_set(at_renderer *renderer, uint32_t set, uint32_t binding,
                                     at_texture *texture) {
    bind_texture(renderer, set, binding, texture, "at_renderer_bind_texture_in_set");
}

void at_renderer_push_constants(at_renderer *renderer, const void *data, uint32_t size) {
    if (!check_recording(renderer, "at_renderer_push_constants") || !data) {
        return;
    }

    at_pipeline *pipeline = renderer->bound_pipeline;
    if (!pipeline) {
        fprintf(stderr, "[archtype] at_renderer_push_constants needs a bound pipeline\n");
        return;
    }
    if (size == 0 || size > pipeline->push_constant_size || size % 4 != 0) {
        fprintf(stderr, "[archtype] at_renderer_push_constants: size %u does not fit the "
                        "pipeline's push_constant_size (%u)\n",
                size, pipeline->push_constant_size);
        return;
    }

    vkCmdPushConstants(at_renderer_command_buffer(renderer), pipeline->layout,
                       VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                       0, size, data);
}

void at_renderer_draw(at_renderer *renderer, uint32_t vertex_count) {
    if (!prepare_draw(renderer, "at_renderer_draw")) {
        return;
    }

    vkCmdDraw(at_renderer_command_buffer(renderer), vertex_count, 1, 0, 0);
    at_renderer_count_draw(renderer);
}

void at_renderer_draw_indexed(at_renderer *renderer, uint32_t index_count) {
    if (renderer->frame_started && !renderer->index_buffer_bound) {
        fprintf(stderr, "[archtype] at_renderer_draw_indexed needs a bound index buffer\n");
        return;
    }
    if (!prepare_draw(renderer, "at_renderer_draw_indexed")) {
        return;
    }

    vkCmdDrawIndexed(at_renderer_command_buffer(renderer), index_count, 1, 0, 0, 0);
    at_renderer_count_draw(renderer);
}
