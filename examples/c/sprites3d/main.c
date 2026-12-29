/*
 * Sprites and billboards in 3D: a forest of pixel-art trees that turn to
 * face the camera, a campfire with fire (additive) and smoke (transparent)
 * particles, spinning coins animated from a sprite sheet, and flat sprites
 * placed in the world (a poster on a wall and a sign). Every image is made
 * by code.
 *
 *   B:                         trees upright / flat to the screen
 *   P:                         pause the particles
 *   Right mouse button (hold): look around
 *   W A S D:                   move
 *   E / Q:                     up / down
 *   Shift (hold):              faster
 *   Mouse wheel:               change the speed
 *   R:                         reset the camera
 *   Esc:                       quit
 *
 * Things to try: look at the trees from above with B in both modes (upright
 * trees stay standing; flat ones lie back toward the camera). Walk around
 * the poster: it stays on the wall, seen from both sides.
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <archtype/archtype.h>

#define WINDOW_TITLE "Archtype - Sprites 3D"

#define TREE_COUNT     160
#define COIN_COUNT     8
#define MAX_PARTICLES  512
#define COIN_FRAMES    6
#define COIN_FRAME_PX  16

/* ------------------------------------------------------------------------ */
/* Images made by code                                                       */
/* ------------------------------------------------------------------------ */

static uint32_t s_seed = 2024;

static float random01(void) {
    s_seed = s_seed * 1664525u + 1013904223u;
    return (float)(s_seed >> 8) / 16777216.0f;
}

static void put(uint8_t *pixels, int width, int x, int y, uint32_t rgba) {
    uint8_t *p = pixels + ((size_t)y * (size_t)width + (size_t)x) * 4;
    p[0] = (uint8_t)(rgba >> 24);
    p[1] = (uint8_t)(rgba >> 16);
    p[2] = (uint8_t)(rgba >> 8);
    p[3] = (uint8_t)rgba;
}

/* A 32 x 48 pixel-art tree: a round canopy on a trunk, transparent around */
static at_texture *make_tree(at_renderer *renderer) {
    enum { W = 32, H = 48 };
    static uint8_t pixels[W * H * 4];
    memset(pixels, 0, sizeof(pixels));

    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            /* Trunk: the bottom 14 rows */
            if (y >= 34 && x >= 13 && x <= 18) {
                put(pixels, W, x, y, x == 13 ? 0x4A3020FF : (x == 18 ? 0x5E3E28FF : 0x6E4A30FF));
                continue;
            }
            /* Canopy: three overlapping blobs, lighter toward the top-left */
            float dx1 = (float)x - 16.0f, dy1 = (float)y - 12.0f;
            float dx2 = (float)x - 10.0f, dy2 = (float)y - 22.0f;
            float dx3 = (float)x - 22.0f, dy3 = (float)y - 22.0f;
            bool  in  = dx1 * dx1 + dy1 * dy1 < 110.0f || dx2 * dx2 + dy2 * dy2 < 80.0f ||
                        dx3 * dx3 + dy3 * dy3 < 80.0f;
            if (!in || y > 34) {
                continue;
            }
            float light = 1.0f - ((float)x + (float)y) / 70.0f + 0.15f * random01();
            uint32_t color = light > 0.75f ? 0x7CC25AFF : (light > 0.5f ? 0x4E9A3CFF
                                                                        : 0x2F6E2AFF);
            put(pixels, W, x, y, color);
        }
    }

    at_texture_options options;
    memset(&options, 0, sizeof(options));
    options.filter = AT_TEXTURE_FILTER_NEAREST; /* Sharp pixels */
    options.wrap   = AT_TEXTURE_WRAP_CLAMP;
    return at_texture_create(renderer, W, H, pixels, &options);
}

/* A soft white dot, for fire and smoke: alpha fades from the center */
static at_texture *make_particle(at_renderer *renderer) {
    enum { S = 64 };
    static uint8_t pixels[S * S * 4];
    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            float dx = ((float)x + 0.5f) / S * 2.0f - 1.0f;
            float dy = ((float)y + 0.5f) / S * 2.0f - 1.0f;
            float a  = at_clampf(1.0f - sqrtf(dx * dx + dy * dy), 0.0f, 1.0f);
            a        = a * a;
            put(pixels, S, x, y, 0xFFFFFF00u | (uint32_t)(a * 255.0f));
        }
    }

    at_texture_options options;
    memset(&options, 0, sizeof(options));
    options.wrap    = AT_TEXTURE_WRAP_CLAMP;
    options.mipmaps = true;
    return at_texture_create(renderer, S, S, pixels, &options);
}

/* A sprite sheet of a coin turning: COIN_FRAMES frames side by side, the */
/* coin narrower in each one                                              */
static at_texture *make_coins(at_renderer *renderer) {
    enum { W = COIN_FRAME_PX * COIN_FRAMES, H = COIN_FRAME_PX };
    static uint8_t pixels[W * H * 4];
    memset(pixels, 0, sizeof(pixels));

    for (int frame = 0; frame < COIN_FRAMES; ++frame) {
        float width = fabsf(cosf((float)frame / COIN_FRAMES * AT_PI)) * 6.5f + 1.0f;
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < COIN_FRAME_PX; ++x) {
                float dx = ((float)x + 0.5f - 8.0f) / width;
                float dy = ((float)y + 0.5f - 8.0f) / 7.0f;
                float d  = dx * dx + dy * dy;
                if (d > 1.0f) {
                    continue;
                }
                uint32_t color = d > 0.6f ? 0xC9881EFF : (dx < -0.2f ? 0xFFF1A8FF : 0xF2C14EFF);
                put(pixels, W, frame * COIN_FRAME_PX + x, y, color);
            }
        }
    }

    at_texture_options options;
    memset(&options, 0, sizeof(options));
    options.filter = AT_TEXTURE_FILTER_NEAREST;
    options.wrap   = AT_TEXTURE_WRAP_CLAMP;
    return at_texture_create(renderer, W, H, pixels, &options);
}

/* A 48 x 64 poster: a sunset over mountains, in a dark frame */
static at_texture *make_poster(at_renderer *renderer) {
    enum { W = 48, H = 64 };
    static uint8_t pixels[W * H * 4];
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            uint32_t color;
            float    mountain = 40.0f + 8.0f * sinf((float)x * 0.25f) + 4.0f * sinf((float)x);
            float    sx = (float)x - 30.0f, sy = (float)y - 30.0f;
            if (x < 3 || y < 3 || x >= W - 3 || y >= H - 3) {
                color = 0x2A1E18FF;
            } else if ((float)y > mountain) {
                color = (float)y > 52.0f ? 0x2E3D5CFF : 0x45507AFF;
            } else if (sx * sx + sy * sy < 50.0f) {
                color = 0xFFE08AFF;
            } else {
                color = y < 15 ? 0x6B4E9CFF : (y < 25 ? 0xD9668AFF : 0xF29E5CFF);
            }
            put(pixels, W, x, y, color);
        }
    }

    at_texture_options options;
    memset(&options, 0, sizeof(options));
    options.filter = AT_TEXTURE_FILTER_NEAREST;
    options.wrap   = AT_TEXTURE_WRAP_CLAMP;
    return at_texture_create(renderer, W, H, pixels, &options);
}

/* ------------------------------------------------------------------------ */
/* Particles                                                                 */
/* ------------------------------------------------------------------------ */

typedef struct particle {
    at_vec3 position;
    at_vec3 velocity;
    float   age;
    float   life;     /* 0: free slot */
    float   spin;
    bool    smoke;
} particle;

typedef struct particles {
    particle items[MAX_PARTICLES];
    float    fire_timer;
    float    smoke_timer;
} particles;

static void spawn(particles *system, bool smoke) {
    for (int i = 0; i < MAX_PARTICLES; ++i) {
        particle *p = &system->items[i];
        if (p->life > 0.0f) {
            continue;
        }
        float angle = random01() * AT_TAU;
        float r     = random01() * 0.35f;
        p->position = at_vec3_make(cosf(angle) * r, smoke ? 1.2f : 0.25f, sinf(angle) * r);
        p->velocity = smoke ? at_vec3_make((random01() - 0.5f) * 0.3f, 0.9f + random01() * 0.4f,
                                           (random01() - 0.5f) * 0.3f)
                            : at_vec3_make((random01() - 0.5f) * 0.4f, 1.4f + random01() * 1.0f,
                                           (random01() - 0.5f) * 0.4f);
        p->age   = 0.0f;
        p->life  = smoke ? 2.5f + random01() * 1.5f : 0.5f + random01() * 0.4f;
        p->spin  = (random01() - 0.5f) * 2.0f;
        p->smoke = smoke;
        return;
    }
}

static void update_particles(particles *system, float dt) {
    system->fire_timer  += dt;
    system->smoke_timer += dt;
    while (system->fire_timer > 1.0f / 140.0f) {
        system->fire_timer -= 1.0f / 140.0f;
        spawn(system, false);
    }
    while (system->smoke_timer > 1.0f / 18.0f) {
        system->smoke_timer -= 1.0f / 18.0f;
        spawn(system, true);
    }

    for (int i = 0; i < MAX_PARTICLES; ++i) {
        particle *p = &system->items[i];
        if (p->life <= 0.0f) {
            continue;
        }
        p->age += dt;
        if (p->age >= p->life) {
            p->life = 0.0f;
            continue;
        }
        p->position = at_vec3_add(p->position, at_vec3_scale(p->velocity, dt));
        if (p->smoke) {
            p->velocity.x += 0.25f * dt; /* A light breeze */
        }
    }
}

static void draw_particles(at_renderer3d *r3d, const particles *system, at_texture *dot,
                           uint32_t *count) {
    *count = 0;
    for (int i = 0; i < MAX_PARTICLES; ++i) {
        const particle *p = &system->items[i];
        if (p->life <= 0.0f) {
            continue;
        }
        float t = p->age / p->life; /* 0 at birth, 1 at death */

        at_billboard b = at_billboard_make(dot, p->position);
        b.rotation     = p->spin * p->age;
        b.material.alpha_cutoff = 0.0f;
        b.material.transparent  = true;
        b.material.unlit        = true;

        if (p->smoke) {
            float size = 0.5f + t * 1.8f;
            b.size     = at_vec2_make(size, size);
            b.material.base_color = at_color_rgba(0.35f, 0.33f, 0.32f,
                                                  0.45f * sinf(t * AT_PI));
        } else {
            /* Yellow to red, growing then shrinking, adding light */
            float size = 0.7f * sinf(t * AT_PI) + 0.2f;
            b.size     = at_vec2_make(size, size);
            b.material.additive   = true;
            b.material.base_color = at_color_rgba(1.0f, 0.85f - 0.6f * t, 0.3f - 0.3f * t,
                                                  1.0f - t);
        }
        at_renderer3d_draw_billboard(r3d, &b);
        (*count)++;
    }
}

/* ------------------------------------------------------------------------ */
/* Scene                                                                     */
/* ------------------------------------------------------------------------ */

typedef struct scene {
    at_mesh    *floor;
    at_mesh    *cube;
    at_texture *tree;
    at_texture *dot;
    at_texture *coins;
    at_texture *poster;
    at_vec3     trees[TREE_COUNT];
    float       tree_sizes[TREE_COUNT];
} scene;

static at_mat4 box(at_vec3 position, at_vec3 scale, float turn) {
    at_transform transform = at_transform_identity();
    transform.position     = position;
    transform.scale        = scale;
    transform.rotation     = at_quat_from_axis_angle(at_vec3_up(), turn);
    return at_transform_to_mat4(transform);
}

static void place_trees(scene *s) {
    for (int i = 0; i < TREE_COUNT; ++i) {
        /* Around the clearing, never too close to the fire */
        float angle    = random01() * AT_TAU;
        float distance = 9.0f + random01() * 45.0f;
        s->trees[i]      = at_vec3_make(cosf(angle) * distance, 0.0f, sinf(angle) * distance);
        s->tree_sizes[i] = 3.0f + random01() * 2.5f;
    }
}

static void draw_world(at_renderer3d *r3d, const scene *s, at_billboard_mode tree_mode,
                       float time) {
    /* Ground */
    at_material grass = at_material_make();
    grass.base_color  = at_color_hex(0x3F5E34FF);
    grass.specular    = 0.0f;
    at_renderer3d_draw_mesh_ex(r3d, s->floor, at_mat4_identity(), &grass);

    /* Campfire logs */
    at_material wood = at_material_make();
    wood.base_color  = at_color_hex(0x5A3A24FF);
    wood.specular    = 0.05f;
    for (int i = 0; i < 4; ++i) {
        at_renderer3d_draw_mesh_ex(r3d, s->cube,
                                   box(at_vec3_make(0.0f, 0.12f, 0.0f),
                                       at_vec3_make(1.3f, 0.2f, 0.2f), AT_PI * 0.25f * (float)i),
                                   &wood);
    }

    /* Trees: billboards standing on their trunks (origin at the bottom) */
    for (int i = 0; i < TREE_COUNT; ++i) {
        at_billboard tree = at_billboard_make(s->tree, s->trees[i]);
        tree.mode         = tree_mode;
        tree.origin       = at_vec2_make(0.5f, 0.0f);
        tree.size         = at_vec2_make(0.0f, s->tree_sizes[i]); /* Width from the image */
        tree.flip_x       = i % 2 == 1;                           /* Some variety */
        at_renderer3d_draw_billboard(r3d, &tree);
    }

    /* Coins: a sprite sheet animation, bobbing in a ring */
    for (int i = 0; i < COIN_COUNT; ++i) {
        float   angle = AT_TAU * (float)i / COIN_COUNT + time * 0.2f;
        at_vec3 at    = at_vec3_make(cosf(angle) * 5.0f, 1.2f + 0.2f * sinf(time * 2.0f + (float)i),
                                     sinf(angle) * 5.0f);
        int     frame = (int)(time * 10.0f + (float)i) % COIN_FRAMES;

        at_billboard coin = at_billboard_make(s->coins, at);
        coin.size   = at_vec2_make(0.6f, 0.6f);
        coin.source = at_rect_make((float)(frame * COIN_FRAME_PX), 0.0f, COIN_FRAME_PX,
                                   COIN_FRAME_PX);
        coin.material.emissive          = at_color_hex(0xF2C14EFF);
        coin.material.emissive_strength = 0.25f;
        at_renderer3d_draw_billboard(r3d, &coin);
    }

    /* A wall with a poster on it: a sprite just in front of the wall */
    at_material stone = at_material_make();
    stone.base_color  = at_color_hex(0x8F8A80FF);
    at_renderer3d_draw_mesh_ex(r3d, s->cube,
                               box(at_vec3_make(0.0f, 1.5f, -7.0f), at_vec3_make(5.0f, 3.0f, 0.4f),
                                   0.0f),
                               &stone);
    at_sprite3d poster = at_sprite3d_make(s->poster, at_mat4_translate(
                                              at_vec3_make(0.0f, 1.6f, -6.79f)));
    poster.size = at_vec2_make(0.0f, 2.0f);
    at_renderer3d_draw_sprite(r3d, &poster);

    /* A sign on a post, turned toward the path, seen from both sides */
    at_renderer3d_draw_mesh_ex(r3d, s->cube,
                               box(at_vec3_make(6.0f, 0.75f, 3.0f), at_vec3_make(0.12f, 1.5f, 0.12f),
                                   0.0f),
                               &wood);
    at_transform sign_place = at_transform_identity();
    sign_place.position     = at_vec3_make(6.0f, 1.55f, 3.08f);
    sign_place.rotation     = at_quat_from_axis_angle(at_vec3_up(), at_radians(-30.0f));
    at_sprite3d sign = at_sprite3d_make(s->coins, at_transform_to_mat4(sign_place));
    sign.source      = at_rect_make(0.0f, 0.0f, COIN_FRAME_PX, COIN_FRAME_PX);
    sign.size        = at_vec2_make(0.7f, 0.7f);
    at_renderer3d_draw_sprite(r3d, &sign);
}

/* ------------------------------------------------------------------------ */
/* Main                                                                      */
/* ------------------------------------------------------------------------ */

static void reset_camera(at_camera3d *camera, at_fly_camera *fly) {
    *camera          = at_camera3d_make();
    camera->position = at_vec3_make(0.0f, 3.0f, 12.0f);
    camera->far_z    = 300.0f;
    at_camera3d_look_at(camera, at_vec3_make(0.0f, 1.2f, 0.0f), at_vec3_up());

    float speed = fly->speed;
    *fly        = at_fly_camera_make();
    fly->speed  = speed;
    at_fly_camera_sync(fly, camera);
}

static void draw_hud(at_renderer2d *r2d, const at_font *font, float width, float height,
                     const at_renderer3d_stats *stats, uint32_t particle_count,
                     at_billboard_mode tree_mode, bool paused, uint32_t fps) {
    const float scale   = 2.0f;
    const float margin  = 8.0f;
    const float padding = 8.0f;

    char text[512];
    snprintf(text, sizeof(text),
             "%u FPS   %u draw calls   %u particles\n"
             "B: trees %s\n"
             "P: particles %s\n"
             "Hold right mouse: look   WASD: move   E/Q: up/down\n"
             "Shift: faster   Wheel: speed   R: reset   Esc: quit",
             (unsigned)fps, (unsigned)stats->draw_calls, (unsigned)particle_count,
             tree_mode == AT_BILLBOARD_UPRIGHT ? "upright" : "flat to the screen",
             paused ? "paused" : "running");

    at_vec2 size = at_font_measure(font, text, scale);
    at_vec2 box  = at_vec2_make(size.x + 2.0f * padding, size.y + 2.0f * padding);
    float   left = -width * 0.5f + margin;
    float   top  = height * 0.5f - margin;

    at_renderer2d_draw_rect(r2d, at_vec2_make(left + box.x * 0.5f, top - box.y * 0.5f), box,
                            0.0f, at_color_rgba(0.0f, 0.0f, 0.0f, 0.55f));
    at_renderer2d_draw_text(r2d, font, text, at_vec2_make(left + padding, top - padding),
                            scale, at_color_white());
}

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
        .app_name          = "Sprites 3D Example",
        .enable_validation = true,
        .vsync             = true,
    };

    at_renderer *renderer = at_renderer_create(&renderer_desc);
    if (!renderer) {
        at_window_destroy(window);
        at_platform_shutdown();
        return 1;
    }

    static scene     world;
    static particles fire;
    world.floor  = at_mesh_create_plane(renderer, 200.0f, 200.0f, 1, 1);
    world.cube   = at_mesh_create_cube(renderer, at_vec3_one());
    world.tree   = make_tree(renderer);
    world.dot    = make_particle(renderer);
    world.coins  = make_coins(renderer);
    world.poster = make_poster(renderer);
    place_trees(&world);

    at_renderer3d *r3d  = at_renderer3d_create(renderer);
    at_renderer2d *r2d  = at_renderer2d_create(renderer, NULL);
    at_font       *font = at_font_create_default(renderer);

    if (world.floor && world.cube && world.tree && world.dot && world.coins && world.poster &&
        r3d && r2d && font) {
        /* Dusk: a low sun, a dim sky, and the fire as the main light */
        at_sky sky        = at_sky_make_gradient();
        sky.zenith        = at_color_hex(0x1E2A4AFF);
        sky.horizon       = at_color_hex(0xD9785AFF);
        sky.sun_direction = at_vec3_make(-0.8f, -0.12f, -0.4f);
        sky.sun_color     = at_color_hex(0xFFB27AFF);
        at_renderer3d_set_sky(r3d, &sky);
        at_renderer3d_set_ambient(r3d, at_color_hex(0x5A6A9AFF), at_color_hex(0x2A2420FF),
                                  0.45f);

        at_camera3d   camera = at_camera3d_make();
        at_fly_camera fly    = at_fly_camera_make();
        reset_camera(&camera, &fly);

        at_billboard_mode tree_mode  = AT_BILLBOARD_UPRIGHT;
        bool              paused     = false;
        float             time       = 0.0f;
        at_camera2d       hud_camera = at_camera2d_make();
        double            last_time  = at_platform_get_time();
        double            fps_timer  = 0.0;
        uint32_t          frames     = 0;
        uint32_t          fps        = 0;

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
            if (at_window_was_key_pressed(window, AT_KEY_B)) {
                tree_mode = tree_mode == AT_BILLBOARD_UPRIGHT ? AT_BILLBOARD_FACE_CAMERA
                                                              : AT_BILLBOARD_UPRIGHT;
            }
            if (at_window_was_key_pressed(window, AT_KEY_P)) {
                paused = !paused;
            }
            at_fly_camera_update(&fly, &camera, window, dt);

            if (!paused) {
                time += dt;
                update_particles(&fire, at_minf(dt, 0.1f));
            }

            if (!at_renderer_begin_frame(renderer)) {
                continue;
            }

            uint32_t width  = 0;
            uint32_t height = 0;
            at_renderer_get_size(renderer, &width, &height);

            at_renderer3d_begin(r3d, &camera);

            at_directional_light sun = at_directional_light_make(sky.sun_direction,
                                                                 sky.sun_color, 0.35f);
            at_renderer3d_add_directional_light(r3d, &sun);

            /* The fire's light, flickering */
            float          flicker = 0.85f + 0.15f * sinf(time * 13.0f) * sinf(time * 7.3f);
            at_point_light glow    = at_point_light_make(at_vec3_make(0.0f, 1.0f, 0.0f),
                                                         at_color_hex(0xFF9A4AFF),
                                                         14.0f * flicker, 16.0f);
            at_renderer3d_add_point_light(r3d, &glow);

            draw_world(r3d, &world, tree_mode, time);
            uint32_t particle_count = 0;
            draw_particles(r3d, &fire, world.dot, &particle_count);
            at_renderer3d_end(r3d);

            at_renderer3d_stats stats = at_renderer3d_get_stats(r3d);

            at_renderer2d_begin(r2d, &hud_camera);
            draw_hud(r2d, font, (float)width, (float)height, &stats, particle_count, tree_mode,
                     paused, fps);
            at_renderer2d_end(r2d);

            at_renderer_end_frame(renderer);
        }
    }

    /* Destroy in reverse order of creation */
    at_window_set_mouse_captured(window, false);
    at_font_destroy(renderer, font);
    at_renderer2d_destroy(r2d);
    at_renderer3d_destroy(r3d);
    at_texture_destroy(renderer, world.poster);
    at_texture_destroy(renderer, world.coins);
    at_texture_destroy(renderer, world.dot);
    at_texture_destroy(renderer, world.tree);
    at_mesh_destroy(renderer, world.cube);
    at_mesh_destroy(renderer, world.floor);
    at_renderer_destroy(renderer);
    at_window_destroy(window);
    at_platform_shutdown();
    return 0;
}
