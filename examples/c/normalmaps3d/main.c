/*
 * 3D normal maps example: a brick wall, a brick cube, a tiled floor and a
 * hammered metal sphere, lit by a light that circles in front of them.
 * Their relief is only in normal maps (all the faces are flat), so turn
 * the maps off to see the plain shapes underneath.
 *
 * The textures are made by code: a height for every pixel (bricks and
 * mortar, tiles, dents), turned into a color texture and a normal map.
 *
 *   Right mouse button (hold): look around
 *   W A S D:                   move
 *   E or Space / Q or Ctrl:    up / down
 *   Shift (hold):              faster
 *   Mouse wheel:               change the speed
 *   N:                         normal maps on / off
 *   - and =:                   weaker / stronger normal maps
 *   P:                         pause the light
 *   R:                         reset the camera
 *   Esc:                       quit
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include <archtype/archtype.h>

#define WINDOW_TITLE "Archtype - Normal Maps 3D"
#define TEXTURE_SIZE 256 /* Every generated texture is square, this size */

/* ------------------------------------------------------------------------ */
/* Generated textures                                                        */
/* ------------------------------------------------------------------------ */

/* A pattern: the height (0 to 1) and the color of each pixel */
typedef struct pattern {
    float   *heights; /* TEXTURE_SIZE * TEXTURE_SIZE */
    uint8_t *colors;  /* RGBA, sRGB                   */
} pattern;

static uint32_t hash2(int x, int y) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h          = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

/* 0 to 1, from a hash */
static float random01(int x, int y) {
    return (float)(hash2(x, y) & 0xFFFF) / 65535.0f;
}

static void set_color(pattern *p, int x, int y, float r, float g, float b) {
    uint8_t *pixel = &p->colors[(y * TEXTURE_SIZE + x) * 4];
    pixel[0]       = (uint8_t)(at_clampf(r, 0.0f, 1.0f) * 255.0f + 0.5f);
    pixel[1]       = (uint8_t)(at_clampf(g, 0.0f, 1.0f) * 255.0f + 0.5f);
    pixel[2]       = (uint8_t)(at_clampf(b, 0.0f, 1.0f) * 255.0f + 0.5f);
    pixel[3]       = 255;
}

/* How far a pixel is inside a rectangle of cells (in pixels), 0 at its */
/* edge, for bevels                                                     */
static float inside_cell(int x, int y, int cell_x, int cell_y, int width, int height) {
    int left   = x - cell_x;
    int top    = y - cell_y;
    int right  = cell_x + width - 1 - x;
    int bottom = cell_y + height - 1 - y;
    int nearest = left < right ? left : right;
    nearest     = nearest < top ? nearest : top;
    nearest     = nearest < bottom ? nearest : bottom;
    return (float)nearest;
}

/* Bricks: 4 per row, 8 rows, every other row shifted by half a brick */
static void make_bricks(pattern *p) {
    const int brick_w = TEXTURE_SIZE / 4;
    const int brick_h = TEXTURE_SIZE / 8;
    const int mortar  = 3;
    const int bevel   = 5;

    for (int y = 0; y < TEXTURE_SIZE; ++y) {
        int row   = y / brick_h;
        int shift = (row % 2) * (brick_w / 2);
        for (int x = 0; x < TEXTURE_SIZE; ++x) {
            int sx     = (x + shift) % TEXTURE_SIZE;
            int column = sx / brick_w;
            float in   = inside_cell(sx, y, column * brick_w, row * brick_h, brick_w, brick_h)
                       - (float)mortar;

            float grain = random01(x, y) * 0.06f;
            if (in < 0.0f) {
                /* Mortar: low and grey */
                p->heights[y * TEXTURE_SIZE + x] = grain * 0.5f;
                set_color(p, x, y, 0.55f + grain, 0.53f + grain, 0.50f + grain);
            } else {
                /* Brick: rounded edges, a reddish color of its own */
                float edge  = at_clampf(in / (float)bevel, 0.0f, 1.0f);
                float round = edge * (2.0f - edge); /* Eases toward the top */
                float tone  = random01(column, row) * 0.25f;
                p->heights[y * TEXTURE_SIZE + x] = 0.35f + 0.65f * round + grain;
                set_color(p, x, y, 0.55f + tone + grain, 0.24f + tone * 0.4f + grain,
                          0.17f + tone * 0.2f + grain);
            }
        }
    }
}

/* Tiles: 4 x 4, with thin grooves between them */
static void make_tiles(pattern *p) {
    const int tile  = TEXTURE_SIZE / 4;
    const int grout = 2;
    const int bevel = 4;

    for (int y = 0; y < TEXTURE_SIZE; ++y) {
        for (int x = 0; x < TEXTURE_SIZE; ++x) {
            int   tx    = x / tile;
            int   ty    = y / tile;
            float in    = inside_cell(x, y, tx * tile, ty * tile, tile, tile) - (float)grout;
            float shade = ((tx + ty) % 2) ? 0.78f : 0.70f;

            if (in < 0.0f) {
                p->heights[y * TEXTURE_SIZE + x] = 0.0f;
                set_color(p, x, y, 0.30f, 0.29f, 0.28f);
            } else {
                float edge = at_clampf(in / (float)bevel, 0.0f, 1.0f);
                p->heights[y * TEXTURE_SIZE + x] = edge * (2.0f - edge);
                set_color(p, x, y, shade, shade * 0.97f, shade * 0.92f);
            }
        }
    }
}

/* Hammered metal: round dents on a grid, each a little off its place */
static void make_dents(pattern *p) {
    const int   cells  = 8;
    const int   cell   = TEXTURE_SIZE / cells;
    const float radius = (float)cell * 0.45f;

    for (int y = 0; y < TEXTURE_SIZE; ++y) {
        for (int x = 0; x < TEXTURE_SIZE; ++x) {
            float height = 1.0f;

            /* The dents of this cell and its neighbors (they may overlap) */
            int cx = x / cell;
            int cy = y / cell;
            for (int ny = cy - 1; ny <= cy + 1; ++ny) {
                for (int nx = cx - 1; nx <= cx + 1; ++nx) {
                    int   wx       = (nx + cells) % cells;
                    int   wy       = (ny + cells) % cells;
                    float center_x = ((float)nx + 0.3f + random01(wx, wy) * 0.4f) * (float)cell;
                    float center_y = ((float)ny + 0.3f + random01(wy, wx) * 0.4f) * (float)cell;
                    float dx       = (float)x - center_x;
                    float dy       = (float)y - center_y;
                    float d2       = (dx * dx + dy * dy) / (radius * radius);
                    if (d2 < 1.0f) {
                        height = at_minf(height, 1.0f - sqrtf(1.0f - d2) * 0.8f);
                    }
                }
            }

            p->heights[y * TEXTURE_SIZE + x] = height;
            set_color(p, x, y, 0.80f, 0.80f, 0.82f);
        }
    }
}

/* A normal map from heights: each pixel tilts toward where its        */
/* neighbors are lower. Red is +X (right in the image), green is up in */
/* the image, blue points out of the surface. bumpiness scales the     */
/* slopes. Wraps around the edges, so the texture tiles.               */
static at_texture *make_normal_map(at_renderer *renderer, const float *heights,
                                   float bumpiness) {
    uint8_t *pixels = (uint8_t *)malloc(TEXTURE_SIZE * TEXTURE_SIZE * 4);
    if (!pixels) {
        return NULL;
    }

    const int mask = TEXTURE_SIZE - 1; /* TEXTURE_SIZE is a power of two */
    for (int y = 0; y < TEXTURE_SIZE; ++y) {
        for (int x = 0; x < TEXTURE_SIZE; ++x) {
            float left  = heights[y * TEXTURE_SIZE + ((x - 1) & mask)];
            float right = heights[y * TEXTURE_SIZE + ((x + 1) & mask)];
            float above = heights[((y - 1) & mask) * TEXTURE_SIZE + x];
            float below = heights[((y + 1) & mask) * TEXTURE_SIZE + x];

            /* Slopes to the right and upward (image rows grow downward) */
            float slope_x  = (right - left) * 0.5f * bumpiness;
            float slope_up = (above - below) * 0.5f * bumpiness;

            at_vec3 normal = at_vec3_normalize(at_vec3_make(-slope_x, -slope_up, 1.0f));

            uint8_t *pixel = &pixels[(y * TEXTURE_SIZE + x) * 4];
            pixel[0]       = (uint8_t)((normal.x * 0.5f + 0.5f) * 255.0f + 0.5f);
            pixel[1]       = (uint8_t)((normal.y * 0.5f + 0.5f) * 255.0f + 0.5f);
            pixel[2]       = (uint8_t)((normal.z * 0.5f + 0.5f) * 255.0f + 0.5f);
            pixel[3]       = 255;
        }
    }

    at_texture_options options = { 0 };
    options.color_space        = AT_TEXTURE_COLOR_SPACE_LINEAR; /* Directions, not colors */
    options.mipmaps            = true;

    at_texture *texture = at_texture_create(renderer, TEXTURE_SIZE, TEXTURE_SIZE, pixels,
                                            &options);
    free(pixels);
    return texture;
}

static at_texture *make_color_texture(at_renderer *renderer, const uint8_t *colors) {
    at_texture_options options = { 0 };
    options.color_space        = AT_TEXTURE_COLOR_SPACE_SRGB;
    options.mipmaps            = true;
    return at_texture_create(renderer, TEXTURE_SIZE, TEXTURE_SIZE, colors, &options);
}

/* A color texture and a normal map from a pattern */
typedef struct surface {
    at_texture *color;
    at_texture *normal;
} surface;

static bool make_surface(at_renderer *renderer, void (*fill)(pattern *), float bumpiness,
                         surface *out) {
    pattern p;
    p.heights = (float *)malloc(TEXTURE_SIZE * TEXTURE_SIZE * sizeof(float));
    p.colors  = (uint8_t *)malloc(TEXTURE_SIZE * TEXTURE_SIZE * 4);

    bool ok = p.heights && p.colors;
    if (ok) {
        fill(&p);
        out->color  = make_color_texture(renderer, p.colors);
        out->normal = make_normal_map(renderer, p.heights, bumpiness);
        ok          = out->color && out->normal;
    }

    free(p.heights);
    free(p.colors);
    return ok;
}

static void destroy_surface(at_renderer *renderer, surface *s) {
    at_texture_destroy(renderer, s->normal);
    at_texture_destroy(renderer, s->color);
}

/* ------------------------------------------------------------------------ */
/* Scene                                                                     */
/* ------------------------------------------------------------------------ */

typedef struct scene {
    at_mesh *cube;   /* 1 x 1 x 1 */
    at_mesh *sphere; /* Radius 1  */
    at_mesh *floor;
    surface  bricks;
    surface  tiles;
    surface  dents;
} scene;

static at_mat4 make_model(at_vec3 position, at_quat rotation, at_vec3 scale) {
    at_transform transform = at_transform_identity();
    transform.position     = position;
    transform.rotation     = rotation;
    transform.scale        = scale;
    return at_transform_to_mat4(transform);
}

/* A material with a surface's textures; the normal map only if enabled */
static at_material surface_material(const surface *s, bool normal_maps, float strength) {
    at_material material     = at_material_make();
    material.base_texture    = s->color;
    material.normal_texture  = normal_maps ? s->normal : NULL;
    material.normal_strength = strength;
    return material;
}

/* Where the light is: circling in front of the wall and the objects */
static at_vec3 light_position(float time) {
    return at_vec3_make(cosf(time * 0.7f) * 3.5f, 1.4f + 0.6f * sinf(time * 1.1f),
                        -1.2f + sinf(time * 0.7f) * 2.0f);
}

static void draw_scene(at_renderer3d *r3d, const scene *s, bool normal_maps, float strength,
                       float light_time, float time) {
    /* Lights: a warm lamp that moves (it shows the relief best, as the  */
    /* highlights and shadows of each bump move with it), and a dim moon */
    at_vec3        lamp_position = light_position(light_time);
    at_point_light lamp          = at_point_light_make(lamp_position, at_color_hex(0xFFD9A8FF),
                                                       12.0f, 12.0f);
    at_renderer3d_add_point_light(r3d, &lamp);

    at_directional_light moon = at_directional_light_make(at_vec3_make(0.4f, -1.0f, -0.6f),
                                                          at_color_hex(0xA8BCFFFF), 0.25f);
    at_renderer3d_add_directional_light(r3d, &moon);

    /* The lamp itself, a small glowing sphere */
    at_material bulb = at_material_make();
    bulb.base_color  = at_color_hex(0xFFE2B8FF);
    bulb.unlit       = true;
    at_renderer3d_draw_mesh_ex(r3d, s->sphere,
                               make_model(lamp_position, at_quat_identity(),
                                          at_vec3_make(0.1f, 0.1f, 0.1f)),
                               &bulb);

    /* Floor: 1 x 1 tiles */
    at_material floor = surface_material(&s->tiles, normal_maps, strength);
    floor.uv_scale    = at_vec2_make(5.0f, 5.0f);
    floor.specular    = 0.5f;
    floor.shininess   = 64.0f;
    at_renderer3d_draw_mesh_ex(r3d, s->floor, at_mat4_identity(), &floor);

    /* Wall: a flat box, its front face covered in bricks */
    at_material wall = surface_material(&s->bricks, normal_maps, strength);
    wall.uv_scale    = at_vec2_make(6.0f, 2.0f);
    wall.specular    = 0.1f;
    at_renderer3d_draw_mesh_ex(r3d, s->cube,
                               make_model(at_vec3_make(0.0f, 2.0f, -4.2f), at_quat_identity(),
                                          at_vec3_make(12.0f, 4.0f, 0.4f)),
                               &wall);

    /* A brick cube, turning slowly */
    at_material block = surface_material(&s->bricks, normal_maps, strength);
    block.specular    = 0.1f;
    at_renderer3d_draw_mesh_ex(r3d, s->cube,
                               make_model(at_vec3_make(-2.5f, 0.75f, 0.0f),
                                          at_quat_from_axis_angle(at_vec3_up(), time * 0.25f),
                                          at_vec3_make(1.5f, 1.5f, 1.5f)),
                               &block);

    /* A hammered metal sphere: shiny, so the dents catch highlights */
    at_material metal = surface_material(&s->dents, normal_maps, strength);
    metal.uv_scale    = at_vec2_make(4.0f, 2.0f); /* Round dents: u goes twice as far */
    metal.specular    = 1.0f;
    metal.shininess   = 96.0f;
    at_renderer3d_draw_mesh_ex(r3d, s->sphere,
                               make_model(at_vec3_make(2.5f, 1.0f, 0.0f), at_quat_identity(),
                                          at_vec3_one()),
                               &metal);
}

static bool create_scene(at_renderer *renderer, scene *s) {
    s->cube   = at_mesh_create_cube(renderer, at_vec3_one());
    s->sphere = at_mesh_create_sphere(renderer, 1.0f, 64, 32);
    s->floor  = at_mesh_create_plane(renderer, 20.0f, 20.0f, 1, 1);

    return s->cube && s->sphere && s->floor
        && make_surface(renderer, make_bricks, 6.0f, &s->bricks)
        && make_surface(renderer, make_tiles, 5.0f, &s->tiles)
        && make_surface(renderer, make_dents, 10.0f, &s->dents);
}

static void destroy_scene(at_renderer *renderer, scene *s) {
    destroy_surface(renderer, &s->dents);
    destroy_surface(renderer, &s->tiles);
    destroy_surface(renderer, &s->bricks);
    at_mesh_destroy(renderer, s->floor);
    at_mesh_destroy(renderer, s->sphere);
    at_mesh_destroy(renderer, s->cube);
}

/* ------------------------------------------------------------------------ */
/* Camera and HUD                                                            */
/* ------------------------------------------------------------------------ */

static void reset_camera(at_camera3d *camera, at_fly_camera *fly) {
    *camera          = at_camera3d_make();
    camera->position = at_vec3_make(0.0f, 2.5f, 6.5f);
    at_camera3d_look_at(camera, at_vec3_make(0.0f, 1.2f, -1.5f), at_vec3_up());

    float speed = fly->speed; /* Keep the chosen speed */
    *fly        = at_fly_camera_make();
    fly->speed  = speed;
    at_fly_camera_sync(fly, camera);
}

static void draw_hud(at_renderer2d *r2d, const at_font *font, float width, float height,
                     bool normal_maps, float strength, bool paused,
                     const at_fly_camera *fly, uint32_t fps) {
    const float scale   = 2.0f;
    const float margin  = 8.0f;
    const float padding = 8.0f;

    char text[512];
    snprintf(text, sizeof(text),
             "%u FPS\n"
             "N: normal maps %s\n"
             "- and =: strength %.2f\n"
             "P: light %s\n"
             "\n"
             "Hold right mouse: look   WASD: move   E/Q: up/down\n"
             "Shift: faster   Wheel: speed   R: reset   Esc: quit",
             (unsigned)fps, normal_maps ? "ON" : "OFF", (double)strength,
             paused ? "paused" : "moving");

    at_vec2 size = at_font_measure(font, text, scale);
    at_vec2 box  = at_vec2_make(size.x + 2.0f * padding, size.y + 2.0f * padding);
    float   left = -width * 0.5f + margin;
    float   top  =  height * 0.5f - margin;

    at_renderer2d_draw_rect(r2d, at_vec2_make(left + box.x * 0.5f, top - box.y * 0.5f), box,
                            0.0f, at_color_rgba(0.0f, 0.0f, 0.0f, 0.55f));
    at_renderer2d_draw_text(r2d, font, text, at_vec2_make(left + padding, top - padding),
                            scale, at_color_white());

    /* Crosshair while looking around */
    if (fly->looking) {
        at_renderer2d_draw_rect(r2d, at_vec2_zero(), at_vec2_make(12.0f, 2.0f), 0.0f,
                                at_color_white());
        at_renderer2d_draw_rect(r2d, at_vec2_zero(), at_vec2_make(2.0f, 12.0f), 0.0f,
                                at_color_white());
    }
}

/* ------------------------------------------------------------------------ */
/* Main                                                                      */
/* ------------------------------------------------------------------------ */

int main(void) {
    if (!at_platform_init()) {
        return 1;
    }

    at_window_desc window_desc = {
        .title     = WINDOW_TITLE,
        .width     = 1280,
        .height    = 720,
        .resizable = true,
    };

    at_window *window = at_window_create(&window_desc);
    if (!window) {
        at_platform_shutdown();
        return 1;
    }

    at_renderer_desc renderer_desc = {
        .window            = window,
        .app_name          = "Normal Maps 3D Example",
        .enable_validation = true,
        .vsync             = true,
    };

    at_renderer *renderer = at_renderer_create(&renderer_desc);
    if (!renderer) {
        at_window_destroy(window);
        at_platform_shutdown();
        return 1;
    }

    scene          world    = { 0 };
    bool           world_ok = create_scene(renderer, &world);
    at_renderer3d *r3d      = at_renderer3d_create(renderer);
    at_renderer2d *r2d      = at_renderer2d_create(renderer, NULL);
    at_font       *font     = at_font_create_default(renderer);

    if (world_ok && r3d && r2d && font) {
        /* Dusk: dim ambient light, so the lamp does most of the work */
        at_renderer_set_clear_color(renderer, 0.06f, 0.07f, 0.11f, 1.0f);
        at_renderer3d_set_ambient(r3d, at_color_hex(0x3A4260FF), at_color_hex(0x1A1A1EFF),
                                  0.6f);

        at_camera3d   camera = at_camera3d_make();
        at_fly_camera fly    = at_fly_camera_make();
        reset_camera(&camera, &fly);

        bool        normal_maps = true;
        float       strength    = 1.0f;
        bool        paused      = false;
        float       light_time  = 0.0f;
        at_camera2d hud_camera  = at_camera2d_make();
        double      last_time   = at_platform_get_time();
        double      fps_timer   = 0.0;
        uint32_t    frames      = 0;
        uint32_t    fps         = 0;

        while (!at_window_should_close(window)) {
            at_platform_poll_events();

            if (at_window_is_minimized(window)) {
                at_platform_wait_events();
                last_time = at_platform_get_time();
                continue;
            }

            double now = at_platform_get_time();
            float  dt  = (float)(now - last_time);
            last_time  = now;

            fps_timer += dt;
            frames++;
            if (fps_timer >= 1.0) {
                fps       = frames;
                frames    = 0;
                fps_timer = 0.0;
            }

            /* Input */
            if (at_window_was_key_pressed(window, AT_KEY_ESCAPE)) {
                at_window_request_close(window);
            }
            if (at_window_was_key_pressed(window, AT_KEY_R)) {
                reset_camera(&camera, &fly);
            }
            if (at_window_was_key_pressed(window, AT_KEY_N)) {
                normal_maps = !normal_maps;
            }
            if (at_window_was_key_pressed(window, AT_KEY_P)) {
                paused = !paused;
            }
            if (at_window_was_key_pressed(window, AT_KEY_MINUS)) {
                strength = at_maxf(strength - 0.25f, 0.0f);
            }
            if (at_window_was_key_pressed(window, AT_KEY_EQUALS)) {
                strength = at_minf(strength + 0.25f, 3.0f);
            }
            if (!paused) {
                light_time += dt;
            }

            at_fly_camera_update(&fly, &camera, window, dt);

            if (!at_renderer_begin_frame(renderer)) {
                continue;
            }

            uint32_t width  = 0;
            uint32_t height = 0;
            at_renderer_get_size(renderer, &width, &height);

            at_renderer3d_begin(r3d, &camera);
            draw_scene(r3d, &world, normal_maps, strength, light_time, (float)now);
            at_renderer3d_end(r3d);

            at_renderer2d_begin(r2d, &hud_camera);
            draw_hud(r2d, font, (float)width, (float)height, normal_maps, strength, paused,
                     &fly, fps);
            at_renderer2d_end(r2d);

            at_renderer_end_frame(renderer);
        }
    }

    /* Destroy in reverse order of creation */
    at_window_set_mouse_captured(window, false);
    at_font_destroy(renderer, font);
    at_renderer2d_destroy(r2d);
    at_renderer3d_destroy(r3d);
    destroy_scene(renderer, &world);
    at_renderer_destroy(renderer);
    at_window_destroy(window);
    at_platform_shutdown();
    return 0;
}