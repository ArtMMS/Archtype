#ifndef ARCHTYPE_RENDERER_SKY_H
#define ARCHTYPE_RENDERER_SKY_H

#include "archtype/core/defines.h"
#include "archtype/math/scalar.h"
#include "archtype/math/vec.h"
#include "archtype/renderer/color.h"
#include "archtype/renderer/renderer.h"

AT_EXTERN_C_BEGIN

/*
 * The sky behind a 3D scene (at_renderer3d_set_sky): it fills every pixel
 * that no opaque mesh covers, as if infinitely far away, so it never gets
 * closer when the camera moves, only turns with it. Transparent meshes
 * are drawn over it.
 *
 * Two kinds:
 *
 *   Gradient: colors from the horizon to the top of the sky (zenith), a
 *   ground color below the horizon and an optional sun disk with a glow.
 *   Made by the shader: no textures needed.
 *
 *   Textures: six images, the faces of a cube around the camera (a
 *   "skybox"), in this order: +X, -X, +Y, -Y, +Z, -Z. Packs of skybox
 *   images usually name them right, left, top, bottom, front, back, in
 *   the same order. The world is sampled like an OpenGL or Vulkan
 *   cubemap, so packs made for OpenGL look the same here. Where each
 *   face's image axes point in the world:
 *
 *     +X right:  image right is -Z, image up is +Y
 *     -X left:   image right is +Z, image up is +Y
 *     +Y top:    image right is +X, image up is -Z
 *     -Y bottom: image right is +X, image up is +Z
 *     +Z front:  image right is +X, image up is +Y
 *     -Z back:   image right is -X, image up is +Y
 *
 *   Create the faces as sRGB textures, with AT_TEXTURE_WRAP_CLAMP (so no
 *   lines show at the edges) and without mipmaps. They must stay alive
 *   while the sky is set.
 *
 * Colors are sRGB, like every color of the engine.
 */

typedef enum at_sky_type {
    AT_SKY_NONE = 0, /* No sky: the renderer's clear color shows */
    AT_SKY_GRADIENT,
    AT_SKY_TEXTURES
} at_sky_type;

#define AT_SKY_FACE_COUNT 6

typedef struct at_sky {
    at_sky_type type;

    /* Gradient */
    at_color    zenith;        /* Straight up                                  */
    at_color    horizon;       /* At the horizon                               */
    at_color    ground;        /* Below the horizon                            */
    at_vec3     sun_direction; /* Where the sunlight travels, like an          */
                               /* at_directional_light: the disk is drawn on   */
                               /* the opposite side                            */
    at_color    sun_color;
    float       sun_size;      /* Radius of the disk in radians; 0 = no disk   */
    float       sun_glow;      /* Brightness of the halo around it; 0 = none   */

    /* Textures */
    at_texture *faces[AT_SKY_FACE_COUNT]; /* +X, -X, +Y, -Y, +Z, -Z            */
    at_color    tint;                     /* Multiplies the faces              */

    /* Both */
    float       rotation;      /* Radians around +Y (counter-clockwise from   */
                               /* above), e.g. to turn the stars slowly       */
} at_sky;

/* A clear day: deep blue above, pale near the horizon, a dark ground and */
/* a sun where the 3D renderer's default sun shines from.                 */
static inline at_sky at_sky_make_gradient(void) {
    at_sky sky;
    sky.type          = AT_SKY_GRADIENT;
    sky.zenith        = at_color_rgb(0.24f, 0.47f, 0.83f);
    sky.horizon       = at_color_rgb(0.74f, 0.84f, 0.94f);
    sky.ground        = at_color_rgb(0.30f, 0.29f, 0.27f);
    sky.sun_direction = at_vec3_make(-0.4f, -1.0f, -0.3f);
    sky.sun_color     = at_color_rgb(1.0f, 0.96f, 0.88f);
    sky.sun_size      = at_radians(1.5f);
    sky.sun_glow      = 0.6f;
    for (int i = 0; i < AT_SKY_FACE_COUNT; ++i) {
        sky.faces[i] = NULL;
    }
    sky.tint     = at_color_white();
    sky.rotation = 0.0f;
    return sky;
}

/* A sky of six face textures (+X, -X, +Y, -Y, +Z, -Z; see above). */
static inline at_sky at_sky_make_textures(at_texture *const faces[AT_SKY_FACE_COUNT]) {
    at_sky sky = at_sky_make_gradient();
    sky.type   = AT_SKY_TEXTURES;
    for (int i = 0; i < AT_SKY_FACE_COUNT; ++i) {
        sky.faces[i] = faces[i];
    }
    return sky;
}

AT_EXTERN_C_END

#endif /* ARCHTYPE_RENDERER_SKY_H */