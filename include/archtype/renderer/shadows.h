#ifndef ARCHTYPE_RENDERER_SHADOWS_H
#define ARCHTYPE_RENDERER_SHADOWS_H

#include "archtype/core/defines.h"

AT_EXTERN_C_BEGIN

/*
 * Shadows of the 3D renderer (at_renderer3d_set_shadows): cast by the
 * first directional light of each pass that has cast_shadows (the sun),
 * on everything around the camera up to distance.
 *
 * How they work (shadow mapping): before the scene, the meshes are drawn
 * as seen from the light into a depth image, the shadow map. Then each
 * pixel of the scene looks up where it falls on that image: if something
 * is closer to the light there, the pixel is in shadow. Several looks
 * around it are averaged (PCF), so the edges of shadows are soft.
 *
 * What casts: opaque meshes whose material has cast_shadows (the default).
 * Transparent meshes and meshes with alpha_cutoff don't cast, for now.
 *
 * Tuning:
 *   - distance: shadows only reach this far from the camera, fading out
 *     at the end. Shorter gives sharper shadows: the shadow map covers a
 *     smaller area with the same pixels.
 *   - resolution: pixels per side of the shadow map. More is sharper and
 *     uses more memory (2048: 16 MB) and time.
 *   - softness: how many shadow map pixels around each look are averaged:
 *     0 = hard edges, 1 = 3 x 3, 2 = 5 x 5 (softest, slowest).
 *   - depth_bias, slope_bias and normal_bias push the comparison a bit
 *     away from the surface. Too little: stripes or dots of shadow on lit
 *     surfaces ("shadow acne"). Too much: shadows come off the objects
 *     that cast them ("peter panning"). The defaults suit most scenes.
 */
typedef struct at_shadow_settings {
    bool     enabled;
    float    distance;    /* World units from the camera (default 40)              */
    uint32_t resolution;  /* 256 to 8192 (default 2048)                            */
    uint32_t softness;    /* 0, 1 or 2 (default 1)                                 */
    float    strength;    /* 0 = no shadows, 1 = no direct light in them (default) */
    float    depth_bias;  /* Constant, in depth steps (default 1.5)                */
    float    slope_bias;  /* More on surfaces at an angle to the light (2.0)       */
    float    normal_bias; /* Shadow map pixels along the normal (default 1.0)      */
} at_shadow_settings;

/* Shadows on, with the defaults above. */
static inline at_shadow_settings at_shadow_settings_make(void) {
    at_shadow_settings settings;
    settings.enabled     = true;
    settings.distance    = 40.0f;
    settings.resolution  = 2048;
    settings.softness    = 1;
    settings.strength    = 1.0f;
    settings.depth_bias  = 1.5f;
    settings.slope_bias  = 2.0f;
    settings.normal_bias = 1.0f;
    return settings;
}

AT_EXTERN_C_END

#endif /* ARCHTYPE_RENDERER_SHADOWS_H */
