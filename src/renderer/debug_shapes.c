/* Shapes for debug drawing (see debug_draw.h), made of at_debug_draw_line. */

#include "archtype/renderer/debug_draw.h"

#include <math.h>

#define AT_DEBUG_CIRCLE_SEGMENTS 32
#define AT_DEBUG_MAX_GRID_LINES  1001 /* Per direction */

/* Any unit vector perpendicular to v (unit) */
static at_vec3 perpendicular(at_vec3 v) {
    at_vec3 other = fabsf(v.y) < 0.99f ? at_vec3_up() : at_vec3_make(1.0f, 0.0f, 0.0f);
    return at_vec3_normalize(at_vec3_cross(v, other));
}

static at_vec3 transform_point(at_mat4 m, at_vec3 p) {
    return at_vec3_make(m.m[0][0] * p.x + m.m[1][0] * p.y + m.m[2][0] * p.z + m.m[3][0],
                        m.m[0][1] * p.x + m.m[1][1] * p.y + m.m[2][1] * p.z + m.m[3][1],
                        m.m[0][2] * p.x + m.m[1][2] * p.y + m.m[2][2] * p.z + m.m[3][2]);
}

void at_debug_draw_arrow(at_debug_draw *debug, at_vec3 from, at_vec3 to, at_color color) {
    at_debug_draw_line(debug, from, to, color);

    at_vec3 along  = at_vec3_sub(to, from);
    float   length = at_vec3_length(along);
    if (length < 1e-6f) {
        return;
    }

    /* Four short lines back from the tip, a fifth of the length (at most */
    /* 0.5 units), spread like a cone                                     */
    at_vec3 direction = at_vec3_scale(along, 1.0f / length);
    float   head      = at_minf(length * 0.2f, 0.5f);
    at_vec3 back      = at_vec3_sub(to, at_vec3_scale(direction, head));
    at_vec3 side      = at_vec3_scale(perpendicular(direction), head * 0.4f);
    at_vec3 up        = at_vec3_scale(at_vec3_normalize(at_vec3_cross(direction, side)),
                                      head * 0.4f);

    at_debug_draw_line(debug, to, at_vec3_add(back, side), color);
    at_debug_draw_line(debug, to, at_vec3_sub(back, side), color);
    at_debug_draw_line(debug, to, at_vec3_add(back, up), color);
    at_debug_draw_line(debug, to, at_vec3_sub(back, up), color);
}

void at_debug_draw_cross(at_debug_draw *debug, at_vec3 point, float size, at_color color) {
    float h = size * 0.5f;
    at_debug_draw_line(debug, at_vec3_make(point.x - h, point.y, point.z),
                       at_vec3_make(point.x + h, point.y, point.z), color);
    at_debug_draw_line(debug, at_vec3_make(point.x, point.y - h, point.z),
                       at_vec3_make(point.x, point.y + h, point.z), color);
    at_debug_draw_line(debug, at_vec3_make(point.x, point.y, point.z - h),
                       at_vec3_make(point.x, point.y, point.z + h), color);
}

/* The 12 edges between 8 corners, numbered by their bits: x = 1, y = 2, z = 4 */
static void draw_corners(at_debug_draw *debug, const at_vec3 corners[8], at_color color) {
    for (int i = 0; i < 8; ++i) {
        for (int bit = 1; bit < 8; bit <<= 1) {
            if (!(i & bit)) {
                at_debug_draw_line(debug, corners[i], corners[i | bit], color);
            }
        }
    }
}

void at_debug_draw_box(at_debug_draw *debug, at_vec3 center, at_vec3 size, at_color color) {
    at_vec3 corners[8];
    for (int i = 0; i < 8; ++i) {
        corners[i] = at_vec3_make(center.x + size.x * ((i & 1) ? 0.5f : -0.5f),
                                  center.y + size.y * ((i & 2) ? 0.5f : -0.5f),
                                  center.z + size.z * ((i & 4) ? 0.5f : -0.5f));
    }
    draw_corners(debug, corners, color);
}

void at_debug_draw_box_transform(at_debug_draw *debug, at_mat4 transform, at_color color) {
    at_vec3 corners[8];
    for (int i = 0; i < 8; ++i) {
        corners[i] = transform_point(transform, at_vec3_make((i & 1) ? 0.5f : -0.5f,
                                                             (i & 2) ? 0.5f : -0.5f,
                                                             (i & 4) ? 0.5f : -0.5f));
    }
    draw_corners(debug, corners, color);
}

void at_debug_draw_circle(at_debug_draw *debug, at_vec3 center, at_vec3 normal, float radius,
                          at_color color) {
    if (at_vec3_length_sq(normal) < 1e-12f) {
        normal = at_vec3_up();
    }
    normal    = at_vec3_normalize(normal);
    at_vec3 u = at_vec3_scale(perpendicular(normal), radius);
    at_vec3 v = at_vec3_scale(at_vec3_normalize(at_vec3_cross(normal, u)), radius);

    at_vec3 previous = at_vec3_add(center, u);
    for (int i = 1; i <= AT_DEBUG_CIRCLE_SEGMENTS; ++i) {
        float   angle = AT_TAU * (float)i / (float)AT_DEBUG_CIRCLE_SEGMENTS;
        at_vec3 point = at_vec3_add(center, at_vec3_add(at_vec3_scale(u, cosf(angle)),
                                                        at_vec3_scale(v, sinf(angle))));
        at_debug_draw_line(debug, previous, point, color);
        previous = point;
    }
}

void at_debug_draw_sphere(at_debug_draw *debug, at_vec3 center, float radius, at_color color) {
    at_debug_draw_circle(debug, center, at_vec3_make(1.0f, 0.0f, 0.0f), radius, color);
    at_debug_draw_circle(debug, center, at_vec3_make(0.0f, 1.0f, 0.0f), radius, color);
    at_debug_draw_circle(debug, center, at_vec3_make(0.0f, 0.0f, 1.0f), radius, color);
}

void at_debug_draw_axes(at_debug_draw *debug, at_mat4 transform, float size) {
    at_vec3 origin = at_vec3_make(transform.m[3][0], transform.m[3][1], transform.m[3][2]);
    const at_color colors[3] = { at_color_rgb(1.0f, 0.25f, 0.25f),
                                 at_color_rgb(0.3f, 1.0f, 0.3f),
                                 at_color_rgb(0.3f, 0.5f, 1.0f) };

    for (int axis = 0; axis < 3; ++axis) {
        /* The matrix's column: the axis turned (its scale left out) */
        at_vec3 direction = at_vec3_make(transform.m[axis][0], transform.m[axis][1],
                                         transform.m[axis][2]);
        if (at_vec3_length_sq(direction) < 1e-12f) {
            continue;
        }
        direction = at_vec3_normalize(direction);
        at_debug_draw_arrow(debug, origin, at_vec3_add(origin, at_vec3_scale(direction, size)),
                            colors[axis]);
    }
}

void at_debug_draw_grid(at_debug_draw *debug, at_vec3 center, float size, float spacing,
                        at_color color) {
    if (size <= 0.0f || spacing <= 0.0f) {
        return;
    }

    int half = (int)floorf(size * 0.5f / spacing);
    if (half * 2 + 1 > AT_DEBUG_MAX_GRID_LINES) {
        half = (AT_DEBUG_MAX_GRID_LINES - 1) / 2;
    }
    float reach = (float)half * spacing;

    /* The middle lines along each axis, in the axis colors (red X, blue Z) */
    at_color x_axis = at_color_rgba(1.0f, 0.3f, 0.3f, at_maxf(color.a, 0.6f));
    at_color z_axis = at_color_rgba(0.3f, 0.5f, 1.0f, at_maxf(color.a, 0.6f));

    for (int i = -half; i <= half; ++i) {
        float offset = (float)i * spacing;
        /* Along X (at a fixed Z), and along Z (at a fixed X) */
        at_debug_draw_line(debug, at_vec3_make(center.x - reach, center.y, center.z + offset),
                           at_vec3_make(center.x + reach, center.y, center.z + offset),
                           i == 0 ? x_axis : color);
        at_debug_draw_line(debug, at_vec3_make(center.x + offset, center.y, center.z - reach),
                           at_vec3_make(center.x + offset, center.y, center.z + reach),
                           i == 0 ? z_axis : color);
    }
}

void at_debug_draw_frustum(at_debug_draw *debug, const at_camera3d *camera, float aspect,
                           float max_distance, at_color color) {
    if (!camera) {
        return;
    }

    at_camera3d view = *camera;
    if (max_distance > 0.0f && max_distance < view.far_z) {
        view.far_z = at_maxf(max_distance, view.near_z * 1.01f);
    }

    /* The corners of the view in Vulkan's clip space (x and y from -1 to 1, */
    /* depth 0 at near and 1 at far), taken back into the world              */
    at_mat4 inverse = at_mat4_inverse(at_mat4_mul(at_camera3d_projection(&view, aspect),
                                                  at_camera3d_view(&view)));
    at_vec3 corners[8];
    for (int i = 0; i < 8; ++i) {
        at_vec4 clip  = at_vec4_make((i & 1) ? 1.0f : -1.0f, (i & 2) ? 1.0f : -1.0f,
                                     (i & 4) ? 1.0f : 0.0f, 1.0f);
        at_vec4 world = at_mat4_mul_vec4(inverse, clip);
        corners[i]    = at_vec3_make(world.x / world.w, world.y / world.w, world.z / world.w);
    }
    draw_corners(debug, corners, color);

    /* Lines from the camera to the near corners: shows where it is */
    for (int i = 0; i < 4; ++i) {
        at_debug_draw_line(debug, camera->position, corners[i], color);
    }
}
