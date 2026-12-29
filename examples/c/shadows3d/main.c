/*
 * 3D shadows example: the sun moves across the sky and everything casts
 * shadows on the ground and on each other.
 *
 *   F:                         shadows on / off
 *   1, 2, 3:                   hard, soft (3 x 3) or softer (5 x 5) edges
 *   - and =:                   shorter / longer shadow distance
 *   G:                         shadow map resolution (1024, 2048, 4096)
 *   P:                         pause the sun
 *   Right mouse button (hold): look around
 *   W A S D:                   move
 *   E or Space / Q or Ctrl:    up / down
 *   Shift (hold):              faster
 *   Mouse wheel:               change the speed
 *   R:                         reset the camera
 *   Esc:                       quit
 *
 * Things to try: a short distance gives sharp shadows near the camera;
 * walk away and they fade out at the end of their reach. The floating
 * sphere's shadow shows where it is above the ground. The glowing marker
 * doesn't cast a shadow (its material has cast_shadows off).
 */

#include <math.h>
#include <stdio.h>

#include <archtype/archtype.h>

#define WINDOW_TITLE "Archtype - Shadows 3D"

/* ------------------------------------------------------------------------ */
/* Scene                                                                     */
/* ------------------------------------------------------------------------ */

typedef struct scene {
    at_mesh *floor;
    at_mesh *cube;   /* 1 x 1 x 1 */
    at_mesh *sphere; /* Radius 1  */
    at_mesh *panel;  /* 1 x 1, facing up */
} scene;

static at_mat4 make_model(at_vec3 position, at_quat rotation, at_vec3 scale) {
    at_transform transform = at_transform_identity();
    transform.position     = position;
    transform.rotation     = rotation;
    transform.scale        = scale;
    return at_transform_to_mat4(transform);
}

static at_material colored(uint32_t hex, float specular) {
    at_material material = at_material_make();
    material.base_color  = at_color_hex(hex);
    material.specular    = specular;
    return material;
}

/* Where the sunlight travels at a time: circling around, rising and */
/* setting between low and high in the sky                           */
static at_vec3 sun_direction(float time) {
    float azimuth   = time * 0.15f;
    float elevation = at_radians(42.0f + 22.0f * sinf(time * 0.21f));
    return at_vec3_make(-cosf(elevation) * cosf(azimuth), -sinf(elevation),
                        -cosf(elevation) * sinf(azimuth));
}

static void draw_world(at_renderer3d *r3d, const scene *s, float time) {
    const at_quat none = at_quat_identity();

    /* Ground */
    at_material ground = colored(0x8A9078FF, 0.05f);
    at_renderer3d_draw_mesh_ex(r3d, s->floor, at_mat4_identity(), &ground);

    /* A ring of pillars of different heights */
    at_material stone = colored(0xD2CBBEFF, 0.15f);
    for (int i = 0; i < 8; ++i) {
        float angle  = AT_TAU * (float)i / 8.0f;
        float height = 2.0f + (float)(i % 3) * 1.5f;
        at_renderer3d_draw_mesh_ex(r3d, s->cube,
                                   make_model(at_vec3_make(cosf(angle) * 10.0f, height * 0.5f,
                                                           sinf(angle) * 10.0f),
                                              none, at_vec3_make(1.0f, height, 1.0f)),
                                   &stone);
    }

    /* An arch: two posts and a beam across */
    at_material brick = colored(0xB5654AFF, 0.1f);
    at_renderer3d_draw_mesh_ex(r3d, s->cube,
                               make_model(at_vec3_make(-2.0f, 1.5f, -4.0f), none,
                                          at_vec3_make(0.6f, 3.0f, 0.6f)), &brick);
    at_renderer3d_draw_mesh_ex(r3d, s->cube,
                               make_model(at_vec3_make(2.0f, 1.5f, -4.0f), none,
                                          at_vec3_make(0.6f, 3.0f, 0.6f)), &brick);
    at_renderer3d_draw_mesh_ex(r3d, s->cube,
                               make_model(at_vec3_make(0.0f, 3.3f, -4.0f), none,
                                          at_vec3_make(4.6f, 0.6f, 0.8f)), &brick);

    /* Shiny spheres on the ground */
    const uint32_t colors[3] = { 0xD9483BFF, 0xF2C14EFF, 0x3E8EDEFF };
    for (int i = 0; i < 3; ++i) {
        at_material shiny = colored(colors[i], 0.9f);
        shiny.shininess   = 96.0f;
        at_renderer3d_draw_mesh_ex(r3d, s->sphere,
                                   make_model(at_vec3_make(-3.0f + 3.0f * (float)i, 0.8f, 1.5f),
                                              none, at_vec3_make(0.8f, 0.8f, 0.8f)),
                                   &shiny);
    }

    /* A cube turning on a post */
    at_material post  = colored(0x6E6E72FF, 0.3f);
    at_material block = colored(0x5FB36AFF, 0.4f);
    at_renderer3d_draw_mesh_ex(r3d, s->cube,
                               make_model(at_vec3_make(5.0f, 1.0f, -1.0f), none,
                                          at_vec3_make(0.25f, 2.0f, 0.25f)), &post);
    at_renderer3d_draw_mesh_ex(r3d, s->cube,
                               make_model(at_vec3_make(5.0f, 2.6f, -1.0f),
                                          at_quat_from_axis_angle(
                                              at_vec3_normalize(at_vec3_make(1.0f, 1.0f, 0.3f)),
                                              time * 0.8f),
                                          at_vec3_make(1.2f, 1.2f, 1.2f)),
                               &block);

    /* A sphere floating up and down: its shadow shows where it is */
    at_material floating = colored(0xC77DD9FF, 0.6f);
    at_renderer3d_draw_mesh_ex(r3d, s->sphere,
                               make_model(at_vec3_make(-5.0f, 2.5f + 1.2f * sinf(time * 1.3f),
                                                       -1.0f),
                                          none, at_vec3_make(0.7f, 0.7f, 0.7f)),
                               &floating);

    /* A thin panel, seen from both sides, held up at an angle */
    at_material panel  = colored(0xE8E2D0FF, 0.2f);
    panel.double_sided = true;
    at_renderer3d_draw_mesh_ex(r3d, s->panel,
                               make_model(at_vec3_make(0.0f, 1.6f, 5.0f),
                                          at_quat_from_axis_angle(at_vec3_make(1.0f, 0.0f, 0.0f),
                                                                  at_radians(70.0f)),
                                          at_vec3_make(3.0f, 1.0f, 2.0f)),
                               &panel);

    /* A glowing marker that doesn't cast a shadow */
    at_material marker  = colored(0xFFE08AFF, 0.0f);
    marker.unlit        = true;
    marker.cast_shadows = false;
    at_renderer3d_draw_mesh_ex(r3d, s->sphere,
                               make_model(at_vec3_make(3.0f, 2.2f, 3.0f), none,
                                          at_vec3_make(0.3f, 0.3f, 0.3f)),
                               &marker);
}

static bool create_scene(at_renderer *renderer, scene *s) {
    s->floor  = at_mesh_create_plane(renderer, 120.0f, 120.0f, 1, 1);
    s->cube   = at_mesh_create_cube(renderer, at_vec3_one());
    s->sphere = at_mesh_create_sphere(renderer, 1.0f, 48, 24);
    s->panel  = at_mesh_create_plane(renderer, 1.0f, 1.0f, 1, 1);
    return s->floor && s->cube && s->sphere && s->panel;
}

static void destroy_scene(at_renderer *renderer, scene *s) {
    at_mesh_destroy(renderer, s->panel);
    at_mesh_destroy(renderer, s->sphere);
    at_mesh_destroy(renderer, s->cube);
    at_mesh_destroy(renderer, s->floor);
}

/* ------------------------------------------------------------------------ */
/* Camera and HUD                                                            */
/* ------------------------------------------------------------------------ */

static void reset_camera(at_camera3d *camera, at_fly_camera *fly) {
    *camera          = at_camera3d_make();
    camera->position = at_vec3_make(0.0f, 6.0f, 14.0f);
    camera->far_z    = 500.0f;
    at_camera3d_look_at(camera, at_vec3_make(0.0f, 1.0f, 0.0f), at_vec3_up());

    float speed = fly->speed; /* Keep the chosen speed */
    *fly        = at_fly_camera_make();
    fly->speed  = speed;
    at_fly_camera_sync(fly, camera);
}

static void draw_hud(at_renderer2d *r2d, const at_font *font, float width, float height,
                     const at_shadow_settings *shadows, const at_renderer3d_stats *stats,
                     bool paused, const at_fly_camera *fly, uint32_t fps) {
    static const char *softness_names[3] = { "hard", "soft (3x3)", "softer (5x5)" };

    const float scale   = 2.0f;
    const float margin  = 8.0f;
    const float padding = 8.0f;

    char text[640];
    snprintf(text, sizeof(text),
             "%u FPS   %u draw calls   %u shadow casters\n"
             "F: shadows %s\n"
             "1/2/3: edges %s\n"
             "- and =: distance %.0f\n"
             "G: resolution %u\n"
             "P: sun %s\n"
             "\n"
             "Hold right mouse: look   WASD: move   E/Q: up/down\n"
             "Shift: faster   Wheel: speed   R: reset   Esc: quit",
             (unsigned)fps, (unsigned)stats->draw_calls, (unsigned)stats->shadow_casters,
             shadows->enabled ? "ON" : "OFF", softness_names[shadows->softness % 3],
             (double)shadows->distance, (unsigned)shadows->resolution,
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

static void handle_keys(at_window *window, at_shadow_settings *shadows, bool *paused) {
    if (at_window_was_key_pressed(window, AT_KEY_F)) {
        shadows->enabled = !shadows->enabled;
    }
    if (at_window_was_key_pressed(window, AT_KEY_1)) {
        shadows->softness = 0;
    }
    if (at_window_was_key_pressed(window, AT_KEY_2)) {
        shadows->softness = 1;
    }
    if (at_window_was_key_pressed(window, AT_KEY_3)) {
        shadows->softness = 2;
    }
    if (at_window_was_key_pressed(window, AT_KEY_MINUS)) {
        shadows->distance = at_maxf(shadows->distance - 10.0f, 10.0f);
    }
    if (at_window_was_key_pressed(window, AT_KEY_EQUALS)) {
        shadows->distance = at_minf(shadows->distance + 10.0f, 150.0f);
    }
    if (at_window_was_key_pressed(window, AT_KEY_G)) {
        shadows->resolution = shadows->resolution >= 4096 ? 1024 : shadows->resolution * 2;
    }
    if (at_window_was_key_pressed(window, AT_KEY_P)) {
        *paused = !*paused;
    }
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
        .app_name          = "Shadows 3D Example",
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
        at_shadow_settings shadows = at_shadow_settings_make();
        shadows.distance           = 40.0f;

        at_renderer3d_set_ambient(r3d, at_color_rgb(0.55f, 0.62f, 0.75f),
                                  at_color_rgb(0.30f, 0.28f, 0.25f), 0.55f);

        at_camera3d   camera = at_camera3d_make();
        at_fly_camera fly    = at_fly_camera_make();
        reset_camera(&camera, &fly);

        bool        paused     = false;
        float       sun_time   = 2.0f;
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
            }
            handle_keys(window, &shadows, &paused);
            if (!paused) {
                sun_time += dt;
            }

            at_fly_camera_update(&fly, &camera, window, dt);

            /* The sun: the light, and the disk in the sky, from the same place */
            at_vec3 direction = sun_direction(sun_time);
            at_sky  sky       = at_sky_make_gradient();
            sky.sun_direction = direction;
            at_renderer3d_set_sky(r3d, &sky);
            at_renderer3d_set_shadows(r3d, &shadows);

            if (!at_renderer_begin_frame(renderer)) {
                continue;
            }

            uint32_t width  = 0;
            uint32_t height = 0;
            at_renderer_get_size(renderer, &width, &height);

            at_renderer3d_begin(r3d, &camera);
            at_directional_light sun = at_directional_light_make(direction, sky.sun_color, 1.0f);
            at_renderer3d_add_directional_light(r3d, &sun);
            draw_world(r3d, &world, (float)now);
            at_renderer3d_end(r3d);

            at_renderer3d_stats stats = at_renderer3d_get_stats(r3d);

            at_renderer2d_begin(r2d, &hud_camera);
            draw_hud(r2d, font, (float)width, (float)height, &shadows, &stats, paused, &fly,
                     fps);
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
