/*
 * glTF 2.0 loader (see model.h for what is supported): reads the file with
 * cgltf, loads its buffers, walks the scene and turns each primitive of
 * each node into a part, already placed by the node's transform. The
 * materials and their images are in gltf_materials.c.
 */

#include "renderer/gltf_internal.h"

#include "archtype/renderer/mesh_utils.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/file.h"

/* Deeper node trees are cut off (files don't have them; loops would) */
#define GLTF_MAX_NODE_DEPTH 128

/* ------------------------------------------------------------------------ */
/* Helpers                                                                   */
/* ------------------------------------------------------------------------ */

void at_gltf_warn(const at_gltf_loader *loader, const char *format, ...) {
    va_list args;
    va_start(args, format);
    fprintf(stderr, "[archtype] glTF %s: ", loader->source);
    vfprintf(stderr, format, args);
    fprintf(stderr, "\n");
    va_end(args);
}

static const char *result_text(cgltf_result result) {
    switch (result) {
        case cgltf_result_success:         return "success";
        case cgltf_result_data_too_short:  return "the file is cut short";
        case cgltf_result_unknown_format:  return "not a glTF file";
        case cgltf_result_invalid_json:    return "invalid JSON";
        case cgltf_result_invalid_gltf:    return "invalid glTF";
        case cgltf_result_invalid_options: return "invalid options";
        case cgltf_result_file_not_found:  return "file not found";
        case cgltf_result_io_error:        return "could not read a file";
        case cgltf_result_out_of_memory:   return "out of memory";
        case cgltf_result_legacy_gltf:     return "glTF 1.0 is not supported (only 2.0)";
        default:                           return "unknown error";
    }
}

static bool starts_with(const char *text, const char *prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

/* Length of the folder of a path, with its last slash */
static size_t folder_length(const char *path) {
    size_t length = 0;
    for (size_t i = 0; path[i]; ++i) {
        if (path[i] == '/' || path[i] == '\\') {
            length = i + 1;
        }
    }
    return length;
}

static bool is_absolute(const char *path) {
    if (path[0] == '/' || path[0] == '\\') {
        return true;
    }
    return ((path[0] >= 'A' && path[0] <= 'Z') || (path[0] >= 'a' && path[0] <= 'z'))
        && path[1] == ':';
}

static int hex_value(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

bool at_gltf_is_data_uri(const char *uri) {
    return uri && starts_with(uri, "data:");
}

bool at_gltf_resolve_uri(const at_gltf_loader *loader, const char *uri, char *out,
                         size_t out_size) {
    /* Decode %xx escapes (e.g. %20 for spaces) */
    char   decoded[AT_MODEL_PATH_MAX];
    size_t length = 0;
    for (const char *c = uri; *c; ++c) {
        char value = *c;
        if (c[0] == '%' && hex_value(c[1]) >= 0 && hex_value(c[2]) >= 0) {
            value = (char)(hex_value(c[1]) * 16 + hex_value(c[2]));
            c += 2;
        }
        if (length + 1 >= sizeof(decoded)) {
            return false;
        }
        decoded[length++] = value;
    }
    decoded[length] = '\0';

    size_t used = 0;
    if (loader->folder && !is_absolute(decoded)) {
        used = strlen(loader->folder);
        if (used >= out_size) {
            return false;
        }
        memcpy(out, loader->folder, used);
    }
    if (used + length >= out_size) {
        return false;
    }
    memcpy(out + used, decoded, length + 1);

    for (char *c = out; *c; ++c) {
        if (*c == '\\') {
            *c = '/';
        }
    }
    return true;
}

static int base64_value(char c) {
    if (c >= 'A' && c <= 'Z') {
        return c - 'A';
    }
    if (c >= 'a' && c <= 'z') {
        return c - 'a' + 26;
    }
    if (c >= '0' && c <= '9') {
        return c - '0' + 52;
    }
    if (c == '+' || c == '-') {
        return 62;
    }
    if (c == '/' || c == '_') {
        return 63;
    }
    return -1;
}

bool at_gltf_decode_data_uri(const char *uri, uint8_t **bytes, size_t *size) {
    *bytes = NULL;
    *size  = 0;
    if (!at_gltf_is_data_uri(uri)) {
        return false;
    }

    const char *marker = strstr(uri, ";base64,");
    if (!marker) {
        return false; /* Only base64 data is used by glTF */
    }
    const char *text   = marker + strlen(";base64,");
    size_t      length = strlen(text);

    uint8_t *out = (uint8_t *)malloc(length / 4 * 3 + 3);
    if (!out) {
        return false;
    }

    uint32_t bits  = 0;
    int      count = 0;
    size_t   used  = 0;
    for (size_t i = 0; i < length; ++i) {
        char c = text[i];
        if (c == '=') {
            break;
        }
        int value = base64_value(c);
        if (value < 0) {
            free(out);
            return false;
        }
        bits = (bits << 6) | (uint32_t)value;
        if (++count == 4) {
            out[used++] = (uint8_t)(bits >> 16);
            out[used++] = (uint8_t)(bits >> 8);
            out[used++] = (uint8_t)bits;
            bits        = 0;
            count       = 0;
        }
    }
    if (count == 1) {
        free(out);
        return false;
    }
    if (count == 2) {
        out[used++] = (uint8_t)(bits >> 4);
    } else if (count == 3) {
        out[used++] = (uint8_t)(bits >> 10);
        out[used++] = (uint8_t)(bits >> 2);
    }

    *bytes = out;
    *size  = used;
    return true;
}

/* ------------------------------------------------------------------------ */
/* File and buffers                                                          */
/* ------------------------------------------------------------------------ */

/* Extensions the loader can't do without: the meshes would be unreadable */
static bool check_required_extensions(const at_gltf_loader *loader) {
    for (cgltf_size i = 0; i < loader->gltf->extensions_required_count; ++i) {
        const char *name = loader->gltf->extensions_required[i];
        if (strcmp(name, "KHR_draco_mesh_compression") == 0 ||
            strcmp(name, "EXT_meshopt_compression") == 0) {
            at_gltf_warn(loader, "compressed meshes (%s) are not supported: export the "
                                 "model without mesh compression", name);
            return false;
        }
        if (strcmp(name, "KHR_mesh_quantization") != 0 &&
            strcmp(name, "KHR_materials_unlit") != 0 &&
            strcmp(name, "KHR_texture_transform") != 0 &&
            strcmp(name, "KHR_materials_emissive_strength") != 0) {
            at_gltf_warn(loader, "required extension %s is not supported: the model may "
                                 "not look right", name);
        }
    }
    return true;
}

/* Gives every buffer its data: the .glb's own, a data: URI or a file next */
/* to the glTF file                                                        */
static bool load_buffers(at_gltf_loader *loader) {
    cgltf_data *gltf = loader->gltf;

    if (gltf->buffers_count > 0) {
        loader->buffer_memory = (void **)calloc(gltf->buffers_count,
                                                sizeof(*loader->buffer_memory));
        if (!loader->buffer_memory) {
            at_gltf_warn(loader, "out of memory");
            return false;
        }
    }

    for (cgltf_size i = 0; i < gltf->buffers_count; ++i) {
        cgltf_buffer *buffer = &gltf->buffers[i];
        void         *memory = NULL;
        size_t        size   = 0;

        if (!buffer->uri) {
            /* The binary chunk of a .glb (only the first buffer may use it) */
            if (i != 0 || !gltf->bin || gltf->bin_size < buffer->size) {
                at_gltf_warn(loader, "buffer %u has no data", (unsigned)i);
                return false;
            }
            buffer->data = (void *)gltf->bin;
            continue;
        }

        if (at_gltf_is_data_uri(buffer->uri)) {
            uint8_t *bytes = NULL;
            if (!at_gltf_decode_data_uri(buffer->uri, &bytes, &size)) {
                at_gltf_warn(loader, "buffer %u has an invalid data: URI", (unsigned)i);
                return false;
            }
            memory = bytes;
        } else {
            if (!loader->folder) {
                at_gltf_warn(loader, "buffer %u is a separate file (%s), which can't be "
                                     "read from memory", (unsigned)i, buffer->uri);
                return false;
            }
            char path[AT_MODEL_PATH_MAX];
            if (!at_gltf_resolve_uri(loader, buffer->uri, path, sizeof(path))) {
                at_gltf_warn(loader, "buffer path is too long: %s", buffer->uri);
                return false;
            }
            memory = at_file_read_all(path, &size);
            if (!memory) {
                at_gltf_warn(loader, "could not read buffer %s", path);
                return false;
            }
        }

        loader->buffer_memory[i] = memory;
        if (size < buffer->size) {
            at_gltf_warn(loader, "buffer %u is shorter than declared (%u of %u bytes)",
                         (unsigned)i, (unsigned)size, (unsigned)buffer->size);
            return false;
        }
        buffer->data = memory;
    }
    return true;
}

/* ------------------------------------------------------------------------ */
/* Meshes                                                                    */
/* ------------------------------------------------------------------------ */

/* Element (row, column) of a cgltf matrix: they are column-major */
#define M(m, row, column) ((m)[(column) * 4 + (row)])

static float determinant3(const float *m) {
    return M(m, 0, 0) * (M(m, 1, 1) * M(m, 2, 2) - M(m, 1, 2) * M(m, 2, 1))
         - M(m, 0, 1) * (M(m, 1, 0) * M(m, 2, 2) - M(m, 1, 2) * M(m, 2, 0))
         + M(m, 0, 2) * (M(m, 1, 0) * M(m, 2, 1) - M(m, 1, 1) * M(m, 2, 0));
}

static void transform_point(const float *m, float *p) {
    float x = p[0], y = p[1], z = p[2];
    p[0] = M(m, 0, 0) * x + M(m, 0, 1) * y + M(m, 0, 2) * z + M(m, 0, 3);
    p[1] = M(m, 1, 0) * x + M(m, 1, 1) * y + M(m, 1, 2) * z + M(m, 1, 3);
    p[2] = M(m, 2, 0) * x + M(m, 2, 1) * y + M(m, 2, 2) * z + M(m, 2, 3);
}

static void transform_direction(const float *m, float *d) {
    float x = d[0], y = d[1], z = d[2];
    d[0] = M(m, 0, 0) * x + M(m, 0, 1) * y + M(m, 0, 2) * z;
    d[1] = M(m, 1, 0) * x + M(m, 1, 1) * y + M(m, 1, 2) * z;
    d[2] = M(m, 2, 0) * x + M(m, 2, 1) * y + M(m, 2, 2) * z;
}

/* Normals go through the inverse transpose of the matrix, so they stay */
/* perpendicular to the surface when it is scaled unevenly. The         */
/* cofactor matrix is that times the determinant: only its sign matters */
/* here, since the result is normalized.                                */
static void transform_normal(const float *m, float sign, float *n) {
    float c00 = M(m, 1, 1) * M(m, 2, 2) - M(m, 1, 2) * M(m, 2, 1);
    float c01 = M(m, 1, 2) * M(m, 2, 0) - M(m, 1, 0) * M(m, 2, 2);
    float c02 = M(m, 1, 0) * M(m, 2, 1) - M(m, 1, 1) * M(m, 2, 0);
    float c10 = M(m, 0, 2) * M(m, 2, 1) - M(m, 0, 1) * M(m, 2, 2);
    float c11 = M(m, 0, 0) * M(m, 2, 2) - M(m, 0, 2) * M(m, 2, 0);
    float c12 = M(m, 0, 1) * M(m, 2, 0) - M(m, 0, 0) * M(m, 2, 1);
    float c20 = M(m, 0, 1) * M(m, 1, 2) - M(m, 0, 2) * M(m, 1, 1);
    float c21 = M(m, 0, 2) * M(m, 1, 0) - M(m, 0, 0) * M(m, 1, 2);
    float c22 = M(m, 0, 0) * M(m, 1, 1) - M(m, 0, 1) * M(m, 1, 0);

    float x = n[0], y = n[1], z = n[2];
    n[0] = (c00 * x + c01 * y + c02 * z) * sign;
    n[1] = (c10 * x + c11 * y + c12 * z) * sign;
    n[2] = (c20 * x + c21 * y + c22 * z) * sign;
}

#undef M

static bool normalize3(float *v) {
    float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (length < 1e-12f) {
        return false;
    }
    v[0] /= length;
    v[1] /= length;
    v[2] /= length;
    return true;
}

/* The accessor of an attribute of the primitive (texcoord: set 0), or */
/* NULL if it doesn't have it or it doesn't fit the vertex count        */
static const cgltf_accessor *find_attribute(const cgltf_primitive *primitive,
                                            cgltf_attribute_type type, cgltf_size count) {
    for (cgltf_size i = 0; i < primitive->attributes_count; ++i) {
        const cgltf_attribute *attribute = &primitive->attributes[i];
        if (attribute->type == type && attribute->index == 0) {
            if (count != 0 && attribute->data->count != count) {
                return NULL;
            }
            return attribute->data;
        }
    }
    return NULL;
}

/* The primitive's triangles as a list of indices (strips and fans are   */
/* unrolled). Without an index accessor, vertices go in order. Returns   */
/* NULL (with *count 0) for anything that is not triangles or on error.  */
static uint32_t *read_triangles(const at_gltf_loader *loader, const cgltf_primitive *primitive,
                                uint32_t vertex_count, uint32_t *count) {
    *count = 0;

    cgltf_size source_count = primitive->indices ? primitive->indices->count : vertex_count;
    if (source_count > 0x3FFFFFFFu) {
        at_gltf_warn(loader, "a primitive has too many indices: skipped");
        return NULL;
    }

    uint32_t *source = (uint32_t *)malloc((source_count > 0 ? source_count : 1)
                                          * sizeof(*source));
    if (!source) {
        return NULL;
    }
    for (cgltf_size i = 0; i < source_count; ++i) {
        cgltf_size index = primitive->indices ? cgltf_accessor_read_index(primitive->indices, i)
                                              : i;
        if (index >= vertex_count) {
            at_gltf_warn(loader, "index %u is past the last vertex (%u): primitive skipped",
                         (unsigned)index, (unsigned)vertex_count);
            free(source);
            return NULL;
        }
        source[i] = (uint32_t)index;
    }

    uint32_t triangles = 0;
    if (primitive->type == cgltf_primitive_type_triangles) {
        triangles = (uint32_t)(source_count / 3);
    } else if (primitive->type == cgltf_primitive_type_triangle_strip ||
               primitive->type == cgltf_primitive_type_triangle_fan) {
        triangles = source_count >= 3 ? (uint32_t)(source_count - 2) : 0;
    }
    if (triangles == 0) {
        free(source);
        return NULL;
    }

    uint32_t *indices = (uint32_t *)malloc((size_t)triangles * 3 * sizeof(*indices));
    if (!indices) {
        free(source);
        return NULL;
    }

    for (uint32_t t = 0; t < triangles; ++t) {
        uint32_t *out = &indices[t * 3];
        if (primitive->type == cgltf_primitive_type_triangles) {
            out[0] = source[t * 3];
            out[1] = source[t * 3 + 1];
            out[2] = source[t * 3 + 2];
        } else if (primitive->type == cgltf_primitive_type_triangle_strip) {
            /* Every other triangle is flipped to keep the same winding */
            out[0] = source[t];
            out[1] = source[t + 1 + (t % 2)];
            out[2] = source[t + 2 - (t % 2)];
        } else {
            out[0] = source[t + 1];
            out[1] = source[t + 2];
            out[2] = source[0];
        }
    }

    free(source);
    *count = triangles * 3;
    return indices;
}

static bool add_part(at_gltf_loader *loader, at_model_part_data **out) {
    at_model_data *data = loader->data;
    if (data->part_count == loader->part_capacity) {
        uint32_t            capacity = loader->part_capacity ? loader->part_capacity * 2 : 16;
        at_model_part_data *parts    = (at_model_part_data *)realloc(
            data->parts, (size_t)capacity * sizeof(*parts));
        if (!parts) {
            return false;
        }
        data->parts           = parts;
        loader->part_capacity = capacity;
    }
    *out = &data->parts[data->part_count++];
    memset(*out, 0, sizeof(**out));
    return true;
}

static void copy_name(char *out, const char *name) {
    if (!name) {
        out[0] = '\0';
        return;
    }
    size_t length = strlen(name);
    if (length >= AT_MODEL_NAME_MAX) {
        length = AT_MODEL_NAME_MAX - 1;
    }
    memcpy(out, name, length);
    out[length] = '\0';
}

/* One primitive of a node's mesh as a part, placed by matrix (the node's */
/* world transform). Primitives that can't be used are skipped with a     */
/* warning; false only if out of memory.                                  */
static bool add_primitive(at_gltf_loader *loader, const cgltf_node *node,
                          const cgltf_primitive *primitive, const float *matrix) {
    if (primitive->type != cgltf_primitive_type_triangles &&
        primitive->type != cgltf_primitive_type_triangle_strip &&
        primitive->type != cgltf_primitive_type_triangle_fan) {
        return true; /* Points and lines: nothing to draw as triangles */
    }

    const cgltf_accessor *positions = find_attribute(primitive, cgltf_attribute_type_position,
                                                     0);
    if (!positions || positions->count == 0) {
        at_gltf_warn(loader, "a primitive has no positions: skipped");
        return true;
    }
    if (primitive->has_draco_mesh_compression && !positions->buffer_view) {
        at_gltf_warn(loader, "a primitive is compressed with Draco: skipped");
        return true;
    }
    if (positions->count > 0x7FFFFFFFu) {
        at_gltf_warn(loader, "a primitive has too many vertices: skipped");
        return true;
    }

    uint32_t              vertex_count = (uint32_t)positions->count;
    const cgltf_accessor *normals      = find_attribute(primitive, cgltf_attribute_type_normal,
                                                        vertex_count);
    const cgltf_accessor *uvs          = find_attribute(primitive,
                                                        cgltf_attribute_type_texcoord,
                                                        vertex_count);
    const cgltf_accessor *tangents     = normals ? find_attribute(primitive,
                                                                  cgltf_attribute_type_tangent,
                                                                  vertex_count)
                                                 : NULL;

    uint32_t  index_count = 0;
    uint32_t *indices     = read_triangles(loader, primitive, vertex_count, &index_count);
    if (!indices) {
        return true;
    }

    at_vertex3d *vertices = (at_vertex3d *)calloc(vertex_count, sizeof(*vertices));
    if (!vertices) {
        free(indices);
        return false;
    }

    /* A mirroring transform (negative determinant) turns triangles inside  */
    /* out: their corners are swapped back to counter-clockwise, and the    */
    /* side of the bitangent flips                                          */
    float sign = determinant3(matrix) < 0.0f ? -1.0f : 1.0f;
    if (sign < 0.0f) {
        for (uint32_t i = 0; i + 2 < index_count; i += 3) {
            uint32_t swap  = indices[i + 1];
            indices[i + 1] = indices[i + 2];
            indices[i + 2] = swap;
        }
    }

    bool compute_tangents = tangents == NULL;
    for (uint32_t i = 0; i < vertex_count; ++i) {
        at_vertex3d *vertex = &vertices[i];

        cgltf_accessor_read_float(positions, i, vertex->position, 3);
        transform_point(matrix, vertex->position);

        if (uvs) {
            cgltf_accessor_read_float(uvs, i, vertex->uv, 2);
        }
        if (normals) {
            cgltf_accessor_read_float(normals, i, vertex->normal, 3);
            transform_normal(matrix, sign, vertex->normal);
            if (!normalize3(vertex->normal)) {
                vertex->normal[1] = 1.0f;
            }
        }
        if (tangents) {
            float tangent[4] = { 1.0f, 0.0f, 0.0f, 1.0f };
            cgltf_accessor_read_float(tangents, i, tangent, 4);
            transform_direction(matrix, tangent);

            /* Kept perpendicular to the normal (an uneven scale may bend it) */
            const float *n   = vertex->normal;
            float        dot = tangent[0] * n[0] + tangent[1] * n[1] + tangent[2] * n[2];
            tangent[0] -= n[0] * dot;
            tangent[1] -= n[1] * dot;
            tangent[2] -= n[2] * dot;
            if (!normalize3(tangent)) {
                compute_tangents = true;
            }
            vertex->tangent[0] = tangent[0];
            vertex->tangent[1] = tangent[1];
            vertex->tangent[2] = tangent[2];
            vertex->tangent[3] = (tangent[3] < 0.0f ? -1.0f : 1.0f) * sign;
        }
    }

    uint32_t material = UINT32_MAX;
    if (primitive->material) {
        material = (uint32_t)(primitive->material - loader->gltf->materials);
    } else {
        material = at_gltf_default_material(loader);
    }

    at_model_part_data *part = NULL;
    if (material == UINT32_MAX || !add_part(loader, &part)) {
        free(vertices);
        free(indices);
        return false;
    }

    copy_name(part->name, node->mesh->name ? node->mesh->name : node->name);
    part->material          = material;
    part->mesh.vertices     = vertices;
    part->mesh.vertex_count = vertex_count;
    part->mesh.indices      = indices;
    part->mesh.index_count  = index_count;

    if (!normals) {
        at_mesh_data_compute_normals(&part->mesh);
    }
    if (compute_tangents) {
        at_mesh_data_compute_tangents(&part->mesh);
    }
    return true;
}

/* A node's mesh, then its children's; false only if out of memory */
static bool add_node(at_gltf_loader *loader, const cgltf_node *node, uint32_t depth) {
    if (depth > GLTF_MAX_NODE_DEPTH) {
        at_gltf_warn(loader, "the node tree is too deep: cut off");
        return true;
    }

    if (node->mesh) {
        float matrix[16];
        cgltf_node_transform_world(node, matrix);
        for (cgltf_size i = 0; i < node->mesh->primitives_count; ++i) {
            if (!add_primitive(loader, node, &node->mesh->primitives[i], matrix)) {
                return false;
            }
        }
    }

    for (cgltf_size i = 0; i < node->children_count; ++i) {
        if (!add_node(loader, node->children[i], depth + 1)) {
            return false;
        }
    }
    return true;
}

/* The default scene, or the first one; without scenes, every root node */
static bool add_scene(at_gltf_loader *loader) {
    cgltf_data        *gltf  = loader->gltf;
    const cgltf_scene *scene = gltf->scene ? gltf->scene
                             : (gltf->scenes_count > 0 ? &gltf->scenes[0] : NULL);

    if (scene) {
        for (cgltf_size i = 0; i < scene->nodes_count; ++i) {
            if (!add_node(loader, scene->nodes[i], 0)) {
                return false;
            }
        }
        return true;
    }

    for (cgltf_size i = 0; i < gltf->nodes_count; ++i) {
        if (!gltf->nodes[i].parent && !add_node(loader, &gltf->nodes[i], 0)) {
            return false;
        }
    }
    return true;
}

/* ------------------------------------------------------------------------ */
/* Loading                                                                   */
/* ------------------------------------------------------------------------ */

/* Parses file (which must stay alive meanwhile: a .glb's buffer points */
/* into it) and fills data                                              */
static bool load(at_model_data *data, const void *file, size_t size, const char *source,
                 const char *folder) {
    at_gltf_loader loader;
    memset(&loader, 0, sizeof(loader));
    loader.data             = data;
    loader.source           = source;
    loader.folder           = folder;
    loader.default_material = UINT32_MAX;

    cgltf_options options;
    memset(&options, 0, sizeof(options));

    cgltf_result result = cgltf_parse(&options, file, size, &loader.gltf);
    if (result != cgltf_result_success) {
        at_gltf_warn(&loader, "%s", result_text(result));
        return false;
    }

    bool ok = check_required_extensions(&loader) && load_buffers(&loader);
    if (ok) {
        /* Checks that everything points inside the buffers and indices */
        /* inside the vertices, before anything is read                 */
        result = cgltf_validate(loader.gltf);
        if (result != cgltf_result_success) {
            at_gltf_warn(&loader, "%s", result_text(result));
            ok = false;
        }
    }

    if (ok) {
        loader.image_numbers = (uint32_t *)calloc(loader.gltf->images_count + 1,
                                                  sizeof(*loader.image_numbers));
        ok = loader.image_numbers != NULL;
        if (!ok) {
            at_gltf_warn(&loader, "out of memory");
        }
    }

    ok = ok && at_gltf_convert_materials(&loader);
    if (ok && !add_scene(&loader)) {
        at_gltf_warn(&loader, "out of memory");
        ok = false;
    }
    if (ok && data->part_count == 0) {
        at_gltf_warn(&loader, "the scene has no triangles");
        ok = false;
    }

    /* The buffers' memory is ours (or the file's): cgltf must not free it */
    for (cgltf_size i = 0; i < loader.gltf->buffers_count; ++i) {
        loader.gltf->buffers[i].data = NULL;
        if (loader.buffer_memory) {
            free(loader.buffer_memory[i]);
        }
    }
    free(loader.buffer_memory);
    free(loader.image_numbers);
    cgltf_free(loader.gltf);
    return ok;
}

bool at_model_data_parse_gltf(at_model_data *data, const void *file, size_t size) {
    if (!data) {
        return false;
    }
    memset(data, 0, sizeof(*data));
    if (!file || size == 0) {
        fprintf(stderr, "[archtype] at_model_data_parse_gltf needs a file in memory\n");
        return false;
    }

    bool ok = load(data, file, size, "<memory>", NULL);
    if (!ok) {
        at_model_data_free(data);
    }
    return ok;
}

bool at_model_data_load_gltf(at_model_data *data, const char *path) {
    if (!data) {
        return false;
    }
    memset(data, 0, sizeof(*data));
    if (!path) {
        return false;
    }

    char   folder[AT_MODEL_PATH_MAX];
    size_t folder_size = folder_length(path);
    if (folder_size >= sizeof(folder)) {
        fprintf(stderr, "[archtype] Model path is too long: %s\n", path);
        return false;
    }
    memcpy(folder, path, folder_size);
    folder[folder_size] = '\0';

    size_t size = 0;
    void  *file = at_file_read_all(path, &size);
    if (!file) {
        return false;
    }

    bool ok = load(data, file, size, path, folder);
    free(file);
    if (!ok) {
        at_model_data_free(data);
    }
    return ok;
}
