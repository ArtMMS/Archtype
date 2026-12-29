#ifndef ARCHTYPE_RENDERER_POSTPROCESS_H
#define ARCHTYPE_RENDERER_POSTPROCESS_H

#include "archtype/core/defines.h"
#include "archtype/renderer/color.h"
#include "archtype/renderer/renderer.h"

AT_EXTERN_C_BEGIN

/*
 * Post-processing: effects over a whole finished picture. Draw the scene
 * into a render target, then draw the target's texture onto the screen
 * through the effects (see render_pass.h for the whole frame):
 *
 *   at_postprocess  *effects  = at_postprocess_create(renderer);
 *   at_post_settings settings = at_post_settings_make();
 *   settings.vignette   = 0.4f;
 *   settings.saturation = 0.8f;
 *   ...
 *   at_postprocess_draw(effects, at_render_target_get_texture(scene), &settings);
 *
 * at_postprocess_draw covers the whole image being drawn into (the screen
 * or another render target), stretching the texture over it: keep the
 * scene's target the size of the screen for a sharp picture. Draw the HUD
 * after it, so the effects don't touch the text.
 *
 * Effects, in the order they are applied:
 *   pixel_size  pixelate: blocks of this many source pixels (retro look)
 *   fringe      chromatic aberration: red and blue pulled apart by this
 *               many pixels at the edges, like a cheap lens
 *   exposure    brightness of the light (2 = twice as bright)
 *   contrast    around middle gray: above 1 more, below 1 flatter
 *   saturation  0 = black and white, 1 = as is, above 1 = more vivid
 *   tint        multiplies the colors (sRGB): a color grade
 *   vignette    darkens the corners: 0 none, 1 black corners
 *   fade        mixes the picture with fade_color: 0 none, 1 all of it,
 *               e.g. fade to black between levels
 *
 * at_postprocess_draw binds its own pipeline: bind yours again after it.
 * For an effect of your own, write a pipeline whose vertex shader makes
 * a triangle covering the screen from 3 vertices with no vertex buffer,
 * and whose fragment shader samples the texture.
 */

/* Opaque post-processing handle. */
typedef struct at_postprocess at_postprocess;

typedef struct at_post_settings {
    float    exposure;
    float    contrast;
    float    saturation;
    at_color tint;
    float    vignette;
    float    pixel_size;
    float    fringe;
    at_color fade_color;
    float    fade;
} at_post_settings;

/* No effect: the picture as it is. */
static inline at_post_settings at_post_settings_make(void) {
    at_post_settings settings;
    settings.exposure   = 1.0f;
    settings.contrast   = 1.0f;
    settings.saturation = 1.0f;
    settings.tint       = at_color_white();
    settings.vignette   = 0.0f;
    settings.pixel_size = 1.0f;
    settings.fringe     = 0.0f;
    settings.fade_color = at_color_black();
    settings.fade       = 0.0f;
    return settings;
}

/* Creates the effects' pipeline. Returns NULL on failure. */
AT_API at_postprocess *at_postprocess_create(at_renderer *renderer);

/* Destroys it. Passing NULL is allowed. Waits for the GPU. */
AT_API void at_postprocess_destroy(at_postprocess *postprocess);

/* Draws source over the whole image being drawn into, with settings (NULL */
/* = no effect). Only between at_renderer_begin_frame and end_frame. Never */
/* draw a render target's texture into that same target.                   */
AT_API void at_postprocess_draw(at_postprocess *postprocess, at_texture *source,
                                const at_post_settings *settings);

AT_EXTERN_C_END

#endif /* ARCHTYPE_RENDERER_POSTPROCESS_H */
