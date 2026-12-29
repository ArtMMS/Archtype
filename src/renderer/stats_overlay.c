/* The stats panel (see stats_overlay.h), drawn with the public 2D API. */

#include "archtype/renderer/stats_overlay.h"
#include "archtype/renderer/render_pass.h"

#include <stdio.h>

#define GRAPH_FRAMES   120     /* Bars in the graph             */
#define GRAPH_HEIGHT   48.0f   /* Pixels for GRAPH_MAX_MS       */
#define GRAPH_MAX_MS   50.0f   /* Taller frames are cut off     */
#define PANEL_MARGIN   8.0f
#define PANEL_PADDING  8.0f
#define TEXT_SCALE     2.0f

static at_color bar_color(float ms) {
    if (ms <= 1000.0f / 60.0f + 0.5f) {
        return at_color_rgb(0.35f, 0.85f, 0.4f);
    }
    if (ms <= 1000.0f / 30.0f + 0.5f) {
        return at_color_rgb(0.95f, 0.8f, 0.25f);
    }
    return at_color_rgb(0.95f, 0.3f, 0.25f);
}

void at_stats_overlay_draw(at_renderer2d *renderer2d, const at_font *font,
                           const at_renderer *renderer, at_stats_corner corner,
                           uint32_t flags) {
    if (!renderer2d || !font || !renderer) {
        return;
    }

    const at_renderer_stats *stats = at_renderer_get_stats(renderer);

    /* 1. The text */
    char   text[2048];
    size_t used = 0;
    text[0]     = '\0';

    if (flags & AT_STATS_FPS) {
        used += (size_t)snprintf(text + used, sizeof(text) - used,
                                 "%.0f FPS   %.2f ms (worst %.2f)\n", (double)stats->fps,
                                 (double)stats->average_ms, (double)stats->worst_ms);
    }
    if ((flags & AT_STATS_DRAW_CALLS) && used < sizeof(text)) {
        used += (size_t)snprintf(text + used, sizeof(text) - used, "%u draw calls, %u passes\n",
                                 (unsigned)stats->draw_calls, (unsigned)stats->pass_count);
    }
    if (flags & AT_STATS_PASSES) {
        for (uint32_t i = 0; i < stats->pass_count && used + 80 < sizeof(text); ++i) {
            const at_pass_stats *pass = &stats->passes[i];
            used += (size_t)snprintf(text + used, sizeof(text) - used,
                                     "  %-12s %4ux%-4u %4u%s\n", pass->name,
                                     (unsigned)pass->width, (unsigned)pass->height,
                                     (unsigned)pass->draw_calls, pass->depth_only ? " D" : "");
        }
    }
    if (used > 0 && text[used - 1] == '\n') {
        text[--used] = '\0'; /* No empty line at the bottom */
    }

    /* 2. The panel's size: the text, and the graph under it */
    at_vec2 text_size = used > 0 ? at_font_measure(font, text, TEXT_SCALE) : at_vec2_zero();
    float   graph_w   = (flags & AT_STATS_GRAPH) ? (float)GRAPH_FRAMES * 2.0f : 0.0f;
    float   graph_h   = (flags & AT_STATS_GRAPH) ? GRAPH_HEIGHT : 0.0f;
    float   gap       = used > 0 && graph_h > 0.0f ? PANEL_PADDING : 0.0f;
    float   inner_w   = text_size.x > graph_w ? text_size.x : graph_w;
    float   inner_h   = text_size.y + gap + graph_h;
    if (inner_w <= 0.0f || inner_h <= 0.0f) {
        return;
    }
    at_vec2 box = at_vec2_make(inner_w + 2.0f * PANEL_PADDING, inner_h + 2.0f * PANEL_PADDING);

    /* 3. Where it goes: the HUD camera has the origin at the center of */
    /*    the screen, +Y up                                             */
    uint32_t width  = 0;
    uint32_t height = 0;
    at_renderer_get_size(renderer, &width, &height);
    float half_w = (float)width * 0.5f;
    float half_h = (float)height * 0.5f;

    bool  right = corner == AT_STATS_TOP_RIGHT || corner == AT_STATS_BOTTOM_RIGHT;
    bool  top   = corner == AT_STATS_TOP_LEFT || corner == AT_STATS_TOP_RIGHT;
    float left  = right ? half_w - PANEL_MARGIN - box.x : -half_w + PANEL_MARGIN;
    float upper = top ? half_h - PANEL_MARGIN : -half_h + PANEL_MARGIN + box.y;

    at_renderer2d_draw_rect(renderer2d, at_vec2_make(left + box.x * 0.5f, upper - box.y * 0.5f),
                            box, 0.0f, at_color_rgba(0.0f, 0.0f, 0.0f, 0.6f));

    float x = left + PANEL_PADDING;
    float y = upper - PANEL_PADDING;
    if (used > 0) {
        at_renderer2d_draw_text(renderer2d, font, text, at_vec2_make(x, y), TEXT_SCALE,
                                at_color_white());
        y -= text_size.y + gap;
    }

    /* 4. The graph: one bar per frame, newest on the right */
    if (flags & AT_STATS_GRAPH) {
        float bottom = y - graph_h;
        float times[GRAPH_FRAMES];
        uint32_t count = at_renderer_get_frame_times(renderer, times, GRAPH_FRAMES);

        float first = x + graph_w - (float)count * 2.0f;
        for (uint32_t i = 0; i < count; ++i) {
            float ms = times[i] < GRAPH_MAX_MS ? times[i] : GRAPH_MAX_MS;
            float h  = ms / GRAPH_MAX_MS * graph_h;
            if (h < 1.0f) {
                h = 1.0f;
            }
            at_renderer2d_draw_rect(renderer2d,
                                    at_vec2_make(first + (float)i * 2.0f + 1.0f, bottom + h * 0.5f),
                                    at_vec2_make(2.0f, h), 0.0f, bar_color(times[i]));
        }

        /* Lines at 60 and 30 frames per second */
        const float marks[2] = { 1000.0f / 60.0f, 1000.0f / 30.0f };
        for (int i = 0; i < 2; ++i) {
            float line_y = bottom + marks[i] / GRAPH_MAX_MS * graph_h;
            at_renderer2d_draw_line(renderer2d, at_vec2_make(x, line_y),
                                    at_vec2_make(x + graph_w, line_y), 1.0f,
                                    at_color_rgba(1.0f, 1.0f, 1.0f, 0.35f));
        }
    }
}
