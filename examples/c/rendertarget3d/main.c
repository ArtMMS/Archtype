/*
 * Render to texture example: three render targets drawn every frame, then
 * used as textures.
 *
 *   - A security camera in a corner: its picture (with a 2D "REC" drawn
 *     into the target too) is shown on a TV in the world.
 *   - A minimap seen from above, following you, shown in the HUD.
 *   - A rear-view mirror, shown mirrored at the top of the HUD.
 *
 *   1, 2, 3:                   security camera / minimap / mirror on or off
 *                              (off, the TV keeps its last picture)
 *   G:                         security camera resolution (320x180 / 64x36)
 *   F:                         shadows on / off
 *   Right mouse button (hold): look around
 *   W A S D:                   move
 *   E / Q:                     up / down
 *   Shift (hold):              faster
 *   R:                         reset the camera
 *   Esc:                       quit
 *
 * The TV is left out of what the security camera sees: a target's texture
 * can't be drawn while drawing into that same target.
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <archtype/archtype.h>

#define WINDOW_TITLE "Archtype - Render to Texture"

#define MINIMAP_SIZE 220
#define MIRROR_W     384
#define MIRROR_H     128

/* ------------------------------------------------------------------------ */
/* Scene                                                                     */
/* ------------------------------------------------------------------------ */

typedef struct scene {
    at_mesh *floor;
    at_mesh *cube;
    at_mesh *sphere;
} scene;

static at_mat4 place(at_vec3 position, at_vec3 scale, float turn) {
    at_transform transform = at_transform_identity();
    transform.position     = position;
    transform.scale        = scale;
    transform.rotation     = at_quat_from_axis_angle(at_vec3_up(), turn);
    return at_transform_to_mat4(transform);
}

static at_material colored(uint32_t hex) {
    at_material material = at_material_make();
    material.base_color  = at_color_hex(hex);
    return material;
}

/* Where the robot is: walking around a loop */
static at_vec3 robot_position(float time) {
    return at_vec3_make(cosf(time * 0.4f) * 7.0f, 0.8f, sinf(time * 0.8f) * 4.0f);
}

/* Everything but the TV's screen. marker: also a red dot where the player */
/* is (for the minimap).                                                   */
static void draw_world(at_renderer3d *r3d, const scene *s, float time, bool marker,
                       const at_camera3d *player) {
    at_material ground = colored(0x7A8288FF);
    ground.specular    = 0.05f;
    at_renderer3d_draw_mesh_ex(r3d, s->floor, at_mat4_identity(), &ground);

    /* Walls around the room (no ceiling: the sky shows) */
    at_material wall = colored(0xC9C2B4FF);
    at_renderer3d_draw_mesh_ex(r3d, s->cube, place(at_vec3_make(0.0f, 2.0f, -12.0f),
                                                   at_vec3_make(24.0f, 4.0f, 0.5f), 0.0f), &wall);
    at_renderer3d_draw_mesh_ex(r3d, s->cube, place(at_vec3_make(-12.0f, 2.0f, 0.0f),
                                                   at_vec3_make(0.5f, 4.0f, 24.0f), 0.0f), &wall);
    at_renderer3d_draw_mesh_ex(r3d, s->cube, place(at_vec3_make(12.0f, 2.0f, 0.0f),
                                                   at_vec3_make(0.5f, 4.0f, 24.0f), 0.0f), &wall);

    /* Crates and pillars */
    const uint32_t colors[4] = { 0xD9483BFF, 0xF2C14EFF, 0x3E8EDEFF, 0x6FD08CFF };
    for (int i = 0; i < 8; ++i) {
        float       angle = AT_TAU * (float)i / 8.0f;
        at_material m     = colored(colors[i % 4]);
        at_renderer3d_draw_mesh_ex(r3d, s->cube,
                                   place(at_vec3_make(cosf(angle) * 9.0f, 0.75f,
                                                      sinf(angle) * 8.0f),
                                         at_vec3_make(1.5f, 1.5f, 1.5f), angle + time * 0.3f),
                                   &m);
    }

    /* The robot: a body, a head, and a glowing eye looking where it walks */
    at_vec3 at   = robot_position(time);
    at_vec3 next = robot_position(time + 0.05f);
    float   turn = atan2f(-(next.z - at.z), next.x - at.x) - AT_PI * 0.5f;

    at_material body = colored(0x5F6B7AFF);
    body.specular    = 0.6f;
    at_renderer3d_draw_mesh_ex(r3d, s->cube, place(at, at_vec3_make(0.9f, 1.4f, 0.6f), turn),
                               &body);
    at_renderer3d_draw_mesh_ex(r3d, s->sphere,
                               place(at_vec3_add(at, at_vec3_make(0.0f, 1.05f, 0.0f)),
                                     at_vec3_make(0.4f, 0.4f, 0.4f), turn), &body);

    at_material eye = colored(0xFF5A4AFF);
    eye.unlit       = true;
    at_vec3 facing  = at_vec3_normalize(at_vec3_sub(next, at));
    at_renderer3d_draw_mesh_ex(r3d, s->sphere,
                               place(at_vec3_add(at_vec3_add(at, at_vec3_make(0.0f, 1.1f, 0.0f)),
                                                 at_vec3_scale(facing, 0.38f)),
                                     at_vec3_make(0.12f, 0.12f, 0.12f), 0.0f), &eye);

    /* The TV's body and the security camera (the screen is drawn apart) */
    at_material dark = colored(0x23262BFF);
    at_renderer3d_draw_mesh_ex(r3d, s->cube, place(at_vec3_make(0.0f, 2.2f, -11.6f),
                                                   at_vec3_make(4.4f, 2.6f, 0.3f), 0.0f), &dark);
    at_renderer3d_draw_mesh_ex(r3d, s->cube, place(at_vec3_make(-11.2f, 3.6f, 11.2f),
                                                   at_vec3_make(0.5f, 0.35f, 0.7f),
                                                   at_radians(-135.0f)), &dark);

    if (marker) {
        at_material red = colored(0xFF3030FF);
        red.unlit       = true;
        at_vec3 p       = at_vec3_make(player->position.x, 0.5f, player->position.z);
        at_vec3 nose    = at_camera3d_forward(player);
        nose            = at_vec3_normalize(at_vec3_make(nose.x, 0.0f, nose.z));
        at_renderer3d_draw_mesh_ex(r3d, s->sphere, place(p, at_vec3_make(0.6f, 0.6f, 0.6f), 0.0f),
                                   &red);
        at_renderer3d_draw_mesh_ex(r3d, s->sphere,
                                   place(at_vec3_add(p, at_vec3_scale(nose, 0.9f)),
                                         at_vec3_make(0.3f, 0.3f, 0.3f), 0.0f), &red);
    }
}

static void add_lights(at_renderer3d *r3d, const at_sky *sky) {
    at_directional_light sun = at_directional_light_make(sky->sun_direction, sky->sun_color,
                                                         1.0f);
    at_renderer3d_add_directional_light(r3d, &sun);
}

/* One 3D pass of the scene seen by camera, into whatever is being drawn */
static void draw_scene(at_renderer3d *r3d, const scene *s, const at_camera3d *camera,
                       const at_sky *sky, float time, bool marker, const at_camera3d *player) {
    at_renderer3d_begin(r3d, camera);
    add_lights(r3d, sky);
    draw_world(r3d, s, time, marker, player);
    at_renderer3d_end(r3d);
}

/* ------------------------------------------------------------------------ */
/* Cameras                                                                   */
/* ------------------------------------------------------------------------ */

static at_camera3d security_camera(void) {
    at_camera3d camera = at_camera3d_make();
    camera.position    = at_vec3_make(-11.0f, 3.4f, 11.0f);
    camera.fov_y       = at_radians(75.0f);
    at_camera3d_look_at(&camera, at_vec3_make(0.0f, 0.5f, -2.0f), at_vec3_up());
    return camera;
}

/* Straight down over the player, north (-Z) up */
static at_camera3d minimap_camera(const at_camera3d *player) {
    at_camera3d camera = at_camera3d_make();
    camera.position    = at_vec3_make(player->position.x, 45.0f, player->position.z);
    camera.fov_y       = at_radians(35.0f);
    camera.far_z       = 100.0f;
    at_camera3d_look_at(&camera, at_vec3_make(player->position.x, 0.0f, player->position.z),
                        at_vec3_make(0.0f, 0.0f, -1.0f));
    return camera;
}

/* Looking back, level */
static at_camera3d mirror_camera(const at_camera3d *player, const at_fly_camera *fly) {
    at_camera3d camera = *player;
    camera.rotation    = at_fly_camera_rotation(fly->yaw + AT_PI, 0.0f);
    camera.fov_y       = at_radians(40.0f);
    return camera;
}

static void reset_camera(at_camera3d *camera, at_fly_camera *fly) {
    *camera          = at_camera3d_make();
    camera->position = at_vec3_make(4.0f, 1.8f, 8.0f);
    camera->far_z    = 300.0f;
    at_camera3d_look_at(camera, at_vec3_make(0.0f, 2.0f, -11.0f), at_vec3_up());

    float speed = fly->speed;
    *fly        = at_fly_camera_make();
    fly->speed  = speed;
    at_fly_camera_sync(fly, camera);
}

/* ------------------------------------------------------------------------ */
/* 2D                                                                        */
/* ------------------------------------------------------------------------ */

/* Drawn into the security camera's target, over its picture */
static void draw_camera_overlay(at_renderer *renderer, at_renderer2d *r2d, const at_font *font,
                                float time) {
    uint32_t width  = 0;
    uint32_t height = 0;
    at_renderer_get_size(renderer, &width, &height); /* The target's size, while it is begun */

    float       scale  = height >= 120 ? 2.0f : 1.0f;
    at_camera2d camera = at_camera2d_make();
    at_renderer2d_begin(r2d, &camera);

    float left = -(float)width * 0.5f + 4.0f * scale;
    float top  = (float)height * 0.5f - 4.0f * scale;
    at_renderer2d_draw_text(r2d, font, "CAM 1", at_vec2_make(left, top), scale,
                            at_color_white());
    if (fmodf(time, 1.0f) < 0.6f) {
        at_renderer2d_draw_circle(r2d, at_vec2_make(-left - 22.0f * scale, top - 4.0f * scale),
                                  3.0f * scale, at_color_hex(0xFF3030FF));
        at_renderer2d_draw_text(r2d, font, "REC",
                                at_vec2_make(-left - 16.0f * scale, top), scale,
                                at_color_hex(0xFF3030FF));
    }
    at_renderer2d_end(r2d);
}

/* A texture in a frame, centered at center */
static void draw_framed(at_renderer2d *r2d, at_texture *texture, at_vec2 center, at_vec2 size,
                        bool mirrored) {
    at_renderer2d_draw_rect(r2d, center, at_vec2_make(size.x + 6.0f, size.y + 6.0f), 0.0f,
                            at_color_hex(0x1B1D22FF));
    at_sprite_desc sprite = at_sprite_desc_make(texture, center);
    sprite.size           = size;
    sprite.flip_x         = mirrored;
    at_renderer2d_draw_sprite_ex(r2d, &sprite);
}

static void draw_hud(at_renderer2d *r2d, const at_font *font, float width, float height,
                     at_render_target *minimap, at_render_target *mirror, bool show_security,
                     bool show_minimap, bool show_mirror, bool low_res, bool shadows,
                     uint32_t fps) {
    at_camera2d camera = at_camera2d_make();
    at_renderer2d_begin(r2d, &camera);

    const float margin = 12.0f;
    if (show_minimap) {
        at_vec2 center = at_vec2_make(width * 0.5f - margin - MINIMAP_SIZE * 0.5f,
                                      height * 0.5f - margin - MINIMAP_SIZE * 0.5f);
        draw_framed(r2d, at_render_target_get_texture(minimap), center,
                    at_vec2_make(MINIMAP_SIZE, MINIMAP_SIZE), false);
    }
    if (show_mirror) {
        at_vec2 center = at_vec2_make(0.0f, height * 0.5f - margin - MIRROR_H * 0.5f);
        draw_framed(r2d, at_render_target_get_texture(mirror), center,
                    at_vec2_make(MIRROR_W, MIRROR_H), true); /* A mirror shows it flipped */
    }

    char text[512];
    snprintf(text, sizeof(text),
             "%u FPS\n"
             "1: security camera %s\n"
             "2: minimap %s\n"
             "3: mirror %s\n"
             "G: camera resolution %s\n"
             "F: shadows %s\n"
             "Hold right mouse: look   WASD: move\n"
             "R: reset   Esc: quit",
             (unsigned)fps, show_security ? "ON" : "OFF (TV keeps the last picture)",
             show_minimap ? "ON" : "OFF", show_mirror ? "ON" : "OFF",
             low_res ? "64x36" : "320x180", shadows ? "ON" : "OFF");

    const float scale   = 2.0f;
    const float padding = 8.0f;
    at_vec2     size    = at_font_measure(font, text, scale);
    at_vec2     box     = at_vec2_make(size.x + 2.0f * padding, size.y + 2.0f * padding);
    float       left    = -width * 0.5f + margin;
    float       bottom  = -height * 0.5f + margin;

    at_renderer2d_draw_rect(r2d, at_vec2_make(left + box.x * 0.5f, bottom + box.y * 0.5f), box,
                            0.0f, at_color_rgba(0.0f, 0.0f, 0.0f, 0.55f));
    at_renderer2d_draw_text(r2d, font, text,
                            at_vec2_make(left + padding, bottom + box.y - padding), scale,
                            at_color_white());
    at_renderer2d_end(r2d);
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
        .app_name          = "Render to Texture Example",
        .enable_validation = true,
        .vsync             = true,
    };

    at_renderer *renderer = at_renderer_create(&renderer_desc);
    if (!renderer) {
        at_window_destroy(window);
        at_platform_shutdown();
        return 1;
    }

    scene world;
    world.floor  = at_mesh_create_plane(renderer, 24.0f, 24.0f, 1, 1);
    world.cube   = at_mesh_create_cube(renderer, at_vec3_one());
    world.sphere = at_mesh_create_sphere(renderer, 1.0f, 32, 16);

    at_render_target *security = at_render_target_create(renderer, 320, 180, NULL);
    at_render_target *minimap  = at_render_target_create(renderer, MINIMAP_SIZE, MINIMAP_SIZE,
                                                         NULL);
    at_render_target *mirror   = at_render_target_create(renderer, MIRROR_W, MIRROR_H, NULL);

    at_renderer3d *r3d  = at_renderer3d_create(renderer);
    at_renderer2d *r2d  = at_renderer2d_create(renderer, NULL);
    at_font       *font = at_font_create_default(renderer);

    if (world.floor && world.cube && world.sphere && security && minimap && mirror && r3d &&
        r2d && font) {
        at_render_target_set_clear_color(security, 0.05f, 0.08f, 0.06f, 1.0f);
        at_render_target_set_clear_color(minimap, 0.2f, 0.25f, 0.3f, 1.0f);

        at_sky sky = at_sky_make_gradient();
        at_renderer3d_set_sky(r3d, &sky);

        at_shadow_settings shadows = at_shadow_settings_make();
        shadows.distance           = 30.0f;

        at_camera3d   camera = at_camera3d_make();
        at_fly_camera fly    = at_fly_camera_make();
        reset_camera(&camera, &fly);

        bool     show_security = true;
        bool     show_minimap  = true;
        bool     show_mirror   = true;
        bool     low_res       = false;
        float    time          = 0.0f;
        double   last_time     = at_platform_get_time();
        double   fps_timer     = 0.0;
        uint32_t frames        = 0;
        uint32_t fps           = 0;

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
            time      += dt;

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
            if (at_window_was_key_pressed(window, AT_KEY_1)) {
                show_security = !show_security;
            }
            if (at_window_was_key_pressed(window, AT_KEY_2)) {
                show_minimap = !show_minimap;
            }
            if (at_window_was_key_pressed(window, AT_KEY_3)) {
                show_mirror = !show_mirror;
            }
            if (at_window_was_key_pressed(window, AT_KEY_F)) {
                shadows.enabled = !shadows.enabled;
            }
            if (at_window_was_key_pressed(window, AT_KEY_G)) {
                /* Resizing waits for the GPU: done between frames */
                low_res = !low_res;
                at_render_target_resize(renderer, security, low_res ? 64 : 320,
                                        low_res ? 36 : 180);
            }
            at_fly_camera_update(&fly, &camera, window, dt);
            at_renderer3d_set_shadows(r3d, &shadows);

            if (!at_renderer_begin_frame(renderer)) {
                continue;
            }

            /* 1. Into the targets: each one is cleared, then drawn like the screen */
            if (show_security) {
                at_camera3d watching = security_camera();
                at_renderer_begin_target(renderer, security);
                draw_scene(r3d, &world, &watching, &sky, time, false, &camera);
                draw_camera_overlay(renderer, r2d, font, time); /* 2D into it too */
                at_renderer_end_target(renderer);
            }
            if (show_minimap) {
                at_camera3d above = minimap_camera(&camera);
                at_renderer_begin_target(renderer, minimap);
                draw_scene(r3d, &world, &above, &sky, time, true, &camera);
                at_renderer_end_target(renderer);
            }
            if (show_mirror) {
                at_camera3d back = mirror_camera(&camera, &fly);
                at_renderer_begin_target(renderer, mirror);
                draw_scene(r3d, &world, &back, &sky, time, false, &camera);
                at_renderer_end_target(renderer);
            }

            /* 2. The screen: the scene, with the security picture on the TV */
            uint32_t width  = 0;
            uint32_t height = 0;
            at_renderer_get_size(renderer, &width, &height);

            at_renderer3d_begin(r3d, &camera);
            add_lights(r3d, &sky);
            draw_world(r3d, &world, time, false, &camera);

            at_sprite3d tv = at_sprite3d_make(at_render_target_get_texture(security),
                                              at_mat4_translate(at_vec3_make(0.0f, 2.2f,
                                                                             -11.44f)));
            tv.size                  = at_vec2_make(4.0f, 2.25f);
            tv.material.unlit        = true; /* A screen gives off its own light */
            tv.material.alpha_cutoff = 0.0f;
            tv.material.double_sided = false;
            at_renderer3d_draw_sprite(r3d, &tv);
            at_renderer3d_end(r3d);

            /* 3. The HUD, with the minimap and the mirror */
            draw_hud(r2d, font, (float)width, (float)height, minimap, mirror, show_security,
                     show_minimap, show_mirror, low_res, shadows.enabled, fps);

            at_renderer_end_frame(renderer);
        }
    }

    /* Destroy in reverse order of creation */
    at_window_set_mouse_captured(window, false);
    at_font_destroy(renderer, font);
    at_renderer2d_destroy(r2d);
    at_renderer3d_destroy(r3d);
    at_render_target_destroy(renderer, mirror);
    at_render_target_destroy(renderer, minimap);
    at_render_target_destroy(renderer, security);
    at_mesh_destroy(renderer, world.sphere);
    at_mesh_destroy(renderer, world.cube);
    at_mesh_destroy(renderer, world.floor);
    at_renderer_destroy(renderer);
    at_window_destroy(window);
    at_platform_shutdown();
    return 0;
}
