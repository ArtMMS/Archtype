#ifndef ARCHTYPE_RENDERER_STATS_OVERLAY_H
#define ARCHTYPE_RENDERER_STATS_OVERLAY_H

#include "archtype/core/defines.h"
#include "archtype/renderer/font.h"
#include "archtype/renderer/renderer.h"
#include "archtype/renderer/renderer2d.h"

AT_EXTERN_C_BEGIN

/*
 * A ready-made stats panel for the screen's corner: frames per second,
 * frame times, draw calls, the frame's passes and a graph of the last
 * frames (from at_renderer_get_stats, the last finished frame). Drawn by
 * the 2D renderer, with a HUD camera (at_camera2d_make(): the origin at
 * the center of the screen, 1 unit per pixel):
 *
 *   at_renderer2d_begin(r2d, &hud_camera);
 *   at_stats_overlay_draw(r2d, font, renderer, AT_STATS_TOP_RIGHT, AT_STATS_ALL);
 *   at_renderer2d_end(r2d);
 *
 * The graph shows each frame's time as a bar: green up to 16.7 ms (60
 * frames per second), yellow up to 33.3 ms (30), red above, with lines at
 * both. With vsync on, bars sit at the monitor's refresh time; spikes are
 * stutters.
 */

typedef enum at_stats_corner {
    AT_STATS_TOP_LEFT = 0,
    AT_STATS_TOP_RIGHT,
    AT_STATS_BOTTOM_LEFT,
    AT_STATS_BOTTOM_RIGHT
} at_stats_corner;

/* What the panel shows (combine with |). */
typedef enum at_stats_flags {
    AT_STATS_FPS        = 1 << 0, /* Frames per second and frame times          */
    AT_STATS_DRAW_CALLS = 1 << 1, /* Draw calls of the frame                    */
    AT_STATS_PASSES     = 1 << 2, /* Each pass: name, size, draw calls          */
    AT_STATS_GRAPH      = 1 << 3, /* Frame time graph                           */
    AT_STATS_ALL        = 0xF
} at_stats_flags;

/* Draws the panel in a corner of the screen. Only between      */
/* at_renderer2d_begin (with a HUD camera) and at_renderer2d_end, */
/* on the current layer.                                         */
AT_API void at_stats_overlay_draw(at_renderer2d *renderer2d, const at_font *font,
                                  const at_renderer *renderer, at_stats_corner corner,
                                  uint32_t flags);

AT_EXTERN_C_END

#endif /* ARCHTYPE_RENDERER_STATS_OVERLAY_H */
