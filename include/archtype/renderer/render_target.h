#ifndef ARCHTYPE_RENDERER_RENDER_TARGET_H
#define ARCHTYPE_RENDERER_RENDER_TARGET_H

#include "archtype/core/defines.h"
#include "archtype/renderer/renderer.h"
#include "archtype/renderer/texture.h"

AT_EXTERN_C_BEGIN

/*
 * Render targets ("render to texture"): images that the renderer draws into
 * instead of the screen, which then become ordinary textures. Uses: a
 * security camera on a monitor in the world, a minimap, a rear-view mirror,
 * a portrait of a character in a menu, a 3D scene shown inside a UI panel.
 *
 * Usage, every frame:
 *
 *   at_render_target *monitor = at_render_target_create(renderer, 320, 180, NULL);
 *   ...
 *   if (at_renderer_begin_frame(renderer)) {
 *       at_renderer_begin_target(renderer, monitor);   (draws go to the target)
 *       at_renderer3d_begin(r3d, &security_camera);
 *       ...
 *       at_renderer3d_end(r3d);
 *       at_renderer_end_target(renderer);              (back to the screen)
 *
 *       at_renderer3d_begin(r3d, &camera);
 *       at_material screen = at_material_make();
 *       screen.base_texture = at_render_target_get_texture(monitor);
 *       screen.unlit        = true;
 *       at_renderer3d_draw_mesh_ex(r3d, tv_screen, model, &screen);
 *       at_renderer3d_end(r3d);
 *       at_renderer_end_frame(renderer);
 *   }
 *
 * Everything that draws to the screen draws to a target too: the 2D and 3D
 * renderers and your own pipelines. A target has a color image (the same
 * format as the screen) and a depth buffer of its own. While one is begun,
 * at_renderer_get_size gives its size, so cameras use its aspect ratio.
 *
 * Rules:
 *   - Targets are begun and ended between at_renderer_begin_frame and
 *     at_renderer_end_frame, one at a time (not inside each other). Each
 *     begin clears the target to its clear color.
 *   - Never draw a target's texture while drawing into that same target:
 *     an image can't be read and written at once. E.g. leave the monitor
 *     out of the scene the security camera sees.
 *   - The texture can be drawn anywhere after at_renderer_end_target in the
 *     same frame, and keeps its last picture in the frames that don't draw
 *     into it again. Before the first time it is drawn into, it holds the
 *     clear color.
 *   - Targets have no mipmaps: seen much smaller than their size, they
 *     shimmer like any texture without them.
 */

/* Opaque render target handle. */
typedef struct at_render_target at_render_target;

/* Creates a target of width x height pixels. options sets how its texture */
/* is sampled (filter and wrap; color_space and mipmaps are ignored); NULL */
/* gives smooth filtering and clamped edges. Returns NULL on failure.      */
AT_API at_render_target *at_render_target_create(at_renderer *renderer, uint32_t width,
                                                 uint32_t height,
                                                 const at_texture_options *options);

/* Destroys the target and its texture. Passing NULL is allowed. Waits for */
/* the GPU. Not while the target is begun.                                 */
AT_API void at_render_target_destroy(at_renderer *renderer, at_render_target *target);

/* Changes the target's size (e.g. to follow the window), keeping the same */
/* texture handle. Its picture is lost (it holds the clear color). Waits   */
/* for the GPU, so avoid calling it every frame. Returns false on failure, */
/* leaving the target unusable (destroy it).                               */
AT_API bool at_render_target_resize(at_renderer *renderer, at_render_target *target,
                                    uint32_t width, uint32_t height);

/* The texture holding what was drawn: use it for sprites, materials and   */
/* billboards. Owned by the target: don't destroy it.                      */
AT_API at_texture *at_render_target_get_texture(const at_render_target *target);

AT_API void at_render_target_get_size(const at_render_target *target, uint32_t *width,
                                      uint32_t *height);

/* The color each at_renderer_begin_target clears the target to. sRGB, from */
/* 0 to 1, like at_renderer_set_clear_color. The default is opaque black.   */
AT_API void at_render_target_set_clear_color(at_render_target *target, float r, float g, float b,
                                             float a);

/* Starts drawing into target (clearing it) until at_renderer_end_target. */
/* Returns false (and draws keep going where they went) on misuse: outside */
/* a frame, or with another target begun.                                  */
AT_API bool at_renderer_begin_target(at_renderer *renderer, at_render_target *target);

/* Finishes drawing into the current target, makes its texture ready to be */
/* drawn, and sends the next draws back to the screen.                     */
AT_API void at_renderer_end_target(at_renderer *renderer);

AT_EXTERN_C_END

#endif /* ARCHTYPE_RENDERER_RENDER_TARGET_H */
