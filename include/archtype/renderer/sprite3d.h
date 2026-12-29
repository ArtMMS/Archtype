#ifndef ARCHTYPE_RENDERER_SPRITE3D_H
#define ARCHTYPE_RENDERER_SPRITE3D_H

#include "archtype/core/defines.h"
#include "archtype/math/mat4.h"
#include "archtype/math/rect.h"
#include "archtype/math/vec.h"
#include "archtype/renderer/material.h"

AT_EXTERN_C_BEGIN

/*
 * Flat images inside the 3D world, drawn by the 3D renderer
 * (at_renderer3d_draw_billboard and at_renderer3d_draw_sprite):
 *
 *   at_billboard  turns to face the camera every frame: trees and grass seen
 *                 from far away, particles (fire, smoke, sparks), pickups,
 *                 characters in the style of old 3D games.
 *   at_sprite3d   stays where it is put, like a sheet of paper: posters,
 *                 decals on walls, signs, leaves, flat 2D characters in a
 *                 3D level.
 *
 * Both work like the 2D renderer's sprites: a source rectangle picks a
 * part of the texture (a frame of a sprite sheet or a region of an atlas),
 * the origin is the point placed at the position, and they can be flipped.
 *
 * They also carry a whole at_material, so they are lit, sorted and
 * blended like meshes. material.base_texture is the image and
 * material.base_color tints it; uv_scale and uv_offset are replaced by the
 * source rectangle. The defaults suit images with transparent pixels
 * (pixel art, foliage): alpha_cutoff 0.5 cuts them out, so they hide each
 * other correctly in any order. For soft edges (smoke, glows) use
 * transparent (and additive for fire and light) instead.
 *
 * Billboards and sprites don't cast shadows by default: shadows ignore
 * alpha_cutoff (they would be solid rectangles), and a billboard's shadow
 * would turn with the camera.
 */

/* How a billboard turns toward the camera. */
typedef enum at_billboard_mode {
    AT_BILLBOARD_FACE_CAMERA = 0, /* Always flat to the screen: particles,  */
                                  /* glows, icons (default)                 */
    AT_BILLBOARD_UPRIGHT          /* Turns only around the vertical axis,   */
                                  /* staying upright: trees, characters,    */
                                  /* things standing on the ground          */
} at_billboard_mode;

typedef struct at_billboard {
    at_vec3           position; /* World position of the origin point           */
    at_vec2           size;     /* World units. (0, 0): 1 unit tall, as wide as */
                                /* the source's shape; one 0: from the other    */
    at_vec2           origin;   /* Point of the image placed at position, from  */
                                /* 0 to 1: (0.5, 0.5) center (default), (0.5,   */
                                /* 0) bottom center, e.g. a tree's trunk        */
    float             rotation; /* Radians, counter-clockwise on screen (only   */
                                /* AT_BILLBOARD_FACE_CAMERA: spinning sparks)   */
    at_billboard_mode mode;
    at_rect           source;   /* Texels from the image's top-left; empty =    */
                                /* the whole texture                            */
    bool              flip_x;
    bool              flip_y;
    at_material       material; /* See above                                    */
} at_billboard;

typedef struct at_sprite3d {
    at_mat4     transform; /* Places the sprite: it lies on its own XY plane,  */
                           /* facing +Z, the image upright along +Y            */
    at_vec2     size;      /* Units of that plane, before transform; (0, 0):   */
                           /* 1 tall, as wide as the source's shape            */
    at_vec2     origin;    /* Point of the image at the plane's origin, 0 to 1 */
    at_rect     source;    /* Texels from the image's top-left; empty = whole  */
    bool        flip_x;
    bool        flip_y;
    at_material material;  /* See above                                        */
} at_sprite3d;

/* Image cut out by alpha_cutoff 0.5, lit, no highlight, no shadow. */
static inline at_material at_sprite_material_make(at_texture *texture) {
    at_material material  = at_material_make();
    material.base_texture = texture;
    material.alpha_cutoff = 0.5f;
    material.specular     = 0.0f;
    material.cast_shadows = false;
    return material;
}

/* A billboard of the whole texture at position, facing the camera: 1 unit */
/* tall, centered, not rotated or flipped, with at_sprite_material_make.   */
static inline at_billboard at_billboard_make(at_texture *texture, at_vec3 position) {
    at_billboard billboard;
    billboard.position = position;
    billboard.size     = at_vec2_zero();
    billboard.origin   = at_vec2_make(0.5f, 0.5f);
    billboard.rotation = 0.0f;
    billboard.mode     = AT_BILLBOARD_FACE_CAMERA;
    billboard.source   = at_rect_make(0.0f, 0.0f, 0.0f, 0.0f);
    billboard.flip_x   = false;
    billboard.flip_y   = false;
    billboard.material = at_sprite_material_make(texture);
    return billboard;
}

/* A sprite of the whole texture placed by transform: 1 unit tall, centered, */
/* seen from both sides (double_sided), with at_sprite_material_make.        */
static inline at_sprite3d at_sprite3d_make(at_texture *texture, at_mat4 transform) {
    at_sprite3d sprite;
    sprite.transform             = transform;
    sprite.size                  = at_vec2_zero();
    sprite.origin                = at_vec2_make(0.5f, 0.5f);
    sprite.source                = at_rect_make(0.0f, 0.0f, 0.0f, 0.0f);
    sprite.flip_x                = false;
    sprite.flip_y                = false;
    sprite.material              = at_sprite_material_make(texture);
    sprite.material.double_sided = true;
    return sprite;
}

AT_EXTERN_C_END

#endif /* ARCHTYPE_RENDERER_SPRITE3D_H */
