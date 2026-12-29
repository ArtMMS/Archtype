#ifndef ARCHTYPE_RENDERER_DEBUG_DRAW_H
#define ARCHTYPE_RENDERER_DEBUG_DRAW_H

#include "archtype/core/defines.h"
#include "archtype/math/mat4.h"
#include "archtype/math/vec.h"
#include "archtype/renderer/camera3d.h"
#include "archtype/renderer/color.h"
#include "archtype/renderer/renderer.h"

AT_EXTERN_C_BEGIN

/*
 * Debug drawing: lines in the 3D world, to see what the code is doing
 * while making a game: rays, directions, colliders, trigger areas, the
 * reach of a light, what a camera sees, where things are. Not meant for
 * the game's own look: lines are 1 pixel wide, with no lighting.
 *
 * Like the other renderers, nothing is drawn right away: lines are
 * collected between begin and end, and at_debug_draw_end draws them all
 * (at most 2 draw calls).
 *
 *   at_debug_draw *debug = at_debug_draw_create(renderer, 0);
 *   ...
 *   at_renderer3d_begin(r3d, &camera);  ...  at_renderer3d_end(r3d);
 *
 *   at_debug_draw_begin(debug, &camera);
 *   at_debug_draw_grid(debug, at_vec3_zero(), 20.0f, 1.0f, at_color_rgba(1, 1, 1, 0.3f));
 *   at_debug_draw_axes(debug, model, 1.0f);
 *   at_debug_draw_sphere(debug, enemy_position, enemy_radius, at_color_rgb(1, 0, 0));
 *   at_debug_draw_end(debug);
 *
 * Drawn after the 3D renderer into the same screen or render target, lines
 * share its depth buffer: objects hide the lines behind them. Lines drawn
 * after at_debug_draw_set_on_top(debug, true) are seen through everything
 * instead (e.g. a selected object's outline). Lines don't hide each other
 * or anything drawn later.
 *
 * Colors are sRGB, like every color of the engine; their alpha blends the
 * lines (faint grids). The camera is copied at begin, and the aspect ratio
 * comes from where the lines are drawn, as in the 3D renderer.
 *
 * at_debug_draw_end binds its own pipeline and vertex buffer: bind yours
 * again after it.
 */

/* Opaque debug drawing handle. */
typedef struct at_debug_draw at_debug_draw;

/* Creates debug drawing for up to max_lines lines per frame, over every */
/* begin/end (0: 32768). More are left out, with a warning. NULL on      */
/* failure.                                                              */
AT_API at_debug_draw *at_debug_draw_create(at_renderer *renderer, uint32_t max_lines);

/* Destroys it. Passing NULL is allowed. Waits for the GPU. */
AT_API void at_debug_draw_destroy(at_debug_draw *debug);

/* Starts collecting lines seen through camera (copied). Only between */
/* at_renderer_begin_frame and end_frame. Lines start depth tested    */
/* (not on top).                                                      */
AT_API void at_debug_draw_begin(at_debug_draw *debug, const at_camera3d *camera);

/* Draws what was collected since begin. */
AT_API void at_debug_draw_end(at_debug_draw *debug);

/* Lines collected in the current frame so far, over every begin/end. */
AT_API uint32_t at_debug_draw_get_line_count(const at_debug_draw *debug);

/* ------------------------------------------------------------------------ */
/* Shapes: only between at_debug_draw_begin and at_debug_draw_end           */
/* ------------------------------------------------------------------------ */

/* Whether the next shapes are seen through everything (true) or hidden */
/* by what is in front of them (false, the default after begin).        */
AT_API void at_debug_draw_set_on_top(at_debug_draw *debug, bool on_top);

AT_API void at_debug_draw_line(at_debug_draw *debug, at_vec3 from, at_vec3 to, at_color color);

/* A line with an arrowhead at to (its size follows the length). */
AT_API void at_debug_draw_arrow(at_debug_draw *debug, at_vec3 from, at_vec3 to, at_color color);

/* Three short lines crossing at point, size wide: marks a position. */
AT_API void at_debug_draw_cross(at_debug_draw *debug, at_vec3 point, float size, at_color color);

/* A box aligned with the axes (e.g. a bounding box): its 12 edges. */
AT_API void at_debug_draw_box(at_debug_draw *debug, at_vec3 center, at_vec3 size, at_color color);

/* A turned, scaled box: the cube from -0.5 to 0.5 placed by transform, */
/* e.g. at_transform_to_mat4 of an object (its oriented bounds).        */
AT_API void at_debug_draw_box_transform(at_debug_draw *debug, at_mat4 transform,
                                        at_color color);

/* A circle around center, facing normal. */
AT_API void at_debug_draw_circle(at_debug_draw *debug, at_vec3 center, at_vec3 normal,
                                 float radius, at_color color);

/* A sphere as three circles, one around each axis. */
AT_API void at_debug_draw_sphere(at_debug_draw *debug, at_vec3 center, float radius,
                                 at_color color);

/* The X (red), Y (green) and Z (blue) axes of transform, as arrows size */
/* long from its origin: shows where an object is and how it is turned.  */
AT_API void at_debug_draw_axes(at_debug_draw *debug, at_mat4 transform, float size);

/* A square grid on the XZ plane (the floor), size wide around center,   */
/* with a line every spacing units. The lines through center along X and */
/* Z are drawn in red and blue.                                          */
AT_API void at_debug_draw_grid(at_debug_draw *debug, at_vec3 center, float size, float spacing,
                               at_color color);

/* What camera sees, as the edges of its view (a frustum), for a picture */
/* of aspect width / height. A far plane far away makes a long frustum:  */
/* max_distance (0: no limit) cuts it shorter.                           */
AT_API void at_debug_draw_frustum(at_debug_draw *debug, const at_camera3d *camera, float aspect,
                                  float max_distance, at_color color);

AT_EXTERN_C_END

#endif /* ARCHTYPE_RENDERER_DEBUG_DRAW_H */
