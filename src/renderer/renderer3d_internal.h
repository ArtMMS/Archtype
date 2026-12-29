#ifndef ARCHTYPE_RENDERER3D_INTERNAL_H
#define ARCHTYPE_RENDERER3D_INTERNAL_H

/* 3D renderer internals shared by renderer3d*.c. Not part of the public API. */
/*                                                                            */
/*   renderer3d.c          creation, begin/end, sorting and drawing meshes    */
/*   renderer3d_lights.c   lights and the ambient light                       */
/*   renderer3d_sky.c      the sky                                            */
/*   renderer3d_shadows.c  shadows of the directional light                   */
/*   renderer3d_sprites.c  billboards and sprites in the world                */
/*   renderer3d_wireframe.c  meshes drawn as their edges                      */

#include "archtype/renderer/renderer3d.h"
#include "renderer/renderer_internal.h"

#include <math.h>

#define AT_RENDERER3D_INITIAL_ITEMS 256

/* One pipeline per combination of these bits (ADDITIVE only with */
/* TRANSPARENT: the other combinations have no pipeline)           */
#define AT_PIPELINE3D_DOUBLE_SIDED 1u
#define AT_PIPELINE3D_TRANSPARENT  2u
#define AT_PIPELINE3D_ADDITIVE     4u
#define AT_PIPELINE3D_COUNT        8u

/* Lights as the shaders read them: colors already linear and multiplied */
/* by the intensity, directions normalized.                              */
typedef struct at_gpu_directional_light {
    float direction[4]; /* xyz: where the light travels */
    float color[4];     /* rgb                          */
} at_gpu_directional_light;

typedef struct at_gpu_point_light {
    float position_range[4]; /* xyz: position, w: range */
    float color[4];          /* rgb                     */
} at_gpu_point_light;

typedef struct at_gpu_spot_light {
    float position_range[4];      /* xyz: position, w: range                      */
    float direction_cos_outer[4]; /* xyz: where it points, w: cos(outer angle)    */
    float color_cos_inner[4];     /* rgb: color, w: cos(inner angle)              */
} at_gpu_spot_light;

/* Set 0, binding 0: what every mesh of a pass shares. Must match "uniform */
/* Frame" in renderer3d.frag (std140: every member is a vec4, a mat4 or an */
/* array of structs of vec4, so there is no padding to add).               */
typedef struct at_frame_uniforms3d {
    at_mat4                  view_projection;
    float                    camera_position[4]; /* xyz                              */
    float                    ambient_sky[4];     /* rgb: light on faces up           */
    float                    ambient_ground[4];  /* rgb: light on faces down         */
    uint32_t                 light_counts[4];    /* directional, point, spot, and w: */
                                                 /* shadowing directional + 1 (0:    */
                                                 /* no shadows)                      */
    at_mat4                  shadow_matrix;      /* World -> shadow map (light's     */
                                                 /* view and projection)             */
    float                    shadow_params[4];   /* 1 / resolution, normal offset    */
                                                 /* (world units), PCF radius,       */
                                                 /* strength                         */
    float                    shadow_range[4];    /* Max distance from the camera,    */
                                                 /* distance where they start fading */
    at_gpu_directional_light directional[AT_RENDERER3D_MAX_DIRECTIONAL_LIGHTS];
    at_gpu_point_light       point[AT_RENDERER3D_MAX_POINT_LIGHTS];
    at_gpu_spot_light        spot[AT_RENDERER3D_MAX_SPOT_LIGHTS];
} at_frame_uniforms3d;

/* One mesh waiting for end */
typedef struct at_draw_item3d {
    const at_mesh *mesh;
    at_mat4        model;
    at_material    material;
    uint32_t       pipeline; /* AT_PIPELINE3D_* bits                     */
    uint32_t       sequence; /* Order it was drawn in: keeps ties in order */
    float          distance; /* From the camera to its sort point, squared */
} at_draw_item3d;

struct at_renderer3d {
    at_renderer         *renderer;
    at_pipeline         *pipelines[AT_PIPELINE3D_COUNT];
    at_texture          *white_texture;  /* For materials without a texture    */
    at_texture          *flat_texture;   /* For materials without a normal map */

    /* One uniform buffer per pass of a frame: each pass has its own camera */
    /* and lights                                                           */
    at_buffer           *frame_buffers[AT_RENDERER3D_MAX_PASSES];
    uint64_t             frame_number; /* Renderer frame the counts belong to */
    uint32_t             pass_count;   /* Passes drawn this frame             */
    at_renderer3d_stats  stats;        /* This frame so far                   */

    /* Collected since begin */
    at_draw_item3d      *items;
    uint32_t             item_count;
    uint32_t             item_capacity;
    at_camera3d          camera;

    at_directional_light directional_lights[AT_RENDERER3D_MAX_DIRECTIONAL_LIGHTS];
    at_point_light       point_lights[AT_RENDERER3D_MAX_POINT_LIGHTS];
    at_spot_light        spot_lights[AT_RENDERER3D_MAX_SPOT_LIGHTS];
    uint32_t             directional_count;
    uint32_t             point_count;
    uint32_t             spot_count;

    /* Settings */
    at_color             ambient_sky;
    at_color             ambient_ground;
    float                ambient_intensity;
    bool                 uses_lights; /* A light was added once: no default sun */

    /* Sky (renderer3d_sky.c) */
    at_sky               sky;
    at_pipeline         *sky_pipeline;
    uint64_t             sky_destination; /* Where the sky was last drawn      */
                                          /* (renderer's destination_id)       */

    /* Billboards and sprites (renderer3d_sprites.c): a 1 x 1 quad */
    at_mesh             *quad;

    /* Wireframe (renderer3d_wireframe.c): one-sided and double-sided     */
    /* pipelines, NULL when the GPU can't draw edges                      */
    at_pipeline         *wire_pipelines[2];
    at_wireframe_mode    wireframe_mode;
    at_color             wireframe_color;

    /* Shadows (renderer3d_shadows.c) */
    at_shadow_settings   shadows;
    at_pipeline         *shadow_pipeline;
    at_texture          *shadow_map;        /* Depth image, compare sampler        */
    uint32_t             shadow_resolution; /* Size of shadow_map                  */
    VkFormat             shadow_format;
    bool                 shadow_linear;     /* The GPU filters shadow_map linearly */

    bool                 active;
    bool                 inactive_warned;
    bool                 passes_warned;
    bool                 lights_warned;
};

/* ------------------------------------------------------------------------ */
/* Small helpers                                                             */
/* ------------------------------------------------------------------------ */

static inline void at_r3d_set4(float out[4], float x, float y, float z, float w) {
    out[0] = x;
    out[1] = y;
    out[2] = z;
    out[3] = w;
}

static inline float at_r3d_srgb_to_linear(float c) {
    if (c <= 0.04045f) {
        return c / 12.92f;
    }
    return powf((c + 0.055f) / 1.055f, 2.4f);
}

/* A color for the shaders: linear, times the intensity; w as given */
static inline void at_r3d_linear_color(float out[4], at_color color, float intensity, float w) {
    float k = at_maxf(intensity, 0.0f);
    at_r3d_set4(out, at_r3d_srgb_to_linear(color.r) * k, at_r3d_srgb_to_linear(color.g) * k,
                at_r3d_srgb_to_linear(color.b) * k, w);
}

/* Unit direction; straight down if it has no length */
static inline at_vec3 at_r3d_unit_direction(at_vec3 direction) {
    at_vec3 unit = at_vec3_normalize(direction);
    return at_vec3_length_sq(unit) > 0.0f ? unit : at_vec3_make(0.0f, -1.0f, 0.0f);
}

/* Warns once that something was added outside begin/end; false if so */
bool at_r3d_check_active(at_renderer3d *renderer3d);

/* Collects a mesh to draw at end, like at_renderer3d_draw_mesh_ex, sorted  */
/* among transparent meshes by sort_point (a world position) instead of the */
/* model's origin                                                           */
void at_r3d_add_mesh(at_renderer3d *renderer3d, const at_mesh *mesh, at_mat4 model,
                     const at_material *material, at_vec3 sort_point);

/* ------------------------------------------------------------------------ */
/* Billboards and sprites (renderer3d_sprites.c)                             */
/* ------------------------------------------------------------------------ */

bool at_r3d_create_sprites(at_renderer3d *renderer3d);
void at_r3d_destroy_sprites(at_renderer3d *renderer3d);

/* ------------------------------------------------------------------------ */
/* Wireframe (renderer3d_wireframe.c)                                        */
/* ------------------------------------------------------------------------ */

/* Without GPU support, creates nothing and still succeeds */
bool at_r3d_create_wireframe(at_renderer3d *renderer3d);
void at_r3d_destroy_wireframe(at_renderer3d *renderer3d);

/* True if the item is drawn only as its edges (not filled) */
bool at_r3d_wire_only(const at_renderer3d *renderer3d, const at_draw_item3d *item);

/* After the pass's meshes: the edges of every item drawn as edges only  */
/* (in its base color), and, with AT_WIREFRAME_OVERLAY, of every other   */
/* one (in the overlay color). Binds its own pipelines.                  */
void at_r3d_draw_wireframe(at_renderer3d *renderer3d);

/* ------------------------------------------------------------------------ */
/* Lights (renderer3d_lights.c)                                              */
/* ------------------------------------------------------------------------ */

/* The directional lights the pass uses: the ones added, or the default */
/* sun until the first light was added. Returns how many.               */
uint32_t at_r3d_directional_lights(const at_renderer3d *renderer3d,
                                   const at_directional_light **lights,
                                   at_directional_light *default_sun);

/* The pass's lights and ambient light, as the shaders read them */
void at_r3d_fill_lights(const at_renderer3d *renderer3d, at_frame_uniforms3d *frame);

/* ------------------------------------------------------------------------ */
/* Sky (renderer3d_sky.c)                                                    */
/* ------------------------------------------------------------------------ */

bool at_r3d_create_sky(at_renderer3d *renderer3d);
void at_r3d_destroy_sky(at_renderer3d *renderer3d);

/* Draws the sky where nothing was drawn. Binds its own pipeline. */
void at_r3d_draw_sky(at_renderer3d *renderer3d, float aspect);

/* ------------------------------------------------------------------------ */
/* Shadows (renderer3d_shadows.c)                                            */
/* ------------------------------------------------------------------------ */

bool at_r3d_create_shadows(at_renderer3d *renderer3d);
void at_r3d_destroy_shadows(at_renderer3d *renderer3d);

/* At the first begin of a frame: applies a new shadow map resolution */
void at_r3d_update_shadow_map(at_renderer3d *renderer3d);

/* When shadows are on and a directional light casts them: draws the    */
/* sorted opaque meshes into the shadow map and fills the frame's       */
/* shadow fields. Otherwise only marks the frame as without shadows.    */
void at_r3d_render_shadows(at_renderer3d *renderer3d, float aspect, at_frame_uniforms3d *frame);

#endif /* ARCHTYPE_RENDERER3D_INTERNAL_H */
