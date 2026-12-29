/*
 * glTF materials (see model.h): the metallic-roughness materials of glTF
 * turned into at_material, and the images their textures use, which may be
 * files next to the model or images stored in it.
 */

#include "renderer/gltf_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* OpenGL's sampler values, which glTF uses */
#define GLTF_NEAREST         9728
#define GLTF_CLAMP_TO_EDGE   33071
#define GLTF_MIRRORED_REPEAT 33648

/* glTF colors are linear; engine colors are sRGB */
static float linear_to_srgb(float c) {
    c = c < 0.0f ? 0.0f : (c > 1.0f ? 1.0f : c);
    if (c <= 0.0031308f) {
        return c * 12.92f;
    }
    return 1.055f * powf(c, 1.0f / 2.4f) - 0.055f;
}

static void copy_name(char *out, const char *name, const char *fallback) {
    const char *text   = name ? name : fallback;
    size_t      length = strlen(text);
    if (length >= AT_MODEL_NAME_MAX) {
        length = AT_MODEL_NAME_MAX - 1;
    }
    memcpy(out, text, length);
    out[length] = '\0';
}

/* ------------------------------------------------------------------------ */
/* Images                                                                    */
/* ------------------------------------------------------------------------ */

/* Adds bytes (taken: freed on failure) to data's images; its number, from */
/* 1, or 0 if out of memory                                                */
static uint32_t add_image(at_gltf_loader *loader, uint8_t *bytes, size_t size) {
    at_model_data *data = loader->data;
    if (data->image_count == loader->image_capacity) {
        uint32_t             capacity = loader->image_capacity ? loader->image_capacity * 2 : 8;
        at_model_image_data *images   = (at_model_image_data *)realloc(
            data->images, (size_t)capacity * sizeof(*images));
        if (!images) {
            free(bytes);
            return 0;
        }
        data->images           = images;
        loader->image_capacity = capacity;
    }
    data->images[data->image_count].bytes = bytes;
    data->images[data->image_count].size  = size;
    return ++data->image_count;
}

/* An image stored in the file (a buffer view or a data: URI): its number */
/* in data's images, added the first time it is used. 0 if it can't be    */
/* read.                                                                  */
static uint32_t stored_image(at_gltf_loader *loader, const cgltf_image *image) {
    size_t index = (size_t)(image - loader->gltf->images);
    if (loader->image_numbers[index] != 0) {
        return loader->image_numbers[index];
    }

    uint8_t *bytes = NULL;
    size_t   size  = 0;

    if (image->buffer_view) {
        const cgltf_buffer_view *view = image->buffer_view;
        if (!view->buffer || !view->buffer->data || view->size == 0) {
            at_gltf_warn(loader, "image %u has no data", (unsigned)index);
            return 0;
        }
        bytes = (uint8_t *)malloc(view->size);
        if (!bytes) {
            return 0;
        }
        memcpy(bytes, (const uint8_t *)view->buffer->data + view->offset, view->size);
        size = view->size;
    } else if (!at_gltf_decode_data_uri(image->uri, &bytes, &size)) {
        at_gltf_warn(loader, "image %u has an invalid data: URI", (unsigned)index);
        return 0;
    }

    loader->image_numbers[index] = add_image(loader, bytes, size);
    return loader->image_numbers[index];
}

/* Where a texture of a material comes from (a path or a stored image) and */
/* how it is sampled. Textures that can't be used are left out.            */
static void read_texture(at_gltf_loader *loader, const cgltf_texture_view *view, char *path,
                         uint32_t *image_number, at_texture_wrap *wrap,
                         at_texture_filter *filter) {
    if (!view->texture) {
        return;
    }

    const cgltf_image *image = view->texture->image;
    if (!image) {
        /* Only in a format of an extension (KTX2, WebP...) */
        at_gltf_warn(loader, "a texture's image format is not supported: left out");
        return;
    }

    if (image->buffer_view || at_gltf_is_data_uri(image->uri)) {
        *image_number = stored_image(loader, image);
    } else if (image->uri) {
        if (!at_gltf_resolve_uri(loader, image->uri, path, AT_MODEL_PATH_MAX)) {
            at_gltf_warn(loader, "texture path is too long, left out: %s", image->uri);
            path[0] = '\0';
        }
    }

    const cgltf_sampler *sampler = view->texture->sampler;
    if (sampler) {
        /* One wrap mode per texture: the horizontal one */
        if ((int)sampler->wrap_s == GLTF_CLAMP_TO_EDGE) {
            *wrap = AT_TEXTURE_WRAP_CLAMP;
        } else if ((int)sampler->wrap_s == GLTF_MIRRORED_REPEAT) {
            *wrap = AT_TEXTURE_WRAP_MIRROR;
        }
        if ((int)sampler->mag_filter == GLTF_NEAREST) {
            *filter = AT_TEXTURE_FILTER_NEAREST;
        }
    }
}

/* ------------------------------------------------------------------------ */
/* Materials                                                                 */
/* ------------------------------------------------------------------------ */

static void convert_material(at_gltf_loader *loader, const cgltf_material *source,
                             uint32_t index, at_model_material_data *out) {
    char fallback[32];
    snprintf(fallback, sizeof(fallback), "material %u", (unsigned)index);

    memset(out, 0, sizeof(*out));
    copy_name(out->name, source->name, fallback);

    at_material *material = &out->material;
    *material = at_material_make();

    /* Base color (glTF's defaults when there is no metallic-roughness block) */
    float color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    float metallic  = 1.0f;
    float roughness = 1.0f;
    if (source->has_pbr_metallic_roughness) {
        const cgltf_pbr_metallic_roughness *pbr = &source->pbr_metallic_roughness;
        memcpy(color, pbr->base_color_factor, sizeof(color));
        metallic  = pbr->metallic_factor;
        roughness = pbr->roughness_factor;

        read_texture(loader, &pbr->base_color_texture, out->base_texture_path,
                     &out->base_texture_image, &out->base_texture_wrap,
                     &out->base_texture_filter);

        /* Texture transform: only scale and offset (no rotation) */
        const cgltf_texture_view *view = &pbr->base_color_texture;
        if (view->texture && view->has_transform) {
            if (fabsf(view->transform.rotation) > 1e-6f) {
                at_gltf_warn(loader, "texture rotation is not supported (material \"%s\")",
                             out->name);
            }
            material->uv_scale  = at_vec2_make(view->transform.scale[0],
                                               view->transform.scale[1]);
            material->uv_offset = at_vec2_make(view->transform.offset[0],
                                               view->transform.offset[1]);
        }
    }
    material->base_color = at_color_rgba(linear_to_srgb(color[0]), linear_to_srgb(color[1]),
                                         linear_to_srgb(color[2]), color[3]);

    /* Highlights from roughness and metallic: smoother surfaces get   */
    /* smaller, stronger highlights; metals get stronger ones. A rough */
    /* approximation, since the 3D renderer is Blinn-Phong, not PBR.   */
    float smoothness    = 1.0f - at_clampf(roughness, 0.0f, 1.0f);
    metallic            = at_clampf(metallic, 0.0f, 1.0f);
    material->specular  = smoothness * (0.5f + 0.5f * metallic);
    material->shininess = 2.0f + 254.0f * smoothness * smoothness * smoothness;

    /* Normal map */
    if (source->normal_texture.texture) {
        read_texture(loader, &source->normal_texture, out->normal_texture_path,
                     &out->normal_texture_image, &out->normal_texture_wrap,
                     &out->normal_texture_filter);
        material->normal_strength = source->normal_texture.scale;
    }

    /* Emission: glTF multiplies the factor by the emissive texture. Without */
    /* texture support, the factor alone would make the whole surface glow,  */
    /* so it is left out when there is a texture.                            */
    if (source->emissive_texture.texture) {
        at_gltf_warn(loader, "emissive textures are not supported yet (material \"%s\")",
                     out->name);
    } else {
        material->emissive = at_color_rgb(linear_to_srgb(source->emissive_factor[0]),
                                          linear_to_srgb(source->emissive_factor[1]),
                                          linear_to_srgb(source->emissive_factor[2]));
        material->emissive_strength = source->has_emissive_strength
                                    ? source->emissive_strength.emissive_strength
                                    : 1.0f;
    }

    /* Transparency */
    if (source->alpha_mode == cgltf_alpha_mode_mask) {
        material->alpha_cutoff = source->alpha_cutoff;
    } else if (source->alpha_mode == cgltf_alpha_mode_blend) {
        material->transparent = true;
    }

    material->double_sided = source->double_sided != 0;
    material->unlit        = source->unlit != 0;
}

bool at_gltf_convert_materials(at_gltf_loader *loader) {
    at_model_data *data  = loader->data;
    cgltf_data    *gltf  = loader->gltf;
    uint32_t       count = (uint32_t)gltf->materials_count;

    /* One more, for the default material that primitives without one use */
    data->materials = (at_model_material_data *)calloc(count + 1, sizeof(*data->materials));
    if (!data->materials) {
        at_gltf_warn(loader, "out of memory");
        return false;
    }

    for (uint32_t i = 0; i < count; ++i) {
        convert_material(loader, &gltf->materials[i], i, &data->materials[i]);
        data->material_count++;
    }
    return true;
}

uint32_t at_gltf_default_material(at_gltf_loader *loader) {
    if (loader->default_material == UINT32_MAX) {
        /* The room for it was made by at_gltf_convert_materials. glTF's */
        /* default material: white, rough, not metallic.                  */
        at_model_material_data *material = &loader->data->materials[loader->data->material_count];
        memset(material, 0, sizeof(*material));
        copy_name(material->name, "default", "default");
        material->material           = at_material_make();
        material->material.specular  = 0.0f;
        material->material.shininess = 2.0f;
        loader->default_material     = loader->data->material_count++;
    }
    return loader->default_material;
}
