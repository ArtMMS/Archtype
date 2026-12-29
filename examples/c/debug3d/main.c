/*
 * Debug drawing example: lines over a 3D scene to see what the code knows.
 *
 *   G:                         grid on the floor
 *   A:                         axes of every object (how it is turned)
 *   B:                         bounds: boxes and spheres around the objects
 *   V:                         velocity arrows
 *   C:                         a second camera's view (its frustum)
 *   T:                         all lines on top of everything / depth tested
 *   M:                         wireframe: off, over the meshes, edges only
 *   H:                         stats panel: full, compact, off
 *   F9:                        simulate a lost GPU (the example closes,
 *                              as a game would; see the terminal)
 *   Right mouse button (hold): look around
 *   W A S D:                   move
 *   E / Q:                     up / down
 *   Shift (hold):              faster
 *   R:                         reset the camera
 *   Esc:                       quit
 *
 * The crosshair casts a ray: where it meets the floor gets a marker, and
 * the object it hits is outlined in yellow on top of everything. The last
 * object's material has wireframe on: it is always drawn as edges.
 */

#include <math.h>
#include <stdio.h>

#include <archtype/archtype.h>

#define WINDOW_TITLE "Archtype - Debug Draw"

#define OBJECT_COUNT 9

static const char *k_wireframe_names[3] = { "off", "over the meshes", "edges only" };

/* ------------------------------------------------------------------------ */
/* Scene                                                                     */
/* ------------------------------------------------------------------------ */

typedef struct object {
    bool     sphere;
    float    size;
    float    orbit;
    float    speed;
    float    phase;
    uint32_t color;
    at_vec3  position;
    at_vec3  velocity;
    at_quat  rotation;
} object;

static object s_objects[OBJECT_COUNT];

static void setup_objects(void) {
    const uint32_t colors[4] = { 0xD9483BFF, 0xF2C14EFF, 0x3E8EDEFF, 0x6FD08CFF };
    for (int i = 0; i < OBJECT_COUNT; ++i) {
        object *o = &s_objects[i];
        o->sphere = i % 3 == 1;
        o->size   = 0.8f + 0.25f * (float)(i % 4);
        o->orbit  = 3.0f + 1.4f * (float)i;
        o->speed  = (i % 2 ? 0.35f : -0.25f) * (1.0f + 0.1f * (float)i);
        o->phase  = (float)i * 0.9f;
        o->color  = colors[i % 4];
    }
}

static at_vec3 orbit_position(const object *o, float time) {
    float a = o->phase + time * o->speed;
    return at_vec3_make(cosf(a) * o->orbit, o->size * 0.5f + 0.5f + 0.4f * sinf(time + o->phase),
                        sinf(a) * o->orbit);
}

static void update_objects(float time) {
    for (int i = 0; i < OBJECT_COUNT; ++i) {
        object *o   = &s_objects[i];
        o->position = orbit_position(o, time);
        /* Velocity: the change over a short moment */
        o->velocity = at_vec3_scale(at_vec3_sub(orbit_position(o, time + 0.01f), o->position),
                                    100.0f);
        o->rotation = at_quat_from_axis_angle(
            at_vec3_normalize(at_vec3_make(0.3f, 1.0f, 0.4f * (float)(i % 3))),
            time * (0.5f + 0.1f * (float)i));
    }
}

static at_mat4 object_matrix(const object *o) {
    at_transform transform = at_transform_identity();
    transform.position     = o->position;
    transform.rotation     = o->rotation;
    float scale            = o->sphere ? o->size * 0.5f : o->size;
    transform.scale        = at_vec3_make(scale, scale, scale);
    return at_transform_to_mat4(transform);
}

/* The bounding sphere's radius: a sphere's own, a cube's corners */
static float bounding_radius(const object *o) {
    return o->sphere ? o->size * 0.5f : o->size * 0.5f * sqrtf(3.0f);
}

/* The first object whose bounding sphere the ray hits, or -1; *distance */
/* gets how far along the ray                                            */
static int pick(at_vec3 origin, at_vec3 direction, float *distance) {
    int   best = -1;
    float near = 1e30f;
    for (int i = 0; i < OBJECT_COUNT; ++i) {
        at_vec3 to     = at_vec3_sub(s_objects[i].position, origin);
        float   along  = at_vec3_dot(to, direction);
        float   radius = bounding_radius(&s_objects[i]);
        if (along > 0.0f && at_vec3_length_sq(to) - along * along <= radius * radius &&
            along < near) {
            best = i;
            near = along;
        }
    }
    *distance = near;
    return best;
}

/* ------------------------------------------------------------------------ */
/* Main                                                                      */
/* ------------------------------------------------------------------------ */

static void reset_camera(at_camera3d *camera, at_fly_camera *fly) {
    *camera          = at_camera3d_make();
    camera->position = at_vec3_make(0.0f, 9.0f, 22.0f);
    camera->far_z    = 300.0f;
    at_camera3d_look_at(camera, at_vec3_make(0.0f, 0.0f, 0.0f), at_vec3_up());

    float speed = fly->speed;
    *fly        = at_fly_camera_make();
    fly->speed  = speed;
    at_fly_camera_sync(fly, camera);
}

typedef struct overlays {
    bool grid;
    bool axes;
    bool bounds;
    bool velocity;
    bool observer;
    bool on_top;
    int  wireframe; /* at_wireframe_mode */
    int  stats;     /* 0 full panel, 1 compact, 2 off */
} overlays;

static void draw_hud(at_renderer2d *r2d, const at_font *font, float width, float height,
                     const overlays *show, uint32_t lines, uint32_t draw_calls, uint32_t fps) {
    char text[640];
    snprintf(text, sizeof(text),
             "%u FPS   %u draw calls   %u debug lines\n"
             "G: grid %s   A: axes %s   B: bounds %s\n"
             "V: velocity %s   C: second camera %s\n"
             "T: lines %s\n"
             "M: wireframe %s   H: stats panel\n"
             "Hold right mouse: look   WASD: move   R: reset   Esc: quit",
             (unsigned)fps, (unsigned)draw_calls, (unsigned)lines, show->grid ? "ON" : "OFF",
             show->axes ? "ON" : "OFF", show->bounds ? "ON" : "OFF",
             show->velocity ? "ON" : "OFF", show->observer ? "ON" : "OFF",
             show->on_top ? "on top of everything" : "depth tested",
             k_wireframe_names[show->wireframe]);

    const float scale   = 2.0f;
    const float margin  = 8.0f;
    const float padding = 8.0f;
    at_vec2     size    = at_font_measure(font, text, scale);
    at_vec2     box     = at_vec2_make(size.x + 2.0f * padding, size.y + 2.0f * padding);
    float       left    = -width * 0.5f + margin;
    float       top     = height * 0.5f - margin;

    at_renderer2d_draw_rect(r2d, at_vec2_make(left + box.x * 0.5f, top - box.y * 0.5f), box,
                            0.0f, at_color_rgba(0.0f, 0.0f, 0.0f, 0.55f));
    at_renderer2d_draw_text(r2d, font, text, at_vec2_make(left + padding, top - padding), scale,
                            at_color_white());

    at_renderer2d_draw_rect(r2d, at_vec2_zero(), at_vec2_make(12.0f, 2.0f), 0.0f,
                            at_color_white());
    at_renderer2d_draw_rect(r2d, at_vec2_zero(), at_vec2_make(2.0f, 12.0f), 0.0f,
                            at_color_white());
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
        .app_name          = "Debug Draw Example",
        .enable_validation = true,
        .vsync             = true,
    };

    at_renderer *renderer = at_renderer_create(&renderer_desc);
    if (!renderer) {
        at_window_destroy(window);
        at_platform_shutdown();
        return 1;
    }

    at_mesh       *floor  = at_mesh_create_plane(renderer, 60.0f, 60.0f, 1, 1);
    at_mesh       *cube   = at_mesh_create_cube(renderer, at_vec3_one());
    at_mesh       *sphere = at_mesh_create_sphere(renderer, 1.0f, 32, 16);
    at_renderer3d *r3d    = at_renderer3d_create(renderer);
    at_debug_draw *debug  = at_debug_draw_create(renderer, 0);
    at_renderer2d *r2d    = at_renderer2d_create(renderer, NULL);
    at_font       *font   = at_font_create_default(renderer);

    if (floor && cube && sphere && r3d && debug && r2d && font) {
        setup_objects();

        at_sky sky = at_sky_make_gradient();
        at_renderer3d_set_sky(r3d, &sky);

        at_camera3d   camera = at_camera3d_make();
        at_fly_camera fly    = at_fly_camera_make();
        reset_camera(&camera, &fly);

        overlays    show       = { true, true, true, true, true, false, AT_WIREFRAME_OFF, 0 };
        float       time       = 0.0f;
        at_camera2d hud_camera = at_camera2d_make();
        double      last_time  = at_platform_get_time();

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

            /* Frames per second over the last second, measured by the renderer */
            uint32_t fps = (uint32_t)(at_renderer_get_stats(renderer)->fps + 0.5f);

            /* Input */
            if (at_window_was_key_pressed(window, AT_KEY_ESCAPE)) {
                at_window_request_close(window);
            }
            if (at_window_was_key_pressed(window, AT_KEY_R)) {
                reset_camera(&camera, &fly);
            }
            if (at_window_was_key_pressed(window, AT_KEY_G)) {
                show.grid = !show.grid;
            }
            if (at_window_was_key_pressed(window, AT_KEY_A)) {
                show.axes = !show.axes;
            }
            if (at_window_was_key_pressed(window, AT_KEY_B)) {
                show.bounds = !show.bounds;
            }
            if (at_window_was_key_pressed(window, AT_KEY_V)) {
                show.velocity = !show.velocity;
            }
            if (at_window_was_key_pressed(window, AT_KEY_C)) {
                show.observer = !show.observer;
            }
            if (at_window_was_key_pressed(window, AT_KEY_T)) {
                show.on_top = !show.on_top;
            }
            if (at_window_was_key_pressed(window, AT_KEY_F9)) {
                /* What happens when the graphics driver crashes: the next */
                /* begin_frame returns false and the window closes         */
                at_renderer_debug_simulate_device_lost(renderer);
            }
            if (at_window_was_key_pressed(window, AT_KEY_H)) {
                show.stats = (show.stats + 1) % 3;
            }
            if (at_window_was_key_pressed(window, AT_KEY_M)) {
                show.wireframe = (show.wireframe + 1) % 3;
            }
            at_renderer3d_set_wireframe(r3d, (at_wireframe_mode)show.wireframe,
                                        at_color_rgba(0.05f, 0.05f, 0.05f, 0.85f));
            at_fly_camera_update(&fly, &camera, window, dt);
            update_objects(time);

            if (!at_renderer_begin_frame(renderer)) {
                continue;
            }

            uint32_t width  = 0;
            uint32_t height = 0;
            at_renderer_get_size(renderer, &width, &height);

            /* 1. The scene */
            at_renderer3d_begin(r3d, &camera);
            at_directional_light sun = at_directional_light_make(sky.sun_direction,
                                                                 sky.sun_color, 1.0f);
            at_renderer3d_add_directional_light(r3d, &sun);

            at_material ground = at_material_make();
            ground.base_color  = at_color_hex(0x6E7A70FF);
            ground.specular    = 0.0f;
            at_renderer3d_draw_mesh_ex(r3d, floor, at_mat4_identity(), &ground);
            for (int i = 0; i < OBJECT_COUNT; ++i) {
                at_material m = at_material_make();
                m.base_color  = at_color_hex(s_objects[i].color);
                m.wireframe   = i == OBJECT_COUNT - 1; /* Always edges */
                at_renderer3d_draw_mesh_ex(r3d, s_objects[i].sphere ? sphere : cube,
                                           object_matrix(&s_objects[i]), &m);
            }
            at_renderer3d_end(r3d);

            /* 2. Debug lines over it, sharing its depth buffer */
            at_debug_draw_begin(debug, &camera);
            at_debug_draw_set_on_top(debug, show.on_top);

            if (show.grid) {
                at_debug_draw_grid(debug, at_vec3_make(0.0f, 0.01f, 0.0f), 40.0f, 1.0f,
                                   at_color_rgba(1.0f, 1.0f, 1.0f, 0.25f));
            }
            for (int i = 0; i < OBJECT_COUNT; ++i) {
                const object *o = &s_objects[i];
                if (show.axes) {
                    at_debug_draw_axes(debug, object_matrix(o), o->size * 1.2f);
                }
                if (show.bounds) {
                    if (o->sphere) {
                        at_debug_draw_sphere(debug, o->position, bounding_radius(o),
                                             at_color_rgb(0.6f, 1.0f, 1.0f));
                    } else {
                        at_debug_draw_box_transform(debug, object_matrix(o),
                                                    at_color_rgb(0.6f, 1.0f, 1.0f));
                    }
                }
                if (show.velocity) {
                    at_debug_draw_arrow(debug, o->position,
                                        at_vec3_add(o->position, at_vec3_scale(o->velocity, 0.6f)),
                                        at_color_rgb(1.0f, 0.5f, 1.0f));
                }
            }

            /* A second camera circling above, and what it sees */
            if (show.observer) {
                at_camera3d observer = at_camera3d_make();
                observer.position    = at_vec3_make(cosf(time * 0.2f) * 18.0f, 6.0f,
                                                    sinf(time * 0.2f) * 18.0f);
                observer.fov_y       = at_radians(45.0f);
                at_camera3d_look_at(&observer, at_vec3_zero(), at_vec3_up());
                at_debug_draw_frustum(debug, &observer, 16.0f / 9.0f, 12.0f,
                                      at_color_rgb(1.0f, 0.85f, 0.3f));
                at_debug_draw_cross(debug, observer.position, 0.6f,
                                    at_color_rgb(1.0f, 0.85f, 0.3f));
            }

            /* The crosshair's ray: the floor where it lands, and the object it hits */
            at_vec3 origin, direction;
            at_camera3d_screen_to_ray(&camera, at_vec2_make(width * 0.5f, height * 0.5f),
                                      (float)width, (float)height, &origin, &direction);
            if (direction.y < -1e-4f) {
                float   along = -origin.y / direction.y;
                at_vec3 hit   = at_vec3_add(origin, at_vec3_scale(direction, along));
                at_debug_draw_cross(debug, hit, 0.8f, at_color_white());
                at_debug_draw_circle(debug, hit, at_vec3_up(), 0.6f, at_color_white());
            }

            float distance = 0.0f;
            int   aimed    = pick(origin, direction, &distance);
            if (aimed >= 0) {
                const object *o = &s_objects[aimed];
                at_debug_draw_set_on_top(debug, true); /* Seen through anything */
                at_debug_draw_sphere(debug, o->position, bounding_radius(o) * 1.05f,
                                     at_color_rgb(1.0f, 0.9f, 0.2f));
                at_debug_draw_cross(debug, at_vec3_add(origin, at_vec3_scale(direction,
                                                                             distance)),
                                    0.4f, at_color_rgb(1.0f, 0.9f, 0.2f));
            }
            uint32_t lines = at_debug_draw_get_line_count(debug);
            at_debug_draw_end(debug);

            /* 3. HUD (the stats are the last frame's) */
            at_renderer2d_begin(r2d, &hud_camera);
            draw_hud(r2d, font, (float)width, (float)height, &show, lines,
                     at_renderer_get_stats(renderer)->draw_calls, fps);
            if (show.stats < 2) {
                /* The engine's panel: everything, or just the numbers */
                uint32_t flags = show.stats == 0 ? AT_STATS_ALL
                                                 : (AT_STATS_FPS | AT_STATS_DRAW_CALLS);
                at_stats_overlay_draw(r2d, font, renderer, AT_STATS_TOP_RIGHT, flags);
            }
            at_renderer2d_end(r2d);

            at_renderer_end_frame(renderer);
        }
    }

    /* A game would save here, or tell the player why it closed */
    if (at_renderer_is_device_lost(renderer)) {
        printf("The GPU was lost: the example closed\n");
    }

    /* Destroy in reverse order of creation */
    at_window_set_mouse_captured(window, false);
    at_font_destroy(renderer, font);
    at_renderer2d_destroy(r2d);
    at_debug_draw_destroy(debug);
    at_renderer3d_destroy(r3d);
    at_mesh_destroy(renderer, sphere);
    at_mesh_destroy(renderer, cube);
    at_mesh_destroy(renderer, floor);
    at_renderer_destroy(renderer);
    at_window_destroy(window);
    at_platform_shutdown();
    return 0;
}
