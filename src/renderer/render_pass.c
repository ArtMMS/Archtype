/* Render passes (see render_pass.h): named steps of a frame, each drawing */
/* into the screen or a render target, and the stats and debug labels of   */
/* every stretch of drawing into one image.                                */

#include "archtype/renderer/render_pass.h"
#include "archtype/platform/platform.h"
#include "renderer/renderer_internal.h"

#include <stdio.h>
#include <string.h>

/* ------------------------------------------------------------------------ */
/* Passes                                                                    */
/* ------------------------------------------------------------------------ */

static void copy_name(char *out, const char *name) {
    snprintf(out, AT_PASS_NAME_MAX, "%s", name);
}

bool at_renderer_begin_pass(at_renderer *renderer, const at_pass_desc *desc) {
    if (!renderer || !desc) {
        return false;
    }
    if (!renderer->frame_started) {
        fprintf(stderr, "[archtype] at_renderer_begin_pass must be called between "
                        "begin_frame and end_frame\n");
        return false;
    }
    if (renderer->depth_pass_image) {
        fprintf(stderr, "[archtype] at_renderer_begin_pass called during a depth pass\n");
        return false;
    }
    if (renderer->pass_open) {
        fprintf(stderr, "[archtype] A pass was still open: ended before the next one\n");
        at_renderer_end_pass(renderer);
    }

    const char *name = desc->name ? desc->name : "pass";
    bool        keep = desc->load == AT_PASS_KEEP;

    /* Whatever was being drawn into stops here (the screen goes on where it */
    /* stopped later, if a pass keeps it)                                    */
    at_renderer_pause_destination(renderer);

    if (desc->target) {
        copy_name(renderer->target_pass_name, name);
        at_render_target_start(renderer, desc->target, keep);
    } else {
        copy_name(renderer->screen_pass_name, name);
        at_renderer_begin_screen(renderer, !keep); /* Now, so it clears even if */
                                                   /* nothing is drawn          */
    }

    renderer->pass_open = true;
    return true;
}

void at_renderer_end_pass(at_renderer *renderer) {
    if (!renderer || !renderer->pass_open) {
        fprintf(stderr, "[archtype] at_renderer_end_pass called without a pass\n");
        return;
    }
    if (renderer->depth_pass_image) {
        fprintf(stderr, "[archtype] A depth pass was still open at end_pass: closed\n");
        at_renderer_end_depth_pass(renderer);
    }

    if (renderer->target) {
        at_render_target_finish(renderer);
    } else {
        at_renderer_pause_destination(renderer);
    }

    /* Draws outside passes go to the screen, under its own name */
    renderer->pass_open = false;
    copy_name(renderer->screen_pass_name, "screen");
}

/* ------------------------------------------------------------------------ */
/* Stats and debug labels                                                    */
/* ------------------------------------------------------------------------ */

/* Labels need VK_EXT_debug_utils, which is on with validation */
static bool labels_available(const at_renderer *renderer) {
    return renderer->context.validation_enabled && vkCmdBeginDebugUtilsLabelEXT &&
           vkCmdEndDebugUtilsLabelEXT;
}

void at_renderer_open_stat(at_renderer *renderer, const char *name, VkExtent2D extent,
                           bool depth_only) {
    at_renderer_stats *stats = &renderer->stats;

    /* Past the limit, the last entry takes everything */
    if (stats->pass_count < AT_RENDERER_MAX_PASS_STATS) {
        at_pass_stats *entry = &stats->passes[stats->pass_count];
        memset(entry, 0, sizeof(*entry));
        copy_name(entry->name, name);
        entry->width      = extent.width;
        entry->height     = extent.height;
        entry->depth_only = depth_only;
        renderer->stat_index = (int32_t)stats->pass_count++;
    } else {
        renderer->stat_index = AT_RENDERER_MAX_PASS_STATS - 1;
    }

    if (labels_available(renderer) && !renderer->label_open) {
        /* A color per kind: blue for the screen and targets, gray for depth */
        VkDebugUtilsLabelEXT label;
        memset(&label, 0, sizeof(label));
        label.sType      = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT;
        label.pLabelName = name;
        label.color[0]   = depth_only ? 0.5f : 0.3f;
        label.color[1]   = depth_only ? 0.5f : 0.6f;
        label.color[2]   = depth_only ? 0.5f : 1.0f;
        label.color[3]   = 1.0f;
        vkCmdBeginDebugUtilsLabelEXT(at_renderer_command_buffer(renderer), &label);
        renderer->label_open = true;
    }
}

void at_renderer_close_stat(at_renderer *renderer) {
    if (renderer->label_open) {
        vkCmdEndDebugUtilsLabelEXT(at_renderer_command_buffer(renderer));
        renderer->label_open = false;
    }
}

void at_renderer_count_draw(at_renderer *renderer) {
    renderer->stats.draw_calls++;
    if (renderer->stat_index >= 0) {
        renderer->stats.passes[renderer->stat_index].draw_calls++;
    }
}

/* Adds the time since the last frame started, and fills the frame's times */
/* from the last second of them                                            */
static void measure_frame(at_renderer *renderer) {
    double now     = at_platform_get_time();
    double elapsed = renderer->frame_start > 0.0 ? now - renderer->frame_start : 0.0;
    renderer->frame_start = now;

    /* The first frame has nothing to measure; a long pause (a minimized */
    /* window, a breakpoint) would hide the real frame times             */
    if (elapsed > 0.0 && elapsed < 1.0) {
        renderer->frame_times[renderer->frame_time_next] = (float)(elapsed * 1000.0);
        renderer->frame_time_next = (renderer->frame_time_next + 1) % AT_RENDERER_FRAME_HISTORY;
        if (renderer->frame_time_count < AT_RENDERER_FRAME_HISTORY) {
            renderer->frame_time_count++;
        }
        renderer->stats.frame_ms = (float)(elapsed * 1000.0);
    }

    /* From the newest back, until a second is covered */
    float    total = 0.0f;
    float    worst = 0.0f;
    uint32_t count = 0;
    while (count < renderer->frame_time_count && total < 1000.0f) {
        uint32_t index = (renderer->frame_time_next + AT_RENDERER_FRAME_HISTORY - 1 - count) %
                         AT_RENDERER_FRAME_HISTORY;
        float    ms    = renderer->frame_times[index];
        total += ms;
        worst  = ms > worst ? ms : worst;
        count++;
    }
    if (count > 0 && total > 0.0f) {
        renderer->stats.average_ms = total / (float)count;
        renderer->stats.worst_ms   = worst;
        renderer->stats.fps        = (float)count * 1000.0f / total;
    }
}

void at_renderer_reset_stats(at_renderer *renderer) {
    memset(&renderer->stats, 0, sizeof(renderer->stats));
    renderer->stat_index = -1;
    renderer->label_open = false;
    measure_frame(renderer);
}

uint32_t at_renderer_get_frame_times(const at_renderer *renderer, float *ms,
                                     uint32_t max_count) {
    if (!renderer || !ms) {
        return 0;
    }
    uint32_t count = renderer->frame_time_count < max_count ? renderer->frame_time_count
                                                            : max_count;
    /* The newest count of them, oldest first */
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t index = (renderer->frame_time_next + AT_RENDERER_FRAME_HISTORY - count + i) %
                         AT_RENDERER_FRAME_HISTORY;
        ms[i] = renderer->frame_times[index];
    }
    return count;
}

void at_renderer_finish_stats(at_renderer *renderer) {
    renderer->last_stats = renderer->stats;
}

const at_renderer_stats *at_renderer_get_stats(const at_renderer *renderer) {
    return renderer ? &renderer->last_stats : NULL;
}
