/* Render targets (see render_target.h): a color image in the screen's format */
/* (so every pipeline can draw into it) and a depth buffer in the screen's    */
/* depth format, begun and ended in the middle of a frame.                    */

#include "archtype/renderer/render_target.h"
#include "renderer/renderer_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------ */
/* Images                                                                    */
/* ------------------------------------------------------------------------ */

static VkFilter to_vk_filter(at_texture_filter filter) {
    return filter == AT_TEXTURE_FILTER_NEAREST ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
}

static VkSamplerAddressMode to_vk_address_mode(at_texture_wrap wrap) {
    switch (wrap) {
        case AT_TEXTURE_WRAP_REPEAT: return VK_SAMPLER_ADDRESS_MODE_REPEAT;
        case AT_TEXTURE_WRAP_MIRROR: return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
        case AT_TEXTURE_WRAP_CLAMP:
        default:                     return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    }
}

static bool create_sampler(at_renderer *renderer, at_render_target *target) {
    VkFilter             filter  = to_vk_filter(target->options.filter);
    VkSamplerAddressMode address = to_vk_address_mode(target->options.wrap);

    VkSamplerCreateInfo info;
    memset(&info, 0, sizeof(info));
    info.sType        = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter    = filter;
    info.minFilter    = filter;
    info.mipmapMode   = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    info.addressModeU = address;
    info.addressModeV = address;
    info.addressModeW = address;
    info.borderColor  = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    info.minLod       = 0.0f;
    info.maxLod       = 0.0f; /* No mipmaps */

    VkResult result = vkCreateSampler(renderer->context.device, &info, NULL,
                                      &target->color->sampler);
    if (result != VK_SUCCESS) {
        AT_VK_LOG_ERROR("vkCreateSampler", result);
        return false;
    }
    return true;
}

/* Fills the color image with the clear color and leaves it readable by */
/* shaders, so it can be drawn before anything was drawn into it        */
static bool clear_color_image(at_renderer *renderer, at_render_target *target) {
    VkCommandBuffer command_buffer = at_vk_upload_begin(&renderer->upload, &renderer->context);
    if (command_buffer == VK_NULL_HANDLE) {
        return false;
    }

    at_vk_image *image = &target->color->image;
    at_vk_cmd_transition_image(command_buffer, image, VK_IMAGE_LAYOUT_UNDEFINED,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               VK_PIPELINE_STAGE_2_NONE, 0,
                               VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                               VK_ACCESS_2_TRANSFER_WRITE_BIT);

    float linear[4];
    at_renderer_linear_color(renderer, target->clear_color, linear);

    VkClearColorValue color;
    memset(&color, 0, sizeof(color));
    memcpy(color.float32, linear, sizeof(linear));

    VkImageSubresourceRange range;
    memset(&range, 0, sizeof(range));
    range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    range.levelCount = 1;
    range.layerCount = 1;
    vkCmdClearColorImage(command_buffer, image->handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                         &color, 1, &range);

    at_vk_cmd_transition_image(command_buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                               VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                               VK_ACCESS_2_TRANSFER_WRITE_BIT,
                               VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                                   VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT,
                               VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    return at_vk_upload_submit(&renderer->upload, &renderer->context);
}

/* Destroys the images and the sampler; the at_texture handle stays */
static void destroy_images(at_renderer *renderer, at_render_target *target) {
    vkDeviceWaitIdle(renderer->context.device); /* The GPU may still use them */

    if (target->color->sampler != VK_NULL_HANDLE) {
        vkDestroySampler(renderer->context.device, target->color->sampler, NULL);
        target->color->sampler = VK_NULL_HANDLE;
    }
    at_vk_image_destroy(&target->color->image, &renderer->allocator, &renderer->context);
    at_vk_image_destroy(&target->depth, &renderer->allocator, &renderer->context);
}

static bool create_images(at_renderer *renderer, at_render_target *target, uint32_t width,
                          uint32_t height) {
    VkPhysicalDeviceLimits *limits = &renderer->context.physical_device_properties.limits;
    if (width == 0 || height == 0 || width > limits->maxImageDimension2D ||
        height > limits->maxImageDimension2D) {
        fprintf(stderr, "[archtype] Invalid render target size %ux%u (1 to %u)\n", width,
                height, limits->maxImageDimension2D);
        return false;
    }

    /* The screen's formats, so every pipeline can draw into it */
    VkFormat           format = renderer->swapchain.format;
    VkFormatProperties properties;
    vkGetPhysicalDeviceFormatProperties(renderer->context.physical_device, format, &properties);
    const VkFormatFeatureFlags needed = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT
                                      | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT
                                      | VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    if ((properties.optimalTilingFeatures & needed) != needed) {
        fprintf(stderr, "[archtype] The GPU can't use the screen's format for render "
                        "targets\n");
        return false;
    }

    bool ok = at_vk_image_create(&target->color->image, &renderer->allocator,
                                 &renderer->context, width, height, format,
                                 VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                     VK_IMAGE_USAGE_SAMPLED_BIT |
                                     VK_IMAGE_USAGE_TRANSFER_DST_BIT)
           && at_vk_image_create(&target->depth, &renderer->allocator, &renderer->context,
                                 width, height, renderer->depth_format,
                                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)
           && create_sampler(renderer, target)
           && clear_color_image(renderer, target);

    if (!ok) {
        fprintf(stderr, "[archtype] Failed to create a %ux%u render target\n", width, height);
        destroy_images(renderer, target);
    }
    return ok;
}

/* ------------------------------------------------------------------------ */
/* Creation and destruction                                                  */
/* ------------------------------------------------------------------------ */

at_render_target *at_render_target_create(at_renderer *renderer, uint32_t width,
                                          uint32_t height, const at_texture_options *options) {
    if (!renderer) {
        return NULL;
    }

    at_render_target *target = (at_render_target *)calloc(1, sizeof(*target));
    at_texture       *color  = (at_texture *)calloc(1, sizeof(*color));
    if (!target || !color) {
        fprintf(stderr, "[archtype] Failed to allocate a render target\n");
        free(target);
        free(color);
        return NULL;
    }

    target->color          = color;
    target->clear_color[3] = 1.0f; /* Opaque black */
    if (options) {
        target->options = *options;
    } else {
        target->options.filter = AT_TEXTURE_FILTER_LINEAR;
        target->options.wrap   = AT_TEXTURE_WRAP_CLAMP;
    }

    if (!create_images(renderer, target, width, height)) {
        free(color);
        free(target);
        return NULL;
    }

    fprintf(stderr, "[archtype] Render target created (%ux%u)\n", width, height);
    return target;
}

void at_render_target_destroy(at_renderer *renderer, at_render_target *target) {
    if (!renderer || !target) {
        return;
    }
    if (renderer->target == target) {
        fprintf(stderr, "[archtype] A render target can't be destroyed while it is begun\n");
        return;
    }
    destroy_images(renderer, target);
    free(target->color);
    free(target);
}

bool at_render_target_resize(at_renderer *renderer, at_render_target *target, uint32_t width,
                             uint32_t height) {
    if (!renderer || !target) {
        return false;
    }
    if (renderer->target == target) {
        fprintf(stderr, "[archtype] A render target can't be resized while it is begun\n");
        return false;
    }

    VkExtent2D extent = target->color->image.extent;
    if (extent.width == width && extent.height == height) {
        return true;
    }
    destroy_images(renderer, target);
    target->depth_ready = false; /* A new depth buffer: nothing to keep yet */
    return create_images(renderer, target, width, height);
}

at_texture *at_render_target_get_texture(const at_render_target *target) {
    return target ? target->color : NULL;
}

void at_render_target_get_size(const at_render_target *target, uint32_t *width,
                               uint32_t *height) {
    VkExtent2D extent = { 0, 0 };
    if (target) {
        extent = target->color->image.extent;
    }
    if (width) {
        *width = extent.width;
    }
    if (height) {
        *height = extent.height;
    }
}

void at_render_target_set_clear_color(at_render_target *target, float r, float g, float b,
                                      float a) {
    if (!target) {
        return;
    }
    target->clear_color[0] = r;
    target->clear_color[1] = g;
    target->clear_color[2] = b;
    target->clear_color[3] = a;
}

/* ------------------------------------------------------------------------ */
/* Drawing into a target                                                     */
/* ------------------------------------------------------------------------ */

/* Macros, not constants: Vulkan's 64-bit flags are variables, which C */
/* doesn't accept in the initializer of another file-scope constant    */
#define k_depth_stages (VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | \
                        VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT)
#define k_depth_access (VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | \
                        VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT)
#define k_color_access (VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | \
                        VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT)

/* Opens the target's rendering: clearing color and depth, or keeping them */
static void begin_rendering(at_renderer *renderer, at_render_target *target, bool clear_color,
                            bool clear_depth) {
    VkCommandBuffer command_buffer = at_renderer_command_buffer(renderer);

    float linear[4];
    at_renderer_linear_color(renderer, target->clear_color, linear);

    VkRenderingAttachmentInfo color;
    memset(&color, 0, sizeof(color));
    color.sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    color.imageView   = target->color->image.view;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp      = clear_color ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
    color.storeOp     = VK_ATTACHMENT_STORE_OP_STORE;
    memcpy(color.clearValue.color.float32, linear, sizeof(linear));

    VkRenderingAttachmentInfo depth;
    memset(&depth, 0, sizeof(depth));
    depth.sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    depth.imageView   = target->depth.view;
    depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    depth.loadOp      = clear_depth ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
    depth.storeOp     = VK_ATTACHMENT_STORE_OP_STORE; /* Kept across pauses and frames */
    depth.clearValue.depthStencil.depth = 1.0f;

    VkRenderingInfo info;
    memset(&info, 0, sizeof(info));
    info.sType                = VK_STRUCTURE_TYPE_RENDERING_INFO;
    info.renderArea.extent    = target->color->image.extent;
    info.layerCount           = 1;
    info.colorAttachmentCount = 1;
    info.pColorAttachments    = &color;
    info.pDepthAttachment     = &depth;

    at_renderer_open_stat(renderer, renderer->target_pass_name, target->color->image.extent,
                          false);
    vkCmdBeginRendering(command_buffer, &info);
    renderer->target_active = true;
    at_renderer_set_viewport(renderer, target->color->image.extent);
}

void at_render_target_start(at_renderer *renderer, at_render_target *target, bool keep) {
    VkCommandBuffer command_buffer = at_renderer_command_buffer(renderer);

    /* Cleared: the old contents don't matter (UNDEFINED). Kept: the color  */
    /* comes from being read by shaders, and the depth buffer from its last */
    /* pass (a new one has nothing to keep: it is cleared). The barriers    */
    /* also wait for shaders still reading the texture, from earlier in the */
    /* frame or from the frame before.                                      */
    bool keep_depth = keep && target->depth_ready;

    at_vk_cmd_transition_image(command_buffer, &target->color->image,
                               keep ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
                                    : VK_IMAGE_LAYOUT_UNDEFINED,
                               VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                               VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                                   VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT |
                                   VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                               VK_ACCESS_2_SHADER_SAMPLED_READ_BIT |
                                   VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                               VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                               k_color_access);
    at_vk_cmd_transition_image(command_buffer, &target->depth,
                               keep_depth ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
                                          : VK_IMAGE_LAYOUT_UNDEFINED,
                               VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                               k_depth_stages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                               k_depth_stages, k_depth_access);

    renderer->target         = target;
    renderer->destination_id = ++renderer->destination_counter;
    begin_rendering(renderer, target, !keep, !keep_depth);
    target->depth_ready = true;
}

void at_render_target_resume(at_renderer *renderer, at_render_target *target) {
    VkCommandBuffer command_buffer = at_renderer_command_buffer(renderer);

    /* What was drawn before the pause must be written before it is read */
    /* and drawn over again                                              */
    at_vk_cmd_transition_image(command_buffer, &target->color->image,
                               VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                               VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                               VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                               VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                               VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, k_color_access);
    at_vk_cmd_transition_image(command_buffer, &target->depth,
                               VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                               VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                               k_depth_stages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                               k_depth_stages, k_depth_access);
    begin_rendering(renderer, target, false, false);
}

void at_render_target_finish(at_renderer *renderer) {
    VkCommandBuffer command_buffer = at_renderer_command_buffer(renderer);
    if (renderer->target_active) {
        vkCmdEndRendering(command_buffer);
        renderer->target_active = false;
        at_renderer_close_stat(renderer);
    }

    /* Everything drawn: shaders can read it now */
    at_vk_cmd_transition_image(command_buffer, &renderer->target->color->image,
                               VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                               VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                               VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                               VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                                   VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT,
                               VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

    renderer->target         = NULL;
    renderer->destination_id = renderer->screen_id;
}

/* ------------------------------------------------------------------------ */
/* Shortcuts: a pass into a target that clears it (render_pass.c)            */
/* ------------------------------------------------------------------------ */

bool at_renderer_begin_target(at_renderer *renderer, at_render_target *target) {
    if (!renderer || !target) {
        return false;
    }
    at_pass_desc desc = at_pass_desc_make("render target", target);
    return at_renderer_begin_pass(renderer, &desc);
}

void at_renderer_end_target(at_renderer *renderer) {
    if (!renderer || !renderer->target) {
        fprintf(stderr, "[archtype] at_renderer_end_target called without a begun target\n");
        return;
    }
    at_renderer_end_pass(renderer);
}
