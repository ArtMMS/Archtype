#ifndef ARCHTYPE_RENDERER_MODEL_H
#define ARCHTYPE_RENDERER_MODEL_H

#include "archtype/core/defines.h"
#include "archtype/math/mat4.h"
#include "archtype/math/vec.h"
#include "archtype/renderer/material.h"
#include "archtype/renderer/mesh.h"
#include "archtype/renderer/renderer.h"
#include "archtype/renderer/renderer3d.h"
#include "archtype/renderer/texture.h"

AT_EXTERN_C_BEGIN

/*
 * 3D models loaded from files: one or more meshes ("parts"), each with a
 * material. Supported formats: Wavefront OBJ (with its MTL materials) and
 * glTF 2.0 (.gltf and .glb).
 *
 * There are two levels, like meshes:
 *
 *   at_model_data  the file's contents on the CPU: meshes, materials and
 *                  the paths of their textures. No GPU needed, so it can be
 *                  inspected, changed or tested.
 *   at_model       ready to draw: meshes on the GPU and the textures loaded.
 *
 * Usage:
 *
 *   at_model *crate = at_model_load(renderer, "models/crate.obj");
 *   ...
 *   at_renderer3d_begin(r3d, &camera);
 *   at_model_draw(r3d, crate, at_transform_to_mat4(transform));
 *   at_renderer3d_end(r3d);
 *   ...
 *   at_model_destroy(renderer, crate);
 *
 * OBJ files:
 *   - Read: v, vt, vn, f (v, v/vt, v//vn and v/vt/vn, negative indices
 *     too; faces with more than 3 corners are split into triangles), o, g,
 *     usemtl and mtllib. Everything else (s, l, p, ...) is ignored.
 *   - Each object, group or material change starts a new part. Corners
 *     that repeat the same position, UV and normal become one vertex.
 *   - Faces must be counter-clockwise seen from the front (the OBJ
 *     standard, and what Blender exports).
 *   - Texture coordinates are flipped (v = 1 - v): OBJ puts (0, 0) at the
 *     bottom-left of the image, the engine at the top-left.
 *   - Parts without normals get smooth ones (at_mesh_data_compute_normals);
 *     every part gets tangents (at_mesh_data_compute_tangents).
 *
 * MTL materials (converted to at_material):
 *   Kd -> base_color   Ks -> specular (average)   Ns -> shininess
 *   Ke -> emissive     d / Tr -> alpha (below 1 makes it transparent)
 *   map_Kd -> base texture   map_Bump, bump, norm -> normal texture
 *   Kd and Ke are linear in MTL files (as Blender writes them), so they are
 *   converted to sRGB, the space of every engine color. Texture options
 *   (-s, -o, -bm, ...) are skipped.
 *
 * glTF files (.gltf with its .bin and images, or a single .glb):
 *   - Buffers and images can be separate files, data: URIs (base64) or,
 *     in .glb files, stored inside the file.
 *   - The default scene is read (or the first one, or every root node).
 *     Each node's transform, with its parents', is applied to the vertices
 *     of its mesh: the model comes out flat, as parts already in place. A
 *     mesh used by several nodes becomes several parts.
 *   - Each primitive becomes a part. Triangles, triangle strips and
 *     triangle fans are read; points and lines are skipped. Read
 *     attributes: POSITION, NORMAL, TANGENT and TEXCOORD_0 (any component
 *     type, also with KHR_mesh_quantization). Missing normals or tangents
 *     are computed, as for OBJ. Vertex colors, skins, morph targets,
 *     animations, cameras and lights are ignored for now.
 *   - glTF uses the engine's conventions (right-handed, +Y up, texture
 *     (0, 0) at the top-left), so nothing is flipped.
 *   - Meshes compressed with Draco or meshopt can't be read.
 *
 * glTF materials (metallic-roughness, converted to at_material):
 *   baseColorFactor -> base_color (linear in glTF, converted to sRGB)
 *   baseColorTexture -> base texture   normalTexture (scale) -> normal map
 *   emissiveFactor (KHR_materials_emissive_strength) -> emissive, unless
 *   there is an emissive texture, which isn't supported yet (the whole
 *   surface would glow)
 *   alphaMode MASK -> alpha_cutoff     BLEND -> transparent
 *   doubleSided -> double_sided        KHR_materials_unlit -> unlit
 *   roughness and metallic -> specular and shininess, roughly: smoother
 *   surfaces get smaller, stronger highlights
 *   KHR_texture_transform (of the base texture) -> uv_scale and uv_offset
 *   Texture samplers set the wrap and filter. Metallic-roughness and
 *   occlusion textures are ignored (the 3D renderer isn't PBR).
 *
 * Paths: mtllib, buffer and texture paths are relative to the file that
 * names them. A relative model path is resolved from the executable's
 * folder, like every asset.
 */

#define AT_MODEL_NAME_MAX 64
#define AT_MODEL_PATH_MAX 512

/* ------------------------------------------------------------------------ */
/* Model data (CPU)                                                          */
/* ------------------------------------------------------------------------ */

/* An image file stored inside the model file (.glb, or a data: URI): its */
/* bytes, still encoded (PNG, JPG...).                                     */
typedef struct at_model_image_data {
    uint8_t *bytes;
    size_t   size;
} at_model_image_data;

/* Each texture comes from a file (its path) or from an image stored in the */
/* model file (its image number: images[image - 1]). Zero-initialized, a    */
/* material has no textures, and they repeat with linear filtering.         */
typedef struct at_model_material_data {
    char              name[AT_MODEL_NAME_MAX];
    at_material       material;  /* The textures are NULL: see below    */
    char              base_texture_path[AT_MODEL_PATH_MAX];   /* "" if none */
    char              normal_texture_path[AT_MODEL_PATH_MAX]; /* "" if none */
    uint32_t          base_texture_image;   /* From 1; 0: use the path      */
    uint32_t          normal_texture_image; /* From 1; 0: use the path      */
    at_texture_wrap   base_texture_wrap;
    at_texture_wrap   normal_texture_wrap;
    at_texture_filter base_texture_filter;
    at_texture_filter normal_texture_filter;
} at_model_material_data;

typedef struct at_model_part_data {
    char         name[AT_MODEL_NAME_MAX]; /* Object or group name, may be "" */
    at_mesh_data mesh;
    uint32_t     material;                /* Index into materials           */
} at_model_part_data;

typedef struct at_model_data {
    at_model_part_data     *parts;
    uint32_t                part_count;
    at_model_material_data *materials; /* Parts without a known material use */
    uint32_t                material_count; /* one named "default"            */
    at_model_image_data    *images;    /* Images stored in the file (glTF)   */
    uint32_t                image_count;
} at_model_data;

/* Loads an OBJ file and the MTL files it names. Returns false (logging */
/* why, with the line number) on failure, or if it has no faces. Free   */
/* the result with at_model_data_free.                                  */
AT_API bool at_model_data_load_obj(at_model_data *data, const char *path);

/* The same from text in memory: an OBJ and, optionally, the MTL it uses  */
/* (mtl may be NULL; mtllib lines are then ignored). Texture paths are    */
/* kept as written.                                                       */
AT_API bool at_model_data_parse_obj(at_model_data *data, const char *obj, size_t obj_size,
                                    const char *mtl, size_t mtl_size);

/* Loads a glTF file (.gltf or .glb) and the buffers it names. Returns   */
/* false (logging why) on failure, or if its scene has no triangles. Free */
/* the result with at_model_data_free.                                    */
AT_API bool at_model_data_load_gltf(at_model_data *data, const char *path);

/* The same from a file in memory (.gltf text or .glb bytes). Its buffers */
/* must be inside it (data: URIs or the .glb's own); image file paths are */
/* kept as written.                                                       */
AT_API bool at_model_data_parse_gltf(at_model_data *data, const void *file, size_t size);

/* Frees the data. Passing NULL or data that failed to load is allowed. */
AT_API void at_model_data_free(at_model_data *data);

/* ------------------------------------------------------------------------ */
/* Model (GPU)                                                               */
/* ------------------------------------------------------------------------ */

/* Opaque model handle. */
typedef struct at_model at_model;

/* Loads a model file, by its extension: .obj, .gltf or .glb. Returns  */
/* NULL on failure.                                                    */
AT_API at_model *at_model_load(at_renderer *renderer, const char *path);

/* Creates a model from data, loading its textures with mipmaps, each    */
/* file or stored image once: base textures in sRGB, normal maps linear.  */
/* A texture that fails to load is left out, with a warning. The data can */
/* be freed afterwards. Returns NULL on failure.                          */
AT_API at_model *at_model_create(at_renderer *renderer, const at_model_data *data);

/* Destroys the model, its meshes and its textures. Passing NULL is   */
/* allowed. Waits for the GPU, so avoid calling it every frame.        */
AT_API void at_model_destroy(at_renderer *renderer, at_model *model);

/* Draws every part, placed in the world by transform. Only valid between */
/* at_renderer3d_begin and at_renderer3d_end.                             */
AT_API void at_model_draw(at_renderer3d *renderer3d, const at_model *model, at_mat4 transform);

AT_API uint32_t at_model_get_part_count(const at_model *model);
AT_API uint32_t at_model_get_material_count(const at_model *model);
AT_API uint32_t at_model_get_triangle_count(const at_model *model);

/* A material of the model, to change it (e.g. its color or texture).  */
/* NULL if index is out of range. Textures set here are not destroyed  */
/* with the model.                                                     */
AT_API at_material *at_model_get_material(at_model *model, uint32_t index);

/* Box around every vertex, in the model's own space. */
AT_API void at_model_get_bounds(const at_model *model, at_vec3 *min, at_vec3 *max);

AT_EXTERN_C_END

#endif /* ARCHTYPE_RENDERER_MODEL_H */
