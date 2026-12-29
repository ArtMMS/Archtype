/*
 * 2D over 3D example: a 3D scene with a HUD drawn on top by the 2D
 * renderer, and 2D attached to the 3D objects: names and health bars that
 * follow them, arrows at the edges of the screen pointing to the ones out
 * of view, and brackets around the one under the crosshair.
 *
 *   Space or F:                hit the target under the crosshair
 *   L:                         labels on / off
 *   P:                         pause the targets
 *   Right mouse button (hold): look around
 *   W A S D:                   move
 *   E / Q:                     up / down
 *   Shift (hold):              faster
 *   Mouse wheel:               change the speed
 *   R:                         reset the camera
 *   Esc:                       quit
 *
 * How it works: the 3D renderer draws the scene, then the 2D renderer draws
 * on top (it doesn't test depth). at_camera3d_project turns a point of the
 * world into a screen position and a distance, and at_camera2d_screen_to_world
 * turns that screen position into the HUD camera's units, so 2D can be drawn
 * right over a 3D object.
 */

#include <math.h>
#include <stdio.h>

#include <archtype/archtype.h>

#define WINDOW_TITLE "Archtype - 2D over 3D"

#define TARGET_COUNT   7
#define LABEL_DISTANCE 70.0f /* Labels fade out up to this distance       */
#define EDGE_MARGIN    48.0f /* Off-screen arrows stay this far from edges */

/* ------------------------------------------------------------------------ */
/* Scene                                                                     */
/* ------------------------------------------------------------------------ */

typedef struct target {
    const char *name;
    uint32_t    color;
    float       radius;  /* Of its bounding sphere           */
    bool        sphere;  /* Sphere or cube                   */
    float       orbit;   /* Distance from the center         */
    float       speed;   /* Radians per second around it     */
    float       phase;
    float       height;
    float       health;  /* 0 to 1                           */
    float       flash;   /* Seconds of white flash after hit */
    at_vec3     position;
} target;

static target s_targets[TARGET_COUNT] = {
    { "Scout",    0xE05A4FFF, 0.8f, true,   6.0f,  0.50f, 0.0f, 1.2f, 1.0f, 0.0f, { 0.0f, 0.0f, 0.0f } },
    { "Guardian", 0x4F8FE0FF, 1.2f, false, 10.0f, -0.30f, 1.0f, 1.5f, 1.0f, 0.0f, { 0.0f, 0.0f, 0.0f } },
    { "Drone",    0xE0C04FFF, 0.6f, true,  14.0f,  0.70f, 2.0f, 4.0f, 1.0f, 0.0f, { 0.0f, 0.0f, 0.0f } },
    { "Sentinel", 0x6FD08CFF, 1.5f, false, 18.0f,  0.20f, 3.0f, 1.8f, 1.0f, 0.0f, { 0.0f, 0.0f, 0.0f } },
    { "Wisp",     0xC77DD9FF, 0.5f, true,  24.0f, -0.45f, 4.0f, 3.0f, 1.0f, 0.0f, { 0.0f, 0.0f, 0.0f } },
    { "Titan",    0xD98B4AFF, 2.5f, false, 34.0f,  0.10f, 5.0f, 3.0f, 1.0f, 0.0f, { 0.0f, 0.0f, 0.0f } },
    { "Beacon",   0xFFFFFFFF, 1.0f, true,  60.0f,  0.05f, 0.5f, 6.0f, 1.0f, 0.0f, { 0.0f, 0.0f, 0.0f } },
};

static void update_targets(float time) {
    for (int i = 0; i < TARGET_COUNT; ++i) {
        target *t = &s_targets[i];
        float   a = t->phase + time * t->speed;
        t->position = at_vec3_make(cosf(a) * t->orbit,
                                   t->height + 0.4f * sinf(time * 1.7f + t->phase),
                                   sinf(a) * t->orbit);
    }
}

/* The target the ray hits first (its bounding sphere), or -1 */
static int pick_target(at_vec3 origin, at_vec3 direction) {
    int   best      = -1;
    float best_dist = 1e30f;
    for (int i = 0; i < TARGET_COUNT; ++i) {
        at_vec3 to_center = at_vec3_sub(s_targets[i].position, origin);
        float   along     = at_vec3_dot(to_center, direction);
        if (along <= 0.0f) {
            continue;
        }
        float closest_sq = at_vec3_length_sq(to_center) - along * along;
        float radius     = s_targets[i].radius;
        if (closest_sq <= radius * radius && along < best_dist) {
            best      = i;
            best_dist = along;
        }
    }
    return best;
}

static void draw_world(at_renderer3d *r3d, at_mesh *floor, at_mesh *cube, at_mesh *sphere,
                       int aimed, float time) {
    at_material ground = at_material_make();
    ground.base_color  = at_color_hex(0x5F6B5AFF);
    ground.specular    = 0.05f;
    at_renderer3d_draw_mesh_ex(r3d, floor, at_mat4_identity(), &ground);

    for (int i = 0; i < TARGET_COUNT; ++i) {
        const target *t = &s_targets[i];

        at_material material = at_material_make();
        material.base_color  = at_color_hex(t->color);
        material.specular    = 0.5f;
        if (t->flash > 0.0f || i == aimed) {
            /* Glows while aimed at, and flashes white when hit */
            material.emissive          = t->flash > 0.0f ? at_color_white()
                                                         : at_color_hex(t->color);
            material.emissive_strength = t->flash > 0.0f ? 1.0f : 0.35f;
        }
        if (i == TARGET_COUNT - 1) {
            material.unlit = true; /* The beacon */
        }

        at_transform transform = at_transform_identity();
        transform.position     = t->position;
        if (t->sphere) {
            transform.scale = at_vec3_make(t->radius, t->radius, t->radius);
        } else {
            /* A cube whose corners touch its bounding sphere, turning */
            float side         = t->radius * 2.0f / sqrtf(3.0f);
            transform.scale    = at_vec3_make(side, side, side);
            transform.rotation = at_quat_from_axis_angle(at_vec3_up(), time * 0.8f + t->phase);
        }
        at_renderer3d_draw_mesh_ex(r3d, t->sphere ? sphere : cube,
                                   at_transform_to_mat4(transform), &material);
    }
}

/* ------------------------------------------------------------------------ */
/* 2D attached to the 3D objects                                             */
/* ------------------------------------------------------------------------ */

typedef struct hud_view {
    at_renderer2d     *r2d;
    const at_font     *font;
    const at_camera3d *camera;
    at_camera2d        hud_camera;
    float              width;  /* Viewport, pixels */
    float              height;
} hud_view;

/* A screen position (pixels, Y down) in the HUD camera's units (Y up) */
static at_vec2 to_hud(const hud_view *view, float x, float y) {
    return at_camera2d_screen_to_world(&view->hud_camera, at_vec2_make(x, y), view->width,
                                       view->height);
}

static bool on_screen(const hud_view *view, at_vec3 projected) {
    return projected.x >= 0.0f && projected.x <= view->width &&
           projected.y >= 0.0f && projected.y <= view->height;
}

static at_color with_alpha(at_color color, float alpha) {
    color.a *= alpha;
    return color;
}

/* Name, distance and health bar above a target, smaller and fainter far away */
static void draw_label(const hud_view *view, const target *t, at_vec3 projected) {
    float fade = 1.0f - at_clampf((projected.z - LABEL_DISTANCE * 0.7f) /
                                  (LABEL_DISTANCE * 0.3f), 0.0f, 1.0f);
    if (fade <= 0.0f) {
        return;
    }

    float   scale = projected.z < 20.0f ? 2.0f : 1.0f; /* Whole scales keep the font sharp */
    at_vec2 top   = to_hud(view, projected.x, projected.y);

    char text[64];
    snprintf(text, sizeof(text), "%s  %.0fm", t->name, (double)projected.z);

    at_text_desc desc = at_text_desc_make(view->font, text,
                                          at_vec2_make(top.x, top.y + 22.0f * scale));
    desc.scale = scale;
    desc.color = with_alpha(at_color_white(), fade);
    desc.align = AT_TEXT_ALIGN_CENTER;

    /* A dark outline: the same text, shifted, first */
    at_text_desc shadow = desc;
    shadow.position     = at_vec2_make(desc.position.x + scale, desc.position.y - scale);
    shadow.color        = with_alpha(at_color_black(), 0.7f * fade);
    at_renderer2d_draw_text_ex(view->r2d, &shadow);
    at_renderer2d_draw_text_ex(view->r2d, &desc);

    /* Health bar */
    float   bar_width = 60.0f * scale * 0.75f;
    float   bar_y     = top.y + 6.0f * scale;
    at_color fill     = t->health > 0.5f ? at_color_hex(0x6FD08CFF)
                      : (t->health > 0.25f ? at_color_hex(0xE0C04FFF) : at_color_hex(0xE05A4FFF));
    at_renderer2d_draw_rect(view->r2d, at_vec2_make(top.x, bar_y),
                            at_vec2_make(bar_width + 2.0f, 5.0f * scale + 2.0f), 0.0f,
                            with_alpha(at_color_black(), 0.6f * fade));
    float filled = bar_width * t->health;
    at_renderer2d_draw_rect(view->r2d,
                            at_vec2_make(top.x - (bar_width - filled) * 0.5f, bar_y),
                            at_vec2_make(filled, 5.0f * scale), 0.0f, with_alpha(fill, fade));
}

/* An arrow at the edge of the screen, toward a target out of view */
static void draw_edge_arrow(const hud_view *view, const target *t) {
    at_vec2 direction = at_camera3d_screen_direction(view->camera, t->position);
    if (direction.x == 0.0f && direction.y == 0.0f) {
        return;
    }

    /* From the center along the direction, until the margin of the screen */
    float half_w = view->width * 0.5f - EDGE_MARGIN;
    float half_h = view->height * 0.5f - EDGE_MARGIN;
    float reach  = fminf(fabsf(direction.x) > 1e-6f ? half_w / fabsf(direction.x) : 1e30f,
                         fabsf(direction.y) > 1e-6f ? half_h / fabsf(direction.y) : 1e30f);
    at_vec2 tip  = to_hud(view, view->width * 0.5f + direction.x * reach,
                          view->height * 0.5f + direction.y * reach);

    /* In HUD units +Y is up: flip the direction's Y */
    at_vec2 forward = at_vec2_make(direction.x, -direction.y);
    at_vec2 side    = at_vec2_make(-forward.y, forward.x);
    at_vec2 base    = at_vec2_sub(tip, at_vec2_scale(forward, 18.0f));

    at_color color = at_color_hex(t->color);
    at_renderer2d_draw_triangle(view->r2d, tip, at_vec2_add(base, at_vec2_scale(side, 10.0f)),
                                at_vec2_sub(base, at_vec2_scale(side, 10.0f)), color);

    char text[48];
    snprintf(text, sizeof(text), "%s %.0fm", t->name,
             (double)at_vec3_distance(t->position, view->camera->position));
    at_text_desc desc = at_text_desc_make(view->font, text,
                                          at_vec2_sub(base, at_vec2_scale(forward, 6.0f)));
    desc.align = direction.x > 0.3f ? AT_TEXT_ALIGN_RIGHT
               : (direction.x < -0.3f ? AT_TEXT_ALIGN_LEFT : AT_TEXT_ALIGN_CENTER);
    desc.color = color;
    if (direction.y < -0.3f) {
        desc.position.y -= 4.0f; /* Near the top: the text goes below the arrow */
    } else {
        desc.position.y += 14.0f;
    }
    at_renderer2d_draw_text_ex(view->r2d, &desc);
}

/* Corner brackets around the aimed target: the box of its bounding sphere */
/* on screen                                                               */
static void draw_brackets(const hud_view *view, const target *t, at_vec3 projected) {
    float   pixels_per_unit = view->height * 0.5f / tanf(view->camera->fov_y * 0.5f)
                            / at_maxf(projected.z, 0.01f);
    float   half    = t->radius * pixels_per_unit + 6.0f;
    float   length  = at_maxf(half * 0.35f, 6.0f);
    at_vec2 center  = to_hud(view, projected.x, projected.y);
    at_color color  = at_color_hex(0xFFE08AFF);

    for (int corner = 0; corner < 4; ++corner) {
        float   sx = corner % 2 ? 1.0f : -1.0f;
        float   sy = corner / 2 ? 1.0f : -1.0f;
        at_vec2 p  = at_vec2_make(center.x + sx * half, center.y + sy * half);
        at_renderer2d_draw_line(view->r2d, p, at_vec2_make(p.x - sx * length, p.y), 2.0f, color);
        at_renderer2d_draw_line(view->r2d, p, at_vec2_make(p.x, p.y - sy * length), 2.0f, color);
    }
}

static void draw_attached(const hud_view *view, int aimed, bool labels) {
    for (int i = 0; i < TARGET_COUNT; ++i) {
        const target *t = &s_targets[i];

        /* Label anchor: just above the target */
        at_vec3 top       = at_vec3_add(t->position, at_vec3_make(0.0f, t->radius, 0.0f));
        at_vec3 projected = at_vec3_zero();
        bool    in_front  = at_camera3d_project(view->camera, top, view->width, view->height,
                                                &projected);

        if (in_front && on_screen(view, projected)) {
            if (labels) {
                draw_label(view, t, projected);
            }
        } else {
            draw_edge_arrow(view, t);
        }

        at_vec3 center;
        if (i == aimed && at_camera3d_project(view->camera, t->position, view->width,
                                              view->height, &center)) {
            draw_brackets(view, t, center);
        }
    }
}

/* ------------------------------------------------------------------------ */
/* HUD                                                                       */
/* ------------------------------------------------------------------------ */

static void draw_hud(const hud_view *view, int aimed, bool labels, bool paused,
                     uint32_t fps) {
    const float scale   = 2.0f;
    const float margin  = 8.0f;
    const float padding = 8.0f;

    char text[512];
    snprintf(text, sizeof(text),
             "%u FPS\n"
             "Space/F: hit   L: labels %s   P: %s\n"
             "Hold right mouse: look   WASD: move   E/Q: up/down\n"
             "Shift: faster   Wheel: speed   R: reset   Esc: quit",
             (unsigned)fps, labels ? "ON" : "OFF", paused ? "resume" : "pause");

    at_vec2 size = at_font_measure(view->font, text, scale);
    at_vec2 box  = at_vec2_make(size.x + 2.0f * padding, size.y + 2.0f * padding);
    at_vec2 top_left = to_hud(view, margin, margin);

    at_renderer2d_draw_rect(view->r2d,
                            at_vec2_make(top_left.x + box.x * 0.5f, top_left.y - box.y * 0.5f),
                            box, 0.0f, at_color_rgba(0.0f, 0.0f, 0.0f, 0.55f));
    at_renderer2d_draw_text(view->r2d, view->font, text,
                            at_vec2_make(top_left.x + padding, top_left.y - padding), scale,
                            at_color_white());

    /* Crosshair, and the aimed target's name under it */
    at_color cross = aimed >= 0 ? at_color_hex(0xFFE08AFF) : at_color_white();
    at_renderer2d_draw_rect(view->r2d, at_vec2_zero(), at_vec2_make(14.0f, 2.0f), 0.0f, cross);
    at_renderer2d_draw_rect(view->r2d, at_vec2_zero(), at_vec2_make(2.0f, 14.0f), 0.0f, cross);
    if (aimed >= 0) {
        at_text_desc desc = at_text_desc_make(view->font, s_targets[aimed].name,
                                              at_vec2_make(0.0f, -16.0f));
        desc.scale = 2.0f;
        desc.color = cross;
        desc.align = AT_TEXT_ALIGN_CENTER;
        at_renderer2d_draw_text_ex(view->r2d, &desc);
    }
}

/* ------------------------------------------------------------------------ */
/* Main                                                                      */
/* ------------------------------------------------------------------------ */

static void reset_camera(at_camera3d *camera, at_fly_camera *fly) {
    *camera          = at_camera3d_make();
    camera->position = at_vec3_make(0.0f, 5.0f, 22.0f);
    camera->far_z    = 500.0f;
    at_camera3d_look_at(camera, at_vec3_make(0.0f, 2.0f, 0.0f), at_vec3_up());

    float speed = fly->speed;
    *fly        = at_fly_camera_make();
    fly->speed  = speed;
    at_fly_camera_sync(fly, camera);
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
        .app_name          = "2D over 3D Example",
        .enable_validation = true,
        .vsync             = true,
    };

    at_renderer *renderer = at_renderer_create(&renderer_desc);
    if (!renderer) {
        at_window_destroy(window);
        at_platform_shutdown();
        return 1;
    }

    at_mesh       *floor  = at_mesh_create_plane(renderer, 200.0f, 200.0f, 1, 1);
    at_mesh       *cube   = at_mesh_create_cube(renderer, at_vec3_one());
    at_mesh       *sphere = at_mesh_create_sphere(renderer, 1.0f, 32, 16);
    at_renderer3d *r3d    = at_renderer3d_create(renderer);
    at_renderer2d *r2d    = at_renderer2d_create(renderer, NULL);
    at_font       *font   = at_font_create_default(renderer);

    if (floor && cube && sphere && r3d && r2d && font) {
        at_sky sky = at_sky_make_gradient();
        at_renderer3d_set_sky(r3d, &sky);

        at_camera3d   camera = at_camera3d_make();
        at_fly_camera fly    = at_fly_camera_make();
        reset_camera(&camera, &fly);

        bool     labels    = true;
        bool     paused    = false;
        float    time      = 0.0f;
        double   last_time = at_platform_get_time();
        double   fps_timer = 0.0;
        uint32_t frames    = 0;
        uint32_t fps       = 0;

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
            if (at_window_was_key_pressed(window, AT_KEY_L)) {
                labels = !labels;
            }
            if (at_window_was_key_pressed(window, AT_KEY_P)) {
                paused = !paused;
            }
            at_fly_camera_update(&fly, &camera, window, dt);

            if (!paused) {
                time += dt;
            }
            update_targets(time);

            uint32_t width  = 0;
            uint32_t height = 0;
            at_renderer_get_size(renderer, &width, &height);

            /* What the crosshair (the center of the screen) points at */
            at_vec3 origin, direction;
            at_camera3d_screen_to_ray(&camera, at_vec2_make(width * 0.5f, height * 0.5f),
                                      (float)width, (float)height, &origin, &direction);
            int aimed = pick_target(origin, direction);

            if (aimed >= 0 && (at_window_was_key_pressed(window, AT_KEY_SPACE) ||
                               at_window_was_key_pressed(window, AT_KEY_F))) {
                target *t = &s_targets[aimed];
                t->health -= 0.2f;
                t->flash   = 0.12f;
                if (t->health <= 0.01f) {
                    t->health = 1.0f; /* Back to full: it's only a demo */
                }
            }
            for (int i = 0; i < TARGET_COUNT; ++i) {
                s_targets[i].flash = at_maxf(s_targets[i].flash - dt, 0.0f);
            }

            if (!at_renderer_begin_frame(renderer)) {
                continue;
            }

            /* 1. The 3D scene */
            at_renderer3d_begin(r3d, &camera);
            at_directional_light sun = at_directional_light_make(sky.sun_direction,
                                                                 sky.sun_color, 1.0f);
            at_renderer3d_add_directional_light(r3d, &sun);
            draw_world(r3d, floor, cube, sphere, aimed, time);
            at_renderer3d_end(r3d);

            /* 2. 2D on top: everything attached to the objects, then the HUD  */
            /*    (a higher layer, so it stays over the labels)                */
            hud_view view;
            view.r2d        = r2d;
            view.font       = font;
            view.camera     = &camera;
            view.hud_camera = at_camera2d_make();
            view.width      = (float)width;
            view.height     = (float)height;

            at_renderer2d_begin(r2d, &view.hud_camera);
            at_renderer2d_set_layer(r2d, 0);
            draw_attached(&view, aimed, labels);
            at_renderer2d_set_layer(r2d, 1);
            draw_hud(&view, aimed, labels, paused, fps);
            at_renderer2d_end(r2d);

            at_renderer_end_frame(renderer);
        }
    }

    /* Destroy in reverse order of creation */
    at_window_set_mouse_captured(window, false);
    at_font_destroy(renderer, font);
    at_renderer2d_destroy(r2d);
    at_renderer3d_destroy(r3d);
    at_mesh_destroy(renderer, sphere);
    at_mesh_destroy(renderer, cube);
    at_mesh_destroy(renderer, floor);
    at_renderer_destroy(renderer);
    at_window_destroy(window);
    at_platform_shutdown();
    return 0;
}
