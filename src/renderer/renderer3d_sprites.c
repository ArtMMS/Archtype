/* Billboards and sprites of the 3D renderer (see sprite3d.h): each one is a */
/* 1 x 1 quad drawn like any mesh, with a matrix that sizes, places and (for */
/* billboards) turns it toward the camera, and a texture transform that      */
/* picks its part of the image.                                              */

#include "renderer/renderer3d_internal.h"

#include <string.h>

/* ------------------------------------------------------------------------ */
/* The quad                                                                  */
/* ------------------------------------------------------------------------ */

/* From (0, 0) to (1, 1) on the XY plane, facing +Z: the image upright,    */
/* its top-left corner at (0, 1). Sizes and origins scale and move it.     */
bool at_r3d_create_sprites(at_renderer3d *renderer3d) {
    static const float corners[4][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f },
                                         { 1.0f, 1.0f }, { 0.0f, 1.0f } };

    at_vertex3d vertices[4];
    memset(vertices, 0, sizeof(vertices));
    for (int i = 0; i < 4; ++i) {
        vertices[i].position[0] = corners[i][0];
        vertices[i].position[1] = corners[i][1];
        vertices[i].normal[2]   = 1.0f;
        vertices[i].uv[0]       = corners[i][0];
        vertices[i].uv[1]       = 1.0f - corners[i][1]; /* Texture rows go down */
        vertices[i].tangent[0]  = 1.0f;
        vertices[i].tangent[3]  = 1.0f;
    }
    uint32_t indices[6] = { 0, 1, 2, 0, 2, 3 }; /* Counter-clockwise from +Z */

    at_mesh_data data;
    data.vertices     = vertices;
    data.vertex_count = 4;
    data.indices      = indices;
    data.index_count  = 6;

    renderer3d->quad = at_mesh_create(renderer3d->renderer, &data);
    return renderer3d->quad != NULL;
}

void at_r3d_destroy_sprites(at_renderer3d *renderer3d) {
    at_mesh_destroy(renderer3d->renderer, renderer3d->quad);
    renderer3d->quad = NULL;
}

/* ------------------------------------------------------------------------ */
/* Helpers                                                                   */
/* ------------------------------------------------------------------------ */

/* The size in pixels of the material's texture, or 0 x 0 without one */
static void texture_size(const at_material *material, float *width, float *height) {
    uint32_t w = 0;
    uint32_t h = 0;
    if (material->base_texture) {
        at_texture_get_size(material->base_texture, &w, &h);
    }
    *width  = (float)w;
    *height = (float)h;
}

/* The source rectangle in texels: the whole texture when it is empty */
static at_rect source_rect(at_rect source, float texture_width, float texture_height) {
    if (source.width <= 0.0f || source.height <= 0.0f) {
        return at_rect_make(0.0f, 0.0f, texture_width, texture_height);
    }
    return source;
}

/* The size to draw: a missing side follows the source's shape, and with */
/* none given the image is 1 unit tall                                   */
static at_vec2 resolve_size(at_vec2 size, at_rect source) {
    float aspect = source.width > 0.0f && source.height > 0.0f ? source.width / source.height
                                                               : 1.0f;
    if (size.x <= 0.0f && size.y <= 0.0f) {
        return at_vec2_make(aspect, 1.0f);
    }
    if (size.x <= 0.0f) {
        return at_vec2_make(size.y * aspect, size.y);
    }
    if (size.y <= 0.0f) {
        return at_vec2_make(size.x, size.x / aspect);
    }
    return size;
}

/* A copy of the material whose texture transform shows source (flipped */
/* if asked). The quad's UVs go from 0 to 1, top to bottom.             */
static at_material source_material(const at_material *material, at_rect source,
                                   float texture_width, float texture_height, bool flip_x,
                                   bool flip_y) {
    at_material result = *material;
    result.uv_scale    = at_vec2_make(1.0f, 1.0f);
    result.uv_offset   = at_vec2_zero();

    if (texture_width > 0.0f && texture_height > 0.0f) {
        result.uv_scale  = at_vec2_make(source.width / texture_width,
                                        source.height / texture_height);
        result.uv_offset = at_vec2_make(source.x / texture_width, source.y / texture_height);
    }
    if (flip_x) {
        result.uv_offset.x += result.uv_scale.x;
        result.uv_scale.x   = -result.uv_scale.x;
    }
    if (flip_y) {
        result.uv_offset.y += result.uv_scale.y;
        result.uv_scale.y   = -result.uv_scale.y;
    }
    return result;
}

/* The matrix whose columns are right, up and normal (as given, so their */
/* lengths size the quad), with the origin point at position             */
static at_mat4 quad_matrix(at_vec3 right, at_vec3 up, at_vec3 normal, at_vec3 position,
                           at_vec2 origin) {
    at_vec3 corner = at_vec3_sub(position, at_vec3_add(at_vec3_scale(right, origin.x),
                                                       at_vec3_scale(up, origin.y)));
    at_mat4 m = at_mat4_identity();
    m.m[0][0] = right.x;  m.m[0][1] = right.y;  m.m[0][2] = right.z;
    m.m[1][0] = up.x;     m.m[1][1] = up.y;     m.m[1][2] = up.z;
    m.m[2][0] = normal.x; m.m[2][1] = normal.y; m.m[2][2] = normal.z;
    m.m[3][0] = corner.x; m.m[3][1] = corner.y; m.m[3][2] = corner.z;
    return m;
}

/* ------------------------------------------------------------------------ */
/* Drawing                                                                   */
/* ------------------------------------------------------------------------ */

void at_renderer3d_draw_billboard(at_renderer3d *renderer3d, const at_billboard *billboard) {
    if (!renderer3d || !billboard || !at_r3d_check_active(renderer3d)) {
        return;
    }

    float tex_w, tex_h;
    texture_size(&billboard->material, &tex_w, &tex_h);
    at_rect source = source_rect(billboard->source, tex_w, tex_h);
    at_vec2 size   = resolve_size(billboard->size, source);

    /* Flat to the screen: the camera's own right and up (all billboards  */
    /* share them, so they line up with each other and never bend near    */
    /* the edges of the screen). Upright: the camera's right, made level. */
    const at_camera3d *camera = &renderer3d->camera;
    at_vec3            right  = at_camera3d_right(camera);
    at_vec3            up     = at_camera3d_up(camera);

    if (billboard->mode == AT_BILLBOARD_UPRIGHT) {
        right = at_vec3_make(right.x, 0.0f, right.z);
        if (at_vec3_length_sq(right) < 1e-8f) {
            right = at_vec3_make(1.0f, 0.0f, 0.0f);
        }
        right = at_vec3_normalize(right);
        up    = at_vec3_up();
    } else if (billboard->rotation != 0.0f) {
        float   c       = cosf(billboard->rotation);
        float   s       = sinf(billboard->rotation);
        at_vec3 turned  = at_vec3_add(at_vec3_scale(right, c), at_vec3_scale(up, s));
        up              = at_vec3_sub(at_vec3_scale(up, c), at_vec3_scale(right, s));
        right           = turned;
    }

    /* Toward the camera: lights it like a surface facing the viewer */
    at_vec3 normal = at_vec3_cross(right, up);
    at_mat4 model  = quad_matrix(at_vec3_scale(right, size.x), at_vec3_scale(up, size.y),
                                 normal, billboard->position, billboard->origin);

    at_material material = source_material(&billboard->material, source, tex_w, tex_h,
                                           billboard->flip_x, billboard->flip_y);

    /* Sorted by its position, not the quad's corner */
    at_r3d_add_mesh(renderer3d, renderer3d->quad, model, &material, billboard->position);
}

void at_renderer3d_draw_sprite(at_renderer3d *renderer3d, const at_sprite3d *sprite) {
    if (!renderer3d || !sprite || !at_r3d_check_active(renderer3d)) {
        return;
    }

    float tex_w, tex_h;
    texture_size(&sprite->material, &tex_w, &tex_h);
    at_rect source = source_rect(sprite->source, tex_w, tex_h);
    at_vec2 size   = resolve_size(sprite->size, source);

    /* In the sprite's plane: sized, with the origin point at (0, 0), */
    /* then placed by its transform                                   */
    at_mat4 local = quad_matrix(at_vec3_make(size.x, 0.0f, 0.0f),
                                at_vec3_make(0.0f, size.y, 0.0f),
                                at_vec3_make(0.0f, 0.0f, 1.0f), at_vec3_zero(), sprite->origin);
    at_mat4 model = at_mat4_mul(sprite->transform, local);

    at_material material = source_material(&sprite->material, source, tex_w, tex_h,
                                           sprite->flip_x, sprite->flip_y);

    /* Sorted by where its origin point ends up */
    at_vec3 sort_point = at_vec3_make(sprite->transform.m[3][0], sprite->transform.m[3][1],
                                      sprite->transform.m[3][2]);
    at_r3d_add_mesh(renderer3d, renderer3d->quad, model, &material, sort_point);
}
