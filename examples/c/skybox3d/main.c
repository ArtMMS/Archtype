/*
 * 3D sky example: the same scene under different skies, each with the
 * lights to match.
 *
 *   1: a clear day (gradient sky with a sun)
 *   2: a sunset (gradient sky, low orange sun)
 *   3: a starry night (six face textures, made by code, turning slowly)
 *   4: your own skybox images, when they were found at build time:
 *      put right.png, left.png, top.png, bottom.png, front.png and
 *      back.png in examples/c/skybox3d/sky/ and run CMake again
 *   0: no sky (the clear color)
 *
 *   Right mouse button (hold): look around
 *   W A S D:                   move
 *   E or Space / Q or Ctrl:    up / down
 *   Shift (hold):              faster
 *   Mouse wheel:               change the speed
 *   R:                         reset the camera
 *   Esc:                       quit
 *
 * The glass sphere is transparent: the sky shows through it. Fly far
 * away: the sky stays where it is, as if infinitely far.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include <archtype/archtype.h>

#define WINDOW_TITLE "Archtype - Sky 3D"
#define FACE_SIZE    512 /* Pixels per side of each generated night face */

/* ------------------------------------------------------------------------ */
/* The night sky, made by code                                               */
/* ------------------------------------------------------------------------ */

static uint32_t hash3(int x, int y, int z) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u;
    h          = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static float random01(uint32_t h) {
    return (float)(h & 0xFFFF) / 65535.0f;
}

/* Smooth noise in 3D, 0 to 1: random values at whole coordinates, */
/* blended in between                                              */
static float value_noise(at_vec3 p) {
    float fx = floorf(p.x), fy = floorf(p.y), fz = floorf(p.z);
    int   ix = (int)fx, iy = (int)fy, iz = (int)fz;
    float tx = p.x - fx, ty = p.y - fy, tz = p.z - fz;
    tx = tx * tx * (3.0f - 2.0f * tx);
    ty = ty * ty * (3.0f - 2.0f * ty);
    tz = tz * tz * (3.0f - 2.0f * tz);

    float c[2][2][2];
    for (int z = 0; z < 2; ++z) {
        for (int y = 0; y < 2; ++y) {
            for (int x = 0; x < 2; ++x) {
                c[z][y][x] = random01(hash3(ix + x, iy + y, iz + z));
            }
        }
    }
    float x00 = at_lerpf(c[0][0][0], c[0][0][1], tx), x10 = at_lerpf(c[0][1][0], c[0][1][1], tx);
    float x01 = at_lerpf(c[1][0][0], c[1][0][1], tx), x11 = at_lerpf(c[1][1][0], c[1][1][1], tx);
    return at_lerpf(at_lerpf(x00, x10, ty), at_lerpf(x01, x11, ty), tz);
}

/* The night sky's color in a direction (unit), linear */
static at_vec3 night_color(at_vec3 d) {
    /* Dark blue, a little lighter near the horizon; darker below it */
    at_vec3 zenith  = at_vec3_make(0.004f, 0.006f, 0.020f);
    at_vec3 horizon = at_vec3_make(0.020f, 0.028f, 0.065f);
    at_vec3 color   = d.y >= 0.0f ? at_vec3_lerp(horizon, zenith, sqrtf(d.y))
                                  : at_vec3_make(0.008f, 0.008f, 0.012f);

    /* A milky band across the sky, cloudy */
    at_vec3 band_normal = at_vec3_normalize(at_vec3_make(0.35f, 0.55f, -0.76f));
    float   across      = at_vec3_dot(d, band_normal);
    float   clouds      = value_noise(at_vec3_scale(d, 5.0f)) * 0.6f
                        + value_noise(at_vec3_scale(d, 13.0f)) * 0.4f;
    float   band        = expf(-across * across * 28.0f) * (0.25f + 0.75f * clouds)
                        * (d.y >= 0.0f ? 1.0f : 0.3f);
    color = at_vec3_add(color, at_vec3_scale(at_vec3_make(0.050f, 0.045f, 0.065f), band));

    /* Stars: in a grid of cells around the camera, some cells have one, */
    /* at a random place. Each one is a small round dot: the same star   */
    /* seen from two faces lands in the same place, so the faces meet    */
    /* without a seam.                                                   */
    const float cells = 70.0f;
    at_vec3     p     = at_vec3_scale(d, cells);
    int         cx    = (int)floorf(p.x), cy = (int)floorf(p.y), cz = (int)floorf(p.z);
    float       light = 0.0f;

    for (int z = cz - 1; z <= cz + 1; ++z) {
        for (int y = cy - 1; y <= cy + 1; ++y) {
            for (int x = cx - 1; x <= cx + 1; ++x) {
                uint32_t h = hash3(x, y, z);
                if ((h & 15u) != 0) {
                    continue; /* Most cells have no star */
                }
                at_vec3 star = at_vec3_make((float)x + random01(h >> 2),
                                            (float)y + random01(h * 7u),
                                            (float)z + random01(h * 13u));
                at_vec3 star_direction = at_vec3_normalize(star);

                float distance = at_vec3_length(at_vec3_sub(d, star_direction)) * cells;
                float size     = 0.10f + 0.12f * random01(h * 31u);
                float glow     = expf(-(distance * distance) / (size * size));
                float bright   = powf(random01(h * 17u), 8.0f) * 2.5f + 0.04f;
                light         += glow * bright * (1.0f + 2.0f * band);
            }
        }
    }

    /* Stars are faint near the horizon (more air in the way) */
    float above = at_clampf(d.y * 4.0f + 0.3f, 0.0f, 1.0f);
    return at_vec3_add(color, at_vec3_scale(at_vec3_make(0.95f, 0.95f, 1.0f), light * above));
}

static uint8_t to_srgb8(float linear) {
    float c = at_clampf(linear, 0.0f, 1.0f);
    float s = c <= 0.0031308f ? c * 12.92f : 1.055f * powf(c, 1.0f / 2.4f) - 0.055f;
    return (uint8_t)(s * 255.0f + 0.5f);
}

/* The direction of a point on a face, (s, t) from 0 to 1 with t going */
/* down the image: the face layout of at_sky (see sky.h)               */
static at_vec3 face_direction(int face, float s, float t) {
    float sc = 2.0f * s - 1.0f;
    float tc = 2.0f * t - 1.0f;
    switch (face) {
        case 0:  return at_vec3_make(1.0f, -tc, -sc);  /* +X */
        case 1:  return at_vec3_make(-1.0f, -tc, sc);  /* -X */
        case 2:  return at_vec3_make(sc, 1.0f, tc);    /* +Y */
        case 3:  return at_vec3_make(sc, -1.0f, -tc);  /* -Y */
        case 4:  return at_vec3_make(sc, -tc, 1.0f);   /* +Z */
        default: return at_vec3_make(-sc, -tc, -1.0f); /* -Z */
    }
}

/* Textures for a sky: sRGB, clamped at the edges, no mipmaps */
static at_texture_options face_options(void) {
    at_texture_options options = { 0 };
    options.filter             = AT_TEXTURE_FILTER_LINEAR;
    options.wrap               = AT_TEXTURE_WRAP_CLAMP;
    options.color_space        = AT_TEXTURE_COLOR_SPACE_SRGB;
    options.mipmaps            = false;
    return options;
}

static bool make_night_faces(at_renderer *renderer, at_texture *faces[AT_SKY_FACE_COUNT]) {
    uint8_t *pixels = (uint8_t *)malloc(FACE_SIZE * FACE_SIZE * 4);
    if (!pixels) {
        return false;
    }

    at_texture_options options = face_options();
    bool               ok      = true;

    for (int face = 0; ok && face < AT_SKY_FACE_COUNT; ++face) {
        for (int y = 0; y < FACE_SIZE; ++y) {
            for (int x = 0; x < FACE_SIZE; ++x) {
                /* The middle of each pixel */
                at_vec3 d = at_vec3_normalize(face_direction(face, ((float)x + 0.5f) / FACE_SIZE,
                                                             ((float)y + 0.5f) / FACE_SIZE));
                at_vec3  color = night_color(d);
                uint8_t *pixel = &pixels[(y * FACE_SIZE + x) * 4];
                pixel[0]       = to_srgb8(color.x);
                pixel[1]       = to_srgb8(color.y);
                pixel[2]       = to_srgb8(color.z);
                pixel[3]       = 255;
            }
        }
        faces[face] = at_texture_create(renderer, FACE_SIZE, FACE_SIZE, pixels, &options);
        ok          = faces[face] != NULL;
    }

    free(pixels);
    return ok;
}

/* Your skybox images (when CMake found all six in sky/) */
static bool load_image_faces(at_renderer *renderer, at_texture *faces[AT_SKY_FACE_COUNT]) {
#ifdef HAS_SKY_IMAGES
    static const char *paths[AT_SKY_FACE_COUNT] = {
        "skies/right.png", "skies/left.png",  "skies/top.png",
        "skies/bottom.png", "skies/front.png", "skies/back.png",
    };
    at_texture_options options = face_options();
    bool               ok      = true;
    for (int i = 0; i < AT_SKY_FACE_COUNT; ++i) {
        faces[i] = at_texture_load(renderer, paths[i], &options);
        ok       = ok && faces[i] != NULL;
    }
    return ok;
#else
    (void)renderer;
    (void)faces;
    return false;
#endif
}

static void destroy_faces(at_renderer *renderer, at_texture *faces[AT_SKY_FACE_COUNT]) {
    for (int i = 0; i < AT_SKY_FACE_COUNT; ++i) {
        at_texture_destroy(renderer, faces[i]);
        faces[i] = NULL;
    }
}

/* ------------------------------------------------------------------------ */
/* Skies and their lights                                                    */
/* ------------------------------------------------------------------------ */

typedef enum sky_choice {
    SKY_NONE = 0,
    SKY_DAY,
    SKY_SUNSET,
    SKY_NIGHT,
    SKY_IMAGES
} sky_choice;

static const char *sky_name(sky_choice choice) {
    switch (choice) {
        case SKY_DAY:    return "clear day";
        case SKY_SUNSET: return "sunset";
        case SKY_NIGHT:  return "starry night";
        case SKY_IMAGES: return "your images";
        default:         return "none";
    }
}

static at_sky sunset_sky(void) {
    at_sky sky        = at_sky_make_gradient();
    sky.zenith        = at_color_rgb(0.13f, 0.17f, 0.38f);
    sky.horizon       = at_color_rgb(0.98f, 0.56f, 0.32f);
    sky.ground        = at_color_rgb(0.16f, 0.12f, 0.12f);
    sky.sun_direction = at_vec3_make(-0.9f, -0.12f, -0.4f);
    sky.sun_color     = at_color_rgb(1.0f, 0.62f, 0.36f);
    sky.sun_size      = at_radians(2.5f);
    sky.sun_glow      = 1.0f;
    return sky;
}

/* Sets the sky of a choice and adds the lights that go with it */
static void apply_sky(at_renderer3d *r3d, sky_choice choice, at_texture *night[],
                      at_texture *images[], float time) {
    at_sky               sky   = at_sky_make_gradient();
    at_directional_light light = at_directional_light_make(sky.sun_direction, sky.sun_color,
                                                           1.0f);

    switch (choice) {
        case SKY_SUNSET:
            sky   = sunset_sky();
            light = at_directional_light_make(sky.sun_direction, sky.sun_color, 0.9f);
            at_renderer3d_set_ambient(r3d, at_color_rgb(0.45f, 0.36f, 0.48f),
                                      at_color_rgb(0.16f, 0.12f, 0.12f), 0.8f);
            break;

        case SKY_NIGHT:
            sky          = at_sky_make_textures(night);
            sky.rotation = time * 0.01f; /* The stars turn, very slowly */
            light        = at_directional_light_make(at_vec3_make(0.3f, -0.8f, 0.5f),
                                                     at_color_rgb(0.62f, 0.72f, 1.0f), 0.3f);
            at_renderer3d_set_ambient(r3d, at_color_rgb(0.12f, 0.14f, 0.24f),
                                      at_color_rgb(0.05f, 0.05f, 0.06f), 0.6f);
            break;

        case SKY_IMAGES:
            sky = at_sky_make_textures(images);
            at_renderer3d_set_ambient(r3d, at_color_rgb(0.55f, 0.58f, 0.65f),
                                      at_color_rgb(0.25f, 0.24f, 0.22f), 0.8f);
            break;

        default: /* Day, and no sky (with daylight) */
            at_renderer3d_set_ambient(r3d, sky.horizon, sky.ground, 0.6f);
            if (choice == SKY_NONE) {
                sky.type = AT_SKY_NONE;
            }
            break;
    }

    at_renderer3d_set_sky(r3d, &sky);
    at_renderer3d_add_directional_light(r3d, &light);
}

/* ------------------------------------------------------------------------ */
/* Scene                                                                     */
/* ------------------------------------------------------------------------ */

typedef struct scene {
    at_mesh *floor;
    at_mesh *cube;   /* 1 x 1 x 1 */
    at_mesh *sphere; /* Radius 1  */
} scene;

static at_mat4 make_model(at_vec3 position, at_vec3 scale) {
    at_transform transform = at_transform_identity();
    transform.position     = position;
    transform.scale        = scale;
    return at_transform_to_mat4(transform);
}

static void draw_world(at_renderer3d *r3d, const scene *s) {
    at_material ground = at_material_make();
    ground.base_color  = at_color_hex(0x5E6B52FF);
    ground.specular    = 0.05f;
    at_renderer3d_draw_mesh_ex(r3d, s->floor, at_mat4_identity(), &ground);

    /* Pillars in a wide ring, of different heights */
    at_material stone = at_material_make();
    stone.base_color  = at_color_hex(0xC9C2B4FF);
    stone.specular    = 0.15f;
    for (int i = 0; i < 10; ++i) {
        float angle  = AT_TAU * (float)i / 10.0f;
        float height = 2.0f + 2.0f * (float)(i % 3);
        at_renderer3d_draw_mesh_ex(r3d, s->cube,
                                   make_model(at_vec3_make(cosf(angle) * 12.0f, height * 0.5f,
                                                           sinf(angle) * 12.0f),
                                              at_vec3_make(1.2f, height, 1.2f)),
                                   &stone);
    }

    /* Shiny spheres */
    const at_color colors[3] = {
        at_color_hex(0xD9483BFF), at_color_hex(0xF2C14EFF), at_color_hex(0x3E8EDEFF),
    };
    for (int i = 0; i < 3; ++i) {
        at_material shiny = at_material_make();
        shiny.base_color  = colors[i];
        shiny.specular    = 0.9f;
        shiny.shininess   = 96.0f;
        at_renderer3d_draw_mesh_ex(r3d, s->sphere,
                                   make_model(at_vec3_make(-4.0f + 4.0f * (float)i, 1.0f, -2.0f),
                                              at_vec3_one()),
                                   &shiny);
    }

    /* A glass sphere: the sky shows through it */
    at_material glass = at_material_make();
    glass.base_color  = at_color_rgba(0.75f, 0.88f, 1.0f, 0.25f);
    glass.specular    = 1.0f;
    glass.shininess   = 128.0f;
    glass.transparent = true;
    at_renderer3d_draw_mesh_ex(r3d, s->sphere,
                               make_model(at_vec3_make(0.0f, 2.5f, 3.0f),
                                          at_vec3_make(1.5f, 1.5f, 1.5f)),
                               &glass);
}

static void reset_camera(at_camera3d *camera, at_fly_camera *fly) {
    *camera          = at_camera3d_make();
    camera->position = at_vec3_make(0.0f, 2.5f, 12.0f);
    at_camera3d_look_at(camera, at_vec3_make(0.0f, 3.0f, 0.0f), at_vec3_up());

    float speed = fly->speed; /* Keep the chosen speed */
    *fly        = at_fly_camera_make();
    fly->speed  = speed;
    at_fly_camera_sync(fly, camera);
}

static void draw_hud(at_renderer2d *r2d, const at_font *font, float width, float height,
                     sky_choice choice, bool has_images, const at_fly_camera *fly,
                     uint32_t fps) {
    const float scale   = 2.0f;
    const float margin  = 8.0f;
    const float padding = 8.0f;

    char text[512];
    snprintf(text, sizeof(text),
             "%u FPS\n"
             "Sky: %s\n"
             "1: day   2: sunset   3: night   4: your images%s   0: none\n"
             "\n"
             "Hold right mouse: look   WASD: move   E/Q: up/down\n"
             "Shift: faster   Wheel: speed   R: reset   Esc: quit",
             (unsigned)fps, sky_name(choice), has_images ? "" : " (none found)");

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
        .app_name          = "Sky 3D Example",
        .enable_validation = true,
        .vsync             = true,
    };

    at_renderer *renderer = at_renderer_create(&renderer_desc);
    if (!renderer) {
        at_window_destroy(window);
        at_platform_shutdown();
        return 1;
    }

    scene world = { 0 };
    world.floor  = at_mesh_create_plane(renderer, 200.0f, 200.0f, 1, 1);
    world.cube   = at_mesh_create_cube(renderer, at_vec3_one());
    world.sphere = at_mesh_create_sphere(renderer, 1.0f, 48, 24);

    at_texture *night[AT_SKY_FACE_COUNT]  = { 0 };
    at_texture *images[AT_SKY_FACE_COUNT] = { 0 };
    bool        night_ok   = make_night_faces(renderer, night);
    bool        has_images = load_image_faces(renderer, images);

    at_renderer3d *r3d  = at_renderer3d_create(renderer);
    at_renderer2d *r2d  = at_renderer2d_create(renderer, NULL);
    at_font       *font = at_font_create_default(renderer);

    if (world.floor && world.cube && world.sphere && night_ok && r3d && r2d && font) {
        /* Shows only with no sky */
        at_renderer_set_clear_color(renderer, 0.35f, 0.35f, 0.38f, 1.0f);

        at_camera3d   camera = at_camera3d_make();
        at_fly_camera fly    = at_fly_camera_make();
        reset_camera(&camera, &fly);
        camera.far_z = 500.0f;

        sky_choice  choice     = SKY_DAY;
        at_camera2d hud_camera = at_camera2d_make();
        double      last_time  = at_platform_get_time();
        double      fps_timer  = 0.0;
        uint32_t    frames     = 0;
        uint32_t    fps        = 0;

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
                camera.far_z = 500.0f;
            }
            if (at_window_was_key_pressed(window, AT_KEY_0)) {
                choice = SKY_NONE;
            }
            if (at_window_was_key_pressed(window, AT_KEY_1)) {
                choice = SKY_DAY;
            }
            if (at_window_was_key_pressed(window, AT_KEY_2)) {
                choice = SKY_SUNSET;
            }
            if (at_window_was_key_pressed(window, AT_KEY_3)) {
                choice = SKY_NIGHT;
            }
            if (at_window_was_key_pressed(window, AT_KEY_4) && has_images) {
                choice = SKY_IMAGES;
            }

            at_fly_camera_update(&fly, &camera, window, dt);

            if (!at_renderer_begin_frame(renderer)) {
                continue;
            }

            uint32_t width  = 0;
            uint32_t height = 0;
            at_renderer_get_size(renderer, &width, &height);

            at_renderer3d_begin(r3d, &camera);
            apply_sky(r3d, choice, night, images, (float)now);
            draw_world(r3d, &world);
            at_renderer3d_end(r3d);

            at_renderer2d_begin(r2d, &hud_camera);
            draw_hud(r2d, font, (float)width, (float)height, choice, has_images, &fly, fps);
            at_renderer2d_end(r2d);

            at_renderer_end_frame(renderer);
        }
    }

    /* Destroy in reverse order of creation */
    at_window_set_mouse_captured(window, false);
    at_font_destroy(renderer, font);
    at_renderer2d_destroy(r2d);
    at_renderer3d_destroy(r3d);
    destroy_faces(renderer, images);
    destroy_faces(renderer, night);
    at_mesh_destroy(renderer, world.sphere);
    at_mesh_destroy(renderer, world.cube);
    at_mesh_destroy(renderer, world.floor);
    at_renderer_destroy(renderer);
    at_window_destroy(window);
    at_platform_shutdown();
    return 0;
}