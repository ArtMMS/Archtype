#ifndef ARCHTYPE_GLTF_INTERNAL_H
#define ARCHTYPE_GLTF_INTERNAL_H

/* glTF loader internals shared by gltf_loader.c (files, buffers, the scene */
/* and its meshes) and gltf_materials.c (materials and their images). Not   */
/* part of the public API. See model.h for what is supported.               */

#include "archtype/renderer/model.h"

#include <cgltf.h>

/* State of one load */
typedef struct at_gltf_loader {
    at_model_data *data;
    cgltf_data    *gltf;
    const char    *source;  /* File name, for messages                          */
    const char    *folder;  /* The file's folder, ending in '/'; NULL in memory */

    void         **buffer_memory;    /* Per glTF buffer: memory this loader      */
                                     /* allocated for it, or NULL                */
    uint32_t      *image_numbers;    /* Per glTF image: its number in data's     */
                                     /* images (from 1), 0 if not added yet      */
    uint32_t       default_material; /* For primitives without one; UINT32_MAX   */
                                     /* until needed                             */
    uint32_t       part_capacity;
    uint32_t       image_capacity;
} at_gltf_loader;

/* Logs a problem with the file being loaded */
void at_gltf_warn(const at_gltf_loader *loader, const char *format, ...);

/* Decodes a "data:...;base64,..." URI into new memory (free it with free). */
/* false if it is not one, or is malformed.                                  */
bool at_gltf_decode_data_uri(const char *uri, uint8_t **bytes, size_t *size);

/* True if uri is a data: URI */
bool at_gltf_is_data_uri(const char *uri);

/* The loader's folder + uri, with %xx escapes decoded and '\' turned into */
/* '/'. Without a folder (in memory), just the decoded uri. false if it    */
/* doesn't fit.                                                            */
bool at_gltf_resolve_uri(const at_gltf_loader *loader, const char *uri, char *out,
                         size_t out_size);

/* ------------------------------------------------------------------------ */
/* Materials (gltf_materials.c)                                              */
/* ------------------------------------------------------------------------ */

/* Converts every glTF material into data's materials, in the same order */
/* (so a glTF material's index is its index in data). false if out of    */
/* memory.                                                               */
bool at_gltf_convert_materials(at_gltf_loader *loader);

/* Index of the material for primitives without one, added the first time */
/* it is needed. UINT32_MAX if out of memory.                             */
uint32_t at_gltf_default_material(at_gltf_loader *loader);

#endif /* ARCHTYPE_GLTF_INTERNAL_H */
