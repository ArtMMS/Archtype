/* Lights and the ambient light of the 3D renderer (see renderer3d_internal.h) */

#include "renderer/renderer3d_internal.h"

#include <stdio.h>

/* The sun of passes without lights, until the first light is added */
static at_directional_light default_sun(void) {
    return at_directional_light_make(at_vec3_make(-0.4f, -1.0f, -0.3f),
                                     at_color_rgb(0.98f, 0.95f, 0.90f), 1.0f);
}

uint32_t at_r3d_directional_lights(const at_renderer3d *renderer3d,
                                   const at_directional_light **lights,
                                   at_directional_light *sun) {
    if (!renderer3d->uses_lights) {
        *sun    = default_sun();
        *lights = sun;
        return 1;
    }
    *lights = renderer3d->directional_lights;
    return renderer3d->directional_count;
}

void at_r3d_fill_lights(const at_renderer3d *renderer3d, at_frame_uniforms3d *frame) {
    float intensity = at_maxf(renderer3d->ambient_intensity, 0.0f);
    at_r3d_linear_color(frame->ambient_sky, renderer3d->ambient_sky, intensity, 1.0f);
    at_r3d_linear_color(frame->ambient_ground, renderer3d->ambient_ground, intensity, 1.0f);

    /* Directional */
    at_directional_light        sun;
    const at_directional_light *directional = NULL;
    uint32_t count = at_r3d_directional_lights(renderer3d, &directional, &sun);

    for (uint32_t i = 0; i < count; ++i) {
        at_vec3 direction = at_r3d_unit_direction(directional[i].direction);
        at_r3d_set4(frame->directional[i].direction, direction.x, direction.y, direction.z, 0.0f);
        at_r3d_linear_color(frame->directional[i].color, directional[i].color,
                            directional[i].intensity, 0.0f);
    }
    frame->light_counts[0] = count;

    /* Point */
    for (uint32_t i = 0; i < renderer3d->point_count; ++i) {
        const at_point_light *light = &renderer3d->point_lights[i];
        at_r3d_set4(frame->point[i].position_range, light->position.x, light->position.y,
                    light->position.z, at_maxf(light->range, 0.01f));
        at_r3d_linear_color(frame->point[i].color, light->color, light->intensity, 0.0f);
    }
    frame->light_counts[1] = renderer3d->point_count;

    /* Spot: the cone edges as cosines; inner stays inside outer, so the */
    /* fade between them is never zero-width                             */
    for (uint32_t i = 0; i < renderer3d->spot_count; ++i) {
        const at_spot_light *light = &renderer3d->spot_lights[i];

        float   outer     = at_clampf(light->outer_angle, 0.01f, AT_PI - 0.01f);
        float   inner     = at_clampf(light->inner_angle, 0.0f, outer * 0.99f);
        at_vec3 direction = at_r3d_unit_direction(light->direction);

        at_r3d_set4(frame->spot[i].position_range, light->position.x, light->position.y,
                    light->position.z, at_maxf(light->range, 0.01f));
        at_r3d_set4(frame->spot[i].direction_cos_outer, direction.x, direction.y, direction.z,
                    cosf(outer));
        at_r3d_linear_color(frame->spot[i].color_cos_inner, light->color, light->intensity,
                            cosf(inner));
    }
    frame->light_counts[2] = renderer3d->spot_count;
    frame->light_counts[3] = 0; /* Set by the shadows, when they are cast */
}

/* Common checks for adding a light; false if it must be skipped */
static bool accept_light(at_renderer3d *renderer3d, uint32_t count, uint32_t max,
                         const char *kind) {
    if (!at_r3d_check_active(renderer3d)) {
        return false;
    }

    /* From now on, passes have only the lights they are given */
    renderer3d->uses_lights = true;

    if (count >= max) {
        if (!renderer3d->lights_warned) {
            fprintf(stderr, "[archtype] Too many %s lights in one 3D pass (max %u): "
                            "the rest are ignored\n", kind, (unsigned)max);
            renderer3d->lights_warned = true;
        }
        return false;
    }
    return true;
}

void at_renderer3d_add_directional_light(at_renderer3d *renderer3d,
                                         const at_directional_light *light) {
    if (!renderer3d || !light ||
        !accept_light(renderer3d, renderer3d->directional_count,
                      AT_RENDERER3D_MAX_DIRECTIONAL_LIGHTS, "directional")) {
        return;
    }
    renderer3d->directional_lights[renderer3d->directional_count++] = *light;
}

void at_renderer3d_add_point_light(at_renderer3d *renderer3d, const at_point_light *light) {
    if (!renderer3d || !light ||
        !accept_light(renderer3d, renderer3d->point_count, AT_RENDERER3D_MAX_POINT_LIGHTS,
                      "point")) {
        return;
    }
    renderer3d->point_lights[renderer3d->point_count++] = *light;
}

void at_renderer3d_add_spot_light(at_renderer3d *renderer3d, const at_spot_light *light) {
    if (!renderer3d || !light ||
        !accept_light(renderer3d, renderer3d->spot_count, AT_RENDERER3D_MAX_SPOT_LIGHTS,
                      "spot")) {
        return;
    }
    renderer3d->spot_lights[renderer3d->spot_count++] = *light;
}

void at_renderer3d_set_ambient(at_renderer3d *renderer3d, at_color sky, at_color ground,
                               float intensity) {
    if (!renderer3d) {
        return;
    }
    renderer3d->ambient_sky       = sky;
    renderer3d->ambient_ground    = ground;
    renderer3d->ambient_intensity = intensity;
}
