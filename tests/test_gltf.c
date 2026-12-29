/* Tests for the glTF loader that don't need a GPU: a small model built here, */
/* as a .gltf (buffer and image in data: URIs) and as a .glb (in its binary   */
/* chunk). Checks the node transforms, mirrored nodes, strips and primitives  */
/* without indices, the materials and the stored images.                      */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <archtype/archtype.h>

static int s_failures = 0;
static int s_checks   = 0;

#define CHECK(condition)                                                     \
    do {                                                                     \
        ++s_checks;                                                          \
        if (!(condition)) {                                                  \
            ++s_failures;                                                    \
            printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition);    \
        }                                                                    \
    } while (0)

static bool near(float a, float b, float epsilon) {
    return fabsf(a - b) <= epsilon;
}

static bool near3(const float *v, float x, float y, float z, float epsilon) {
    return near(v[0], x, epsilon) && near(v[1], y, epsilon) && near(v[2], z, epsilon);
}

static float dot3(const float *a, const float *b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static float length3(const float *v) {
    return sqrtf(dot3(v, v));
}

/* ------------------------------------------------------------------------ */
/* The test model                                                            */
/* ------------------------------------------------------------------------ */

/*
 * Buffer (bytes):
 *     0  4 positions (vec3)   a quad from (-1, -1) to (1, 1), facing +Z
 *    48  4 normals (vec3)     all +Z
 *    96  4 UVs (vec2)
 *   128  6 indices (uint16)   0 1 2  0 2 3
 *   140  4 indices (uint8)    0 1 3 2, a triangle strip
 *   144  the image (PNG signature + 4 bytes), used by the .glb (the .gltf
 *        has it in a data: URI)
 */
#define IMAGE_SIZE  12
#define BUFFER_SIZE (144 + IMAGE_SIZE)

static const uint8_t k_image[IMAGE_SIZE] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n',
                                             1, 2, 3, 4 };

static void put_floats(uint8_t *out, const float *values, size_t count) {
    memcpy(out, values, count * sizeof(float));
}

static void build_buffer(uint8_t *buffer) {
    static const float positions[12] = { -1, -1, 0,  1, -1, 0,  1, 1, 0,  -1, 1, 0 };
    static const float normals[12]   = { 0, 0, 1,  0, 0, 1,  0, 0, 1,  0, 0, 1 };
    static const float uvs[8]        = { 0, 1,  1, 1,  1, 0,  0, 0 };
    static const uint16_t indices[6] = { 0, 1, 2, 0, 2, 3 };
    static const uint8_t strip[4]    = { 0, 1, 3, 2 };

    memset(buffer, 0, BUFFER_SIZE);
    put_floats(buffer, positions, 12);
    put_floats(buffer + 48, normals, 12);
    put_floats(buffer + 96, uvs, 8);
    memcpy(buffer + 128, indices, sizeof(indices));
    memcpy(buffer + 140, strip, sizeof(strip));
    memcpy(buffer + 144, k_image, IMAGE_SIZE);
}

static void base64_encode(const uint8_t *bytes, size_t size, char *out) {
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
                                 "0123456789+/";
    size_t used = 0;
    for (size_t i = 0; i < size; i += 3) {
        uint32_t bits = (uint32_t)bytes[i] << 16;
        if (i + 1 < size) {
            bits |= (uint32_t)bytes[i + 1] << 8;
        }
        if (i + 2 < size) {
            bits |= bytes[i + 2];
        }
        out[used++] = digits[(bits >> 18) & 63];
        out[used++] = digits[(bits >> 12) & 63];
        out[used++] = i + 1 < size ? digits[(bits >> 6) & 63] : '=';
        out[used++] = i + 2 < size ? digits[bits & 63] : '=';
    }
    out[used] = '\0';
}

/*
 * Scene: "parent" (translated to (10, 0, 0), scaled by 2) with two
 * children: "child" (up by 1, the quad) and "strip" (mesh 1: the strip,
 * with no normals, and 3 vertices with no indices or material). Then
 * "mirror", scaled by -1 in X. "hidden" is not in the scene.
 *
 * Materials: "red" (MASK, double-sided, emissive with a strength, base
 * texture with a clamping sampler, normal map from a file); "glass"
 * (BLEND, unlit, the same base texture with a transform).
 */
static char *build_json(bool glb) {
    char buffer_uri[768] = "";
    char image_source[640];

    if (!glb) {
        uint8_t buffer[BUFFER_SIZE];
        char    base64[512];
        build_buffer(buffer);
        base64_encode(buffer, BUFFER_SIZE, base64);
        snprintf(buffer_uri, sizeof(buffer_uri),
                 "\"uri\": \"data:application/octet-stream;base64,%s\", ", base64);

        base64_encode(k_image, IMAGE_SIZE, base64);
        snprintf(image_source, sizeof(image_source),
                 "\"uri\": \"data:image/png;base64,%s\"", base64);
    } else {
        snprintf(image_source, sizeof(image_source),
                 "\"bufferView\": 5, \"mimeType\": \"image/png\"");
    }

    const char *format =
        "{\n"
        "  \"asset\": { \"version\": \"2.0\" },\n"
        "  \"extensionsUsed\": [ \"KHR_materials_unlit\", \"KHR_texture_transform\",\n"
        "                      \"KHR_materials_emissive_strength\" ],\n"
        "  \"scene\": 0,\n"
        "  \"scenes\": [ { \"nodes\": [ 0, 2 ] } ],\n"
        "  \"nodes\": [\n"
        "    { \"name\": \"parent\", \"translation\": [ 10, 0, 0 ], \"scale\": [ 2, 2, 2 ],\n"
        "      \"children\": [ 1, 3 ] },\n"
        "    { \"name\": \"child\", \"translation\": [ 0, 1, 0 ], \"mesh\": 0 },\n"
        "    { \"name\": \"mirror\", \"scale\": [ -1, 1, 1 ], \"mesh\": 0 },\n"
        "    { \"name\": \"strip\", \"mesh\": 1 },\n"
        "    { \"name\": \"hidden\", \"mesh\": 0 }\n"
        "  ],\n"
        "  \"meshes\": [\n"
        "    { \"name\": \"quad\", \"primitives\": [ { \"attributes\": { \"POSITION\": 0,\n"
        "      \"NORMAL\": 1, \"TEXCOORD_0\": 2 }, \"indices\": 3, \"material\": 0 } ] },\n"
        "    { \"primitives\": [\n"
        "      { \"attributes\": { \"POSITION\": 0 }, \"indices\": 4, \"mode\": 5,\n"
        "        \"material\": 1 },\n"
        "      { \"attributes\": { \"POSITION\": 5 } } ] }\n"
        "  ],\n"
        "  \"materials\": [\n"
        "    { \"name\": \"red\", \"pbrMetallicRoughness\": {\n"
        "        \"baseColorFactor\": [ 0.5, 0.25, 1.0, 0.8 ], \"metallicFactor\": 0.0,\n"
        "        \"roughnessFactor\": 0.5, \"baseColorTexture\": { \"index\": 0 } },\n"
        "      \"normalTexture\": { \"index\": 1, \"scale\": 0.5 },\n"
        "      \"emissiveFactor\": [ 1, 0, 0 ],\n"
        "      \"extensions\": { \"KHR_materials_emissive_strength\":\n"
        "        { \"emissiveStrength\": 2.0 } },\n"
        "      \"alphaMode\": \"MASK\", \"alphaCutoff\": 0.3, \"doubleSided\": true },\n"
        "    { \"name\": \"glass\", \"pbrMetallicRoughness\": {\n"
        "        \"baseColorTexture\": { \"index\": 0, \"extensions\": {\n"
        "          \"KHR_texture_transform\": { \"offset\": [ 0.5, 0.25 ],\n"
        "                                     \"scale\": [ 2, 3 ] } } } },\n"
        "      \"alphaMode\": \"BLEND\", \"extensions\": { \"KHR_materials_unlit\": {} } }\n"
        "  ],\n"
        "  \"textures\": [ { \"source\": 0, \"sampler\": 0 }, { \"source\": 1 } ],\n"
        "  \"samplers\": [ { \"magFilter\": 9728, \"wrapS\": 33071, \"wrapT\": 33071 } ],\n"
        "  \"images\": [ { %s }, { \"uri\": \"tex/normal%%20map.png\" } ],\n"
        "  \"accessors\": [\n"
        "    { \"bufferView\": 0, \"componentType\": 5126, \"count\": 4, \"type\": \"VEC3\",\n"
        "      \"min\": [ -1, -1, 0 ], \"max\": [ 1, 1, 0 ] },\n"
        "    { \"bufferView\": 1, \"componentType\": 5126, \"count\": 4, \"type\": \"VEC3\" },\n"
        "    { \"bufferView\": 2, \"componentType\": 5126, \"count\": 4, \"type\": \"VEC2\" },\n"
        "    { \"bufferView\": 3, \"componentType\": 5123, \"count\": 6, \"type\": \"SCALAR\" },\n"
        "    { \"bufferView\": 4, \"componentType\": 5121, \"count\": 4, \"type\": \"SCALAR\" },\n"
        "    { \"bufferView\": 0, \"componentType\": 5126, \"count\": 3, \"type\": \"VEC3\",\n"
        "      \"min\": [ -1, -1, 0 ], \"max\": [ 1, 1, 0 ] }\n"
        "  ],\n"
        "  \"bufferViews\": [\n"
        "    { \"buffer\": 0, \"byteOffset\": 0, \"byteLength\": 48 },\n"
        "    { \"buffer\": 0, \"byteOffset\": 48, \"byteLength\": 48 },\n"
        "    { \"buffer\": 0, \"byteOffset\": 96, \"byteLength\": 32 },\n"
        "    { \"buffer\": 0, \"byteOffset\": 128, \"byteLength\": 12 },\n"
        "    { \"buffer\": 0, \"byteOffset\": 140, \"byteLength\": 4 },\n"
        "    { \"buffer\": 0, \"byteOffset\": 144, \"byteLength\": %d }\n"
        "  ],\n"
        "  \"buffers\": [ { %s\"byteLength\": %d } ]\n"
        "}\n";

    size_t size = strlen(format) + strlen(image_source) + strlen(buffer_uri) + 64;
    char  *json = (char *)malloc(size);
    if (json) {
        snprintf(json, size, format, image_source, IMAGE_SIZE, buffer_uri, BUFFER_SIZE);
    }
    return json;
}

static void put_u32(uint8_t *out, uint32_t value) {
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
    out[2] = (uint8_t)(value >> 16);
    out[3] = (uint8_t)(value >> 24);
}

/* A .glb: header, JSON chunk (padded with spaces), BIN chunk (with zeros) */
static uint8_t *build_glb(size_t *size) {
    char *json = build_json(true);
    if (!json) {
        return NULL;
    }

    uint32_t json_size = (uint32_t)((strlen(json) + 3) & ~(size_t)3);
    uint32_t bin_size  = (uint32_t)((BUFFER_SIZE + 3) & ~3u);
    uint32_t total     = 12 + 8 + json_size + 8 + bin_size;

    uint8_t *glb = (uint8_t *)calloc(1, total);
    if (glb) {
        memcpy(glb, "glTF", 4);
        put_u32(glb + 4, 2);
        put_u32(glb + 8, total);

        put_u32(glb + 12, json_size);
        memcpy(glb + 16, "JSON", 4);
        memset(glb + 20, ' ', json_size);
        memcpy(glb + 20, json, strlen(json));

        uint8_t *bin = glb + 20 + json_size;
        put_u32(bin, bin_size);
        memcpy(bin + 4, "BIN\0", 4);
        build_buffer(bin + 8);
    }

    free(json);
    *size = total;
    return glb;
}

/* ------------------------------------------------------------------------ */
/* Checks                                                                    */
/* ------------------------------------------------------------------------ */

/* Every index valid; normals and tangents unit length and perpendicular; */
/* every triangle counter-clockwise seen from where its normals point     */
static void check_mesh(const at_mesh_data *mesh) {
    bool indices_ok  = mesh->index_count > 0 && mesh->index_count % 3 == 0;
    bool vectors_ok  = true;
    bool winding_ok  = true;

    for (uint32_t i = 0; i < mesh->index_count; ++i) {
        indices_ok = indices_ok && mesh->indices[i] < mesh->vertex_count;
    }
    if (!indices_ok) {
        CHECK(indices_ok);
        return;
    }

    for (uint32_t i = 0; i < mesh->vertex_count; ++i) {
        const at_vertex3d *v = &mesh->vertices[i];
        vectors_ok = vectors_ok && near(length3(v->normal), 1.0f, 1e-3f)
                  && near(length3(v->tangent), 1.0f, 1e-3f)
                  && fabsf(dot3(v->tangent, v->normal)) < 1e-3f
                  && (v->tangent[3] == 1.0f || v->tangent[3] == -1.0f);
    }

    for (uint32_t i = 0; i + 2 < mesh->index_count; i += 3) {
        const float *a = mesh->vertices[mesh->indices[i]].position;
        const float *b = mesh->vertices[mesh->indices[i + 1]].position;
        const float *c = mesh->vertices[mesh->indices[i + 2]].position;
        float ab[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
        float ac[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
        float face[3] = { ab[1] * ac[2] - ab[2] * ac[1], ab[2] * ac[0] - ab[0] * ac[2],
                          ab[0] * ac[1] - ab[1] * ac[0] };
        winding_ok = winding_ok
                  && dot3(face, mesh->vertices[mesh->indices[i]].normal) > 0.0f;
    }

    CHECK(indices_ok);
    CHECK(vectors_ok);
    CHECK(winding_ok);
}

/* What both versions of the model must give */
static void check_model(const at_model_data *data, bool glb) {
    CHECK(data->part_count == 4);
    CHECK(data->material_count == 3);
    CHECK(data->image_count == 1);
    if (data->part_count != 4 || data->material_count != 3) {
        return;
    }

    for (uint32_t i = 0; i < data->part_count; ++i) {
        check_mesh(&data->parts[i].mesh);
    }

    /* "child": the quad, scaled by 2 and moved to (10, 2, 0) */
    const at_model_part_data *child = &data->parts[0];
    CHECK(strcmp(child->name, "quad") == 0);
    CHECK(child->material == 0);
    CHECK(child->mesh.vertex_count == 4 && child->mesh.index_count == 6);
    if (child->mesh.vertex_count == 4) {
        CHECK(near3(child->mesh.vertices[0].position, 8.0f, 0.0f, 0.0f, 1e-5f));
        CHECK(near3(child->mesh.vertices[2].position, 12.0f, 4.0f, 0.0f, 1e-5f));
        CHECK(near3(child->mesh.vertices[0].normal, 0.0f, 0.0f, 1.0f, 1e-5f));
        /* UVs as written: glTF and the engine agree on (0, 0) at the top-left */
        CHECK(near(child->mesh.vertices[0].uv[1], 1.0f, 1e-6f));
        CHECK(near(child->mesh.vertices[2].uv[0], 1.0f, 1e-6f));
        /* Tangents computed along +u */
        CHECK(near3(child->mesh.vertices[0].tangent, 1.0f, 0.0f, 0.0f, 1e-4f));
    }

    /* "strip": 4 indices of a strip -> 2 triangles; normals computed */
    const at_model_part_data *strip = &data->parts[1];
    CHECK(strip->material == 1);
    CHECK(strip->mesh.index_count == 6);
    if (strip->mesh.index_count == 6) {
        CHECK(strip->mesh.indices[0] == 0 && strip->mesh.indices[1] == 1 &&
              strip->mesh.indices[2] == 3);
        CHECK(strip->mesh.indices[3] == 1 && strip->mesh.indices[4] == 2 &&
              strip->mesh.indices[5] == 3);
        CHECK(near3(strip->mesh.vertices[0].normal, 0.0f, 0.0f, 1.0f, 1e-5f));
    }

    /* No indices: vertices in order; no material: the default one */
    const at_model_part_data *loose = &data->parts[2];
    CHECK(loose->mesh.vertex_count == 3 && loose->mesh.index_count == 3);
    CHECK(loose->material == 2);
    CHECK(strcmp(data->materials[2].name, "default") == 0);

    /* "mirror": X flipped, triangles still counter-clockwise (checked by */
    /* check_mesh), normals still +Z                                      */
    const at_model_part_data *mirror = &data->parts[3];
    if (mirror->mesh.vertex_count == 4) {
        CHECK(near3(mirror->mesh.vertices[1].position, -1.0f, -1.0f, 0.0f, 1e-5f));
        CHECK(near3(mirror->mesh.vertices[1].normal, 0.0f, 0.0f, 1.0f, 1e-5f));
        CHECK(mirror->mesh.indices[1] == 2 && mirror->mesh.indices[2] == 1);
    }

    /* "red" */
    const at_model_material_data *red = &data->materials[0];
    CHECK(strcmp(red->name, "red") == 0);
    CHECK(near(red->material.base_color.r, 0.7354f, 1e-3f)); /* 0.5 linear in sRGB  */
    CHECK(near(red->material.base_color.g, 0.5371f, 1e-3f)); /* 0.25 linear in sRGB */
    CHECK(near(red->material.base_color.b, 1.0f, 1e-5f));
    CHECK(near(red->material.base_color.a, 0.8f, 1e-6f));     /* Alpha stays as is */
    CHECK(near(red->material.alpha_cutoff, 0.3f, 1e-6f));
    CHECK(!red->material.transparent);
    CHECK(red->material.double_sided);
    CHECK(!red->material.unlit);
    CHECK(near(red->material.emissive.r, 1.0f, 1e-5f) && red->material.emissive.g == 0.0f);
    CHECK(near(red->material.emissive_strength, 2.0f, 1e-6f));
    CHECK(near(red->material.specular, 0.25f, 1e-5f));
    CHECK(near(red->material.normal_strength, 0.5f, 1e-6f));
    CHECK(red->base_texture_image == 1 && red->base_texture_path[0] == '\0');
    CHECK(red->base_texture_wrap == AT_TEXTURE_WRAP_CLAMP);
    CHECK(red->base_texture_filter == AT_TEXTURE_FILTER_NEAREST);
    CHECK(red->normal_texture_image == 0);
    CHECK(strcmp(red->normal_texture_path, "tex/normal map.png") == 0); /* %20 decoded */
    CHECK(red->material.base_texture == NULL && red->material.normal_texture == NULL);

    /* "glass": the same image (stored once), with a transform */
    const at_model_material_data *glass = &data->materials[1];
    CHECK(glass->material.transparent);
    CHECK(glass->material.unlit);
    CHECK(glass->material.alpha_cutoff == 0.0f);
    CHECK(glass->base_texture_image == 1);
    CHECK(near(glass->material.uv_scale.x, 2.0f, 1e-6f) &&
          near(glass->material.uv_scale.y, 3.0f, 1e-6f));
    CHECK(near(glass->material.uv_offset.x, 0.5f, 1e-6f) &&
          near(glass->material.uv_offset.y, 0.25f, 1e-6f));

    /* The image's bytes, from a data: URI or from the .glb */
    if (data->image_count == 1) {
        CHECK(data->images[0].size == IMAGE_SIZE);
        CHECK(memcmp(data->images[0].bytes, k_image, IMAGE_SIZE) == 0);
    }
    (void)glb;
}

/* ------------------------------------------------------------------------ */
/* Tests                                                                     */
/* ------------------------------------------------------------------------ */

static void test_gltf_text(void) {
    char *json = build_json(false);
    CHECK(json != NULL);
    if (!json) {
        return;
    }

    at_model_data data;
    CHECK(at_model_data_parse_gltf(&data, json, strlen(json)));
    check_model(&data, false);
    at_model_data_free(&data);
    CHECK(data.parts == NULL && data.images == NULL && data.part_count == 0);
    free(json);
}

static void test_glb(void) {
    size_t   size = 0;
    uint8_t *glb  = build_glb(&size);
    CHECK(glb != NULL);
    if (!glb) {
        return;
    }

    at_model_data data;
    CHECK(at_model_data_parse_gltf(&data, glb, size));
    check_model(&data, true);
    at_model_data_free(&data);

    /* Cut short: refused */
    CHECK(!at_model_data_parse_gltf(&data, glb, size / 2));
    CHECK(data.part_count == 0 && data.parts == NULL);
    free(glb);
}

static void test_errors(void) {
    at_model_data data;

    printf("(errors expected below)\n");

    const char *not_json = "this is not a glTF file";
    CHECK(!at_model_data_parse_gltf(&data, not_json, strlen(not_json)));
    CHECK(data.part_count == 0);

    /* A buffer in a separate file can't be read from memory */
    const char *external =
        "{ \"asset\": { \"version\": \"2.0\" }, \"buffers\": [ { \"uri\": \"mesh.bin\", "
        "\"byteLength\": 48 } ] }";
    CHECK(!at_model_data_parse_gltf(&data, external, strlen(external)));

    /* Valid, but nothing to draw */
    const char *empty = "{ \"asset\": { \"version\": \"2.0\" } }";
    CHECK(!at_model_data_parse_gltf(&data, empty, strlen(empty)));

    /* glTF 1.0 */
    const char *legacy = "{ \"asset\": { \"version\": \"1.0\" } }";
    CHECK(!at_model_data_parse_gltf(&data, legacy, strlen(legacy)));

    /* Missing file */
    CHECK(!at_model_data_load_gltf(&data, "does/not/exist.gltf"));
    CHECK(data.part_count == 0);

    /* Freeing empty data twice is fine */
    at_model_data_free(&data);
    at_model_data_free(&data);
    at_model_data_free(NULL);
}

int main(void) {
    test_gltf_text();
    test_glb();
    test_errors();

    if (s_failures == 0) {
        printf("All %d glTF checks passed\n", s_checks);
        return 0;
    }
    printf("%d of %d glTF checks failed\n", s_failures, s_checks);
    return 1;
}
