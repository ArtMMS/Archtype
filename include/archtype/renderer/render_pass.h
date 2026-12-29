#ifndef ARCHTYPE_RENDERER_RENDER_PASS_H
#define ARCHTYPE_RENDERER_RENDER_PASS_H

#include "archtype/core/defines.h"
#include "archtype/renderer/render_target.h"
#include "archtype/renderer/renderer.h"

AT_EXTERN_C_BEGIN

/*
 * Render passes: a frame organized as named steps, each drawing into one
 * destination (the screen or a render target):
 *
 *   if (at_renderer_begin_frame(renderer)) {
 *       at_pass_desc scene = at_pass_desc_make("scene", scene_target);
 *       at_renderer_begin_pass(renderer, &scene);        (clears the target)
 *       ...3D...
 *       at_renderer_end_pass(renderer);
 *
 *       at_pass_desc post = at_pass_desc_make("post", NULL);  (the screen)
 *       at_renderer_begin_pass(renderer, &post);
 *       at_postprocess_draw(effects, at_render_target_get_texture(scene_target),
 *                           &settings);
 *       at_renderer_end_pass(renderer);
 *
 *       at_pass_desc hud = at_pass_desc_make("hud", NULL);
 *       hud.load         = AT_PASS_KEEP;                 (over the picture)
 *       at_renderer_begin_pass(renderer, &hud);
 *       ...2D...
 *       at_renderer_end_pass(renderer);
 *       at_renderer_end_frame(renderer);
 *   }
 *
 * Passes are optional: draws outside any pass go to the screen, which is
 * cleared before the first of them, as always. at_renderer_begin_target
 * and at_renderer_end_target (render_target.h) are a pass into a target
 * that clears it.
 *
 * Each pass begins clearing its destination to its clear color (the
 * renderer's for the screen, the target's for a target), or keeping what
 * is there (AT_PASS_KEEP): what was drawn into the screen earlier in the
 * frame, or a target's last picture, e.g. to draw on top of it over many
 * frames. The screen starts each frame empty, so a first pass into it
 * always clears it.
 *
 * at_renderer_get_stats lists the passes of the last frame, including the
 * shadow map and the parts of the frame drawn outside any pass, and how
 * long frames take (see stats_overlay.h to show them on screen). With
 * validation on, each pass is also labeled with its name for graphics
 * debuggers such as RenderDoc.
 */

/* How a pass begins. */
typedef enum at_pass_load {
    AT_PASS_CLEAR = 0, /* Clear color and depth (default)                   */
    AT_PASS_KEEP       /* Draw over what is there (depth too, if it has any) */
} at_pass_load;

typedef struct at_pass_desc {
    const char       *name;   /* For the stats and debuggers; NULL: "pass" (copied) */
    at_render_target *target; /* NULL: the screen                                   */
    at_pass_load      load;
} at_pass_desc;

/* A pass named name into target (NULL: the screen) that clears it. */
static inline at_pass_desc at_pass_desc_make(const char *name, at_render_target *target) {
    at_pass_desc desc;
    desc.name   = name;
    desc.target = target;
    desc.load   = AT_PASS_CLEAR;
    return desc;
}

/* Starts a pass: draws go to its destination until at_renderer_end_pass.  */
/* Only between begin_frame and end_frame, one pass at a time (a pass left */
/* open is ended, with a warning). Returns false on misuse.                */
AT_API bool at_renderer_begin_pass(at_renderer *renderer, const at_pass_desc *desc);

/* Ends the pass. A target's texture is ready to be drawn after it; later */
/* draws outside passes go to the screen.                                 */
AT_API void at_renderer_end_pass(at_renderer *renderer);

/* ------------------------------------------------------------------------ */
/* Stats                                                                     */
/* ------------------------------------------------------------------------ */

#define AT_RENDERER_MAX_PASS_STATS 32 /* More passes in a frame share the last */
#define AT_PASS_NAME_MAX           32

/* One stretch of drawing into one image. A pass paused by a shadow map */
/* shows up again after it.                                             */
typedef struct at_pass_stats {
    char     name[AT_PASS_NAME_MAX]; /* The pass's, "screen" outside passes, */
                                     /* or "shadow map"                      */
    uint32_t width;                  /* Of the image drawn into             */
    uint32_t height;
    uint32_t draw_calls;
    bool     depth_only;             /* Shadow maps                         */
} at_pass_stats;

typedef struct at_renderer_stats {
    uint32_t      draw_calls; /* The whole frame */
    uint32_t      pass_count;
    at_pass_stats passes[AT_RENDERER_MAX_PASS_STATS];

    /* Time, from the start of one frame to the start of the next (so it */
    /* includes waiting for vsync: with vsync on, about 16.7 ms at 60 Hz) */
    float         frame_ms;   /* This frame                               */
    float         average_ms; /* Average over the last second             */
    float         worst_ms;   /* Slowest frame of the last second         */
    float         fps;        /* Frames in the last second                */
} at_renderer_stats;

/* What the last finished frame did (all zero before the first one). */
AT_API const at_renderer_stats *at_renderer_get_stats(const at_renderer *renderer);

#define AT_RENDERER_FRAME_HISTORY 240 /* Frame times kept */

/* Copies the times of the last frames (milliseconds, as frame_ms), oldest */
/* first, up to max_count. Returns how many were copied. Pauses longer     */
/* than a second (a minimized window) are left out.                        */
AT_API uint32_t at_renderer_get_frame_times(const at_renderer *renderer, float *ms,
                                            uint32_t max_count);

AT_EXTERN_C_END

#endif /* ARCHTYPE_RENDERER_RENDER_PASS_H */
