/*
 * Render passes and post-processing example. Each frame is three passes:
 *
 *   "scene"  the 3D scene, into a render target the size of the window
 *            (with "shadow map" passes inside it, made by the 3D renderer)
 *   "post"   the target's texture onto the screen, through color effects
 *   "hud"    the HUD on top (AT_PASS_KEEP: over the picture, untouched by
 *            the effects), listing the passes of the last frame
 *
 *   0 to 5:                    effects: none, cinematic, noir, retro,
 *                              dream, night vision
 *   Space:                     fade to black and back
 *   F:                         shadows on / off
 *   Right mouse button (hold): look around
 *   W A S D:                   move
 *   E / Q:                     up / down
 *   Shift (hold):              faster
 *   R:                         reset the camera
 *   Esc:                       quit
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <archtype/archtype.h>

#define WINDOW_TITLE "Archtype - Render Passes and Post-processing"

/* ------------------------------------------------------------------------ */
/* Effects                                                                   */
/* ------------------------------------------------------------------------ */

static const char *k_preset_names[6] = { "none", "cinematic", "noir", "retro", "dream",
                                         "night vision" };

static at_post_settings preset(int index) {
    at_post_settings s = at_post_settings_make();
    switch (index) {
        case 1: /* Cinematic: more contrast, a teal-orange grade, dark corners */
            s.contrast   = 1.15f;
            s.saturation = 0.9f;
            s.tint       = at_color_rgb(1.0f, 0.96f, 0.9f);
            s.vignette   = 0.55f;
            break;
        case 2: /* Noir: black and white, hard contrast */
            s.saturation = 0.0f;
            s.contrast   = 1.45f;
            s.vignette   = 0.7f;
            break;
        case 3: /* Retro: big pixels, vivid colors */
            s.pixel_size = 6.0f;
            s.saturation = 1.35f;
            s.contrast   = 1.1f;
            break;
        case 4: /* Dream: soft, bright, a color fringe at the edges */
            s.exposure   = 1.25f;
            s.contrast   = 0.85f;
            s.saturation = 1.2f;
            s.tint       = at_color_rgb(1.0f, 0.92f, 1.0f);
            s.fringe     = 6.0f;
            s.vignette   = 0.3f;
            break;
        case 5: /* Night vision: green, bright, grainy-looking big pixels */
            s.saturation = 0.0f;
            s.exposure   = 2.2f;
            s.tint       = at_color_rgb(0.45f, 1.0f, 0.45f);
            s.pixel_size = 2.0f;
            s.vignette   = 0.85f;
            break;
        default:
            break;
    }
    return s;
}

/* ------------------------------------------------------------------------ */
/* Scene                                                                     */
/* ------------------------------------------------------------------------ */

typedef struct scene {
    at_mesh *floor;
    at_mesh *cube;
    at_mesh *sphere;
} scene;

static at_mat4 place(at_vec3 position, float size, float turn) {
    at_transform transform = at_transform_identity();
    transform.position     = position;
    transform.scale        = at_vec3_make(size, size, size);
    transform.rotation     = at_quat_from_axis_angle(at_vec3_normalize(at_vec3_make(0.3f, 1.0f,
                                                                                    0.2f)),
                                                     turn);
    return at_transform_to_mat4(transform);
}

static void draw_world(at_renderer3d *r3d, const scene *s, float time) {
    at_material ground = at_material_make();
    ground.base_color  = at_color_hex(0x9AA39AFF);
    ground.specular    = 0.05f;
    at_renderer3d_draw_mesh_ex(r3d, s->floor, at_mat4_identity(), &ground);

    /* A spiral of colored shapes */
    for (int i = 0; i < 24; ++i) {
        float       t     = (float)i / 24.0f;
        float       angle = t * AT_TAU * 2.0f + time * 0.15f;
        float       r     = 3.0f + t * 9.0f;
        at_material m     = at_material_make();
        m.base_color      = at_color_rgb(0.5f + 0.5f * cosf(t * AT_TAU),
                                         0.5f + 0.5f * cosf(t * AT_TAU + 2.1f),
                                         0.5f + 0.5f * cosf(t * AT_TAU + 4.2f));
        m.specular        = 0.6f;
        float size        = 0.6f + t * 1.2f;
        at_vec3 at        = at_vec3_make(cosf(angle) * r, size * 0.7f + 0.3f * sinf(time + t * 9.0f),
                                         sinf(angle) * r);
        at_renderer3d_draw_mesh_ex(r3d, i % 2 ? s->sphere : s->cube,
                                   place(at, size * (i % 2 ? 0.6f : 1.0f), time + t * 5.0f), &m);
    }

    /* A glowing core */
    at_material core = at_material_make();
    core.base_color  = at_color_hex(0xFFE08AFF);
    core.unlit       = true;
    at_renderer3d_draw_mesh_ex(r3d, s->sphere,
                               place(at_vec3_make(0.0f, 1.5f + 0.2f * sinf(time * 2.0f), 0.0f),
                                     0.8f, 0.0f), &core);
}

static void reset_camera(at_camera3d *camera, at_fly_camera *fly) {
    *camera          = at_camera3d_make();
    camera->position = at_vec3_make(0.0f, 7.0f, 18.0f);
    camera->far_z    = 300.0f;
    at_camera3d_look_at(camera, at_vec3_make(0.0f, 1.0f, 0.0f), at_vec3_up());

    float speed = fly->speed;
    *fly        = at_fly_camera_make();
    fly->speed  = speed;
    at_fly_camera_sync(fly, camera);
}

/* ------------------------------------------------------------------------ */
/* HUD                                                                       */
/* ------------------------------------------------------------------------ */

static void draw_hud(at_renderer2d *r2d, const at_font *font, float width, float height,
                     const at_renderer_stats *stats, int effect, bool shadows, uint32_t fps) {
    char   text[2048];
    size_t used = 0;

    used += (size_t)snprintf(text + used, sizeof(text) - used,
                             "%u FPS   %u draw calls\n"
                             "0-5: effect %s\n"
                             "Space: fade   F: shadows %s\n"
                             "Hold right mouse: look   WASD: move   R: reset\n"
                             "\n"
                             "Passes of the last frame:\n",
                             (unsigned)fps, (unsigned)stats->draw_calls,
                             k_preset_names[effect], shadows ? "ON" : "OFF");

    for (uint32_t i = 0; i < stats->pass_count && used < sizeof(text) - 96; ++i) {
        const at_pass_stats *pass = &stats->passes[i];
        used += (size_t)snprintf(text + used, sizeof(text) - used,
                                 "  %-12s %4ux%-4u %3u draws%s\n", pass->name,
                                 (unsigned)pass->width, (unsigned)pass->height,
                                 (unsigned)pass->draw_calls, pass->depth_only ? "  (depth)" : "");
    }

    const float scale   = 2.0f;
    const float margin  = 8.0f;
    const float padding = 8.0f;
    at_vec2     size    = at_font_measure(font, text, scale);
    at_vec2     box     = at_vec2_make(size.x + 2.0f * padding, size.y + 2.0f * padding);
    float       left    = -width * 0.5f + margin;
    float       top     = height * 0.5f - margin;

    at_renderer2d_draw_rect(r2d, at_vec2_make(left + box.x * 0.5f, top - box.y * 0.5f), box,
                            0.0f, at_color_rgba(0.0f, 0.0f, 0.0f, 0.6f));
    at_renderer2d_draw_text(r2d, font, text, at_vec2_make(left + padding, top - padding), scale,
                            at_color_white());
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
        .app_name          = "Render Passes Example",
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
    world.floor  = at_mesh_create_plane(renderer, 80.0f, 80.0f, 1, 1);
    world.cube   = at_mesh_create_cube(renderer, at_vec3_one());
    world.sphere = at_mesh_create_sphere(renderer, 1.0f, 32, 16);

    /* The scene's target starts at the window's size and follows it */
    uint32_t start_width  = 0;
    uint32_t start_height = 0;
    at_renderer_get_size(renderer, &start_width, &start_height);
    at_render_target *scene_target = at_render_target_create(renderer, start_width,
                                                             start_height, NULL);

    at_postprocess *effects = at_postprocess_create(renderer);
    at_renderer3d  *r3d     = at_renderer3d_create(renderer);
    at_renderer2d  *r2d     = at_renderer2d_create(renderer, NULL);
    at_font        *font    = at_font_create_default(renderer);

    if (world.floor && world.cube && world.sphere && scene_target && effects && r3d && r2d &&
        font) {
        at_sky sky = at_sky_make_gradient();
        at_renderer3d_set_sky(r3d, &sky);

        at_shadow_settings shadows = at_shadow_settings_make();
        shadows.distance           = 45.0f;

        at_camera3d   camera = at_camera3d_make();
        at_fly_camera fly    = at_fly_camera_make();
        reset_camera(&camera, &fly);

        int         effect      = 1;
        bool        fading      = false;
        float       fade        = 0.0f;
        float       time        = 0.0f;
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
            const at_key keys[6] = { AT_KEY_0, AT_KEY_1, AT_KEY_2, AT_KEY_3, AT_KEY_4, AT_KEY_5 };
            for (int i = 0; i < 6; ++i) {
                if (at_window_was_key_pressed(window, keys[i])) {
                    effect = i;
                }
            }
            if (at_window_was_key_pressed(window, AT_KEY_SPACE)) {
                fading = !fading;
            }
            if (at_window_was_key_pressed(window, AT_KEY_F)) {
                shadows.enabled = !shadows.enabled;
            }
            fade = at_clampf(fade + (fading ? dt : -dt) * 1.5f, 0.0f, 1.0f);

            at_fly_camera_update(&fly, &camera, window, dt);
            at_renderer3d_set_shadows(r3d, &shadows);

            if (!at_renderer_begin_frame(renderer)) {
                continue;
            }

            /* Keep the scene's target the size of the window */
            uint32_t width  = 0;
            uint32_t height = 0;
            at_renderer_get_size(renderer, &width, &height);
            uint32_t target_width  = 0;
            uint32_t target_height = 0;
            at_render_target_get_size(scene_target, &target_width, &target_height);
            if (width != target_width || height != target_height) {
                at_render_target_resize(renderer, scene_target, width, height);
            }

            /* Pass 1: the scene, into the target */
            at_pass_desc scene_pass = at_pass_desc_make("scene", scene_target);
            at_renderer_begin_pass(renderer, &scene_pass);
            at_renderer3d_begin(r3d, &camera);
            at_directional_light sun = at_directional_light_make(sky.sun_direction,
                                                                 sky.sun_color, 1.0f);
            at_renderer3d_add_directional_light(r3d, &sun);
            draw_world(r3d, &world, time);
            at_renderer3d_end(r3d);
            at_renderer_end_pass(renderer);

            /* Pass 2: the picture onto the screen, through the effects */
            at_post_settings settings = preset(effect);
            settings.fade             = fade;

            at_pass_desc post_pass = at_pass_desc_make("post", NULL);
            at_renderer_begin_pass(renderer, &post_pass);
            at_postprocess_draw(effects, at_render_target_get_texture(scene_target), &settings);
            at_renderer_end_pass(renderer);

            /* Pass 3: the HUD over it, kept out of the effects */
            at_pass_desc hud_pass = at_pass_desc_make("hud", NULL);
            hud_pass.load         = AT_PASS_KEEP;
            at_renderer_begin_pass(renderer, &hud_pass);
            at_renderer2d_begin(r2d, &hud_camera);
            draw_hud(r2d, font, (float)width, (float)height, at_renderer_get_stats(renderer),
                     effect, shadows.enabled, fps);
            at_renderer2d_end(r2d);
            at_renderer_end_pass(renderer);

            at_renderer_end_frame(renderer);
        }
    }

    /* Destroy in reverse order of creation */
    at_window_set_mouse_captured(window, false);
    at_font_destroy(renderer, font);
    at_renderer2d_destroy(r2d);
    at_renderer3d_destroy(r3d);
    at_postprocess_destroy(effects);
    at_render_target_destroy(renderer, scene_target);
    at_mesh_destroy(renderer, world.sphere);
    at_mesh_destroy(renderer, world.cube);
    at_mesh_destroy(renderer, world.floor);
    at_renderer_destroy(renderer);
    at_window_destroy(window);
    at_platform_shutdown();
    return 0;
}
