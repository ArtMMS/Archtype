#ifndef ARCHTYPE_RENDERER_MATERIAL_H
#define ARCHTYPE_RENDERER_MATERIAL_H

#include "archtype/core/defines.h"
#include "archtype/math/vec.h"
#include "archtype/renderer/color.h"
#include "archtype/renderer/renderer.h"

AT_EXTERN_C_BEGIN

/*
 * How a surface looks in the 3D renderer (at_renderer3d_draw_mesh_ex).
 * Start from at_material_make() and change only what you need:
 *
 *   at_material brick    = at_material_make();
 *   brick.base_texture   = brick_color;   (sRGB, with mipmaps)
 *   brick.normal_texture = brick_normal;  (linear, with mipmaps)
 *   brick.uv_scale       = at_vec2_make(4.0f, 2.0f);
 *
 * Colors are sRGB, like every color of the engine. Textures are only
 * referenced: they must stay alive while the material is drawn.
 *
 * Normal maps: textures whose colors are directions, which tilt the
 * surface pixel by pixel so flat faces catch the light like bumpy ones
 * (bricks, scratches, tiles) without more triangles. They are the usual
 * tangent-space normal maps, with green pointing up in the image (the
 * "OpenGL" convention, used by Blender and glTF; maps made for DirectX
 * have green pointing down and look lit from the wrong side). Create them
 * with AT_TEXTURE_COLOR_SPACE_LINEAR: their colors are data, not colors.
 */
typedef struct at_material {
    at_color    base_color;        /* Multiplies the texture; alpha is opacity */
    at_texture *base_texture;      /* NULL: just base_color                    */
    at_texture *normal_texture;    /* NULL: no normal map                      */
    float       normal_strength;   /* How much the normal map tilts the        */
                                   /* surface: 0 = flat, 1 = as drawn, more    */
                                   /* exaggerates it                           */
    at_vec2     uv_scale;          /* Texture repeats (both textures)          */
    at_vec2     uv_offset;         /* Texture shift, in texture sizes          */
    float       specular;          /* Highlight strength, 0 = matte            */
    float       shininess;         /* Highlight size: higher = smaller, sharper */
    at_color    emissive;          /* Light the surface gives off by itself    */
    float       emissive_strength; /* Multiplies emissive                      */
    float       alpha_cutoff;      /* Pixels with less alpha are not drawn     */
                                   /* (holes in fences, leaves); 0 = off       */
    bool        transparent;       /* Blend by alpha, drawn after opaque ones  */
    bool        additive;          /* With transparent: add the color (times   */
                                   /* alpha) to what is behind instead: fire,  */
                                   /* glows, sparks                            */
    bool        double_sided;      /* Draw back faces too (thin surfaces)      */
    bool        unlit;             /* Ignore lights: color + emissive as is    */
    bool        cast_shadows;      /* Cast shadows, when they are on (opaque   */
                                   /* materials without alpha_cutoff only)     */
    bool        wireframe;         /* Only the triangles' edges, in base_color */
                                   /* with no lighting (for debugging; see     */
                                   /* at_renderer3d_set_wireframe)             */
} at_material;

/* White, no textures, normal strength 1, no texture scaling, a soft */
/* highlight, no emission, opaque (not additive), one-sided, lit,    */
/* casting shadows, filled (not wireframe).                          */
static inline at_material at_material_make(void) {
    at_material material;
    material.base_color        = at_color_white();
    material.base_texture      = NULL;
    material.normal_texture    = NULL;
    material.normal_strength   = 1.0f;
    material.uv_scale          = at_vec2_make(1.0f, 1.0f);
    material.uv_offset         = at_vec2_zero();
    material.specular          = 0.3f;
    material.shininess         = 32.0f;
    material.emissive          = at_color_black();
    material.emissive_strength = 1.0f;
    material.alpha_cutoff      = 0.0f;
    material.transparent       = false;
    material.additive          = false;
    material.double_sided      = false;
    material.unlit             = false;
    material.cast_shadows      = true;
    material.wireframe         = false;
    return material;
}

AT_EXTERN_C_END

#endif /* ARCHTYPE_RENDERER_MATERIAL_H */
