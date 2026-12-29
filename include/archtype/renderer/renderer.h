#ifndef ARCHTYPE_RENDERER_RENDERER_H
#define ARCHTYPE_RENDERER_RENDERER_H

#include "archtype/core/defines.h"
#include "archtype/platform/window.h"

AT_EXTERN_C_BEGIN

/* Opaque handles. */
typedef struct at_renderer at_renderer;
typedef struct at_pipeline at_pipeline;
typedef struct at_buffer   at_buffer;
typedef struct at_texture  at_texture;

typedef struct at_renderer_desc {
    at_window  *window;            /* Window the renderer draws into (required)     */
    const char *app_name;          /* NULL uses "Archtype Application"             */
    bool        enable_validation; /* Vulkan validation layers (for debugging)     */
    bool        vsync;             /* Sync with the monitor refresh (no tearing)   */
} at_renderer_desc;

/* Creates the renderer. Returns NULL on failure. */
AT_API at_renderer *at_renderer_create(const at_renderer_desc *desc);

/* Destroys the renderer. Passing NULL is allowed.                         */
/* Destroy every buffer, texture, pipeline and shader created with it      */
/* before this.                                                            */
AT_API void at_renderer_destroy(at_renderer *renderer);

/* Gets the size in pixels of what is being drawn into: the window (as of */
/* the last frame begun), or the render target begun with                 */
/* at_renderer_begin_target (see render_target.h). Useful for aspect      */
/* ratios.                                                                */
AT_API void at_renderer_get_size(const at_renderer *renderer, uint32_t *width, uint32_t *height);

/* True if the GPU can draw wireframe (at_pipeline_desc.wireframe and the */
/* 3D renderer's wireframe modes). Every desktop GPU can.                 */
AT_API bool at_renderer_supports_wireframe(const at_renderer *renderer);

/* Sets the color the screen is cleared to at the start of each frame.   */
/* Components go from 0 to 1 and are sRGB, like a color picker value.    */
/* The default is black.                                                 */
AT_API void at_renderer_set_clear_color(at_renderer *renderer,
                                        float r, float g, float b, float a);

/* True once the GPU was lost: the graphics driver stopped responding or   */
/* was reset, or the GPU was removed (Vulkan's VK_ERROR_DEVICE_LOST). It    */
/* is logged, at_renderer_begin_frame returns false from then on, and the   */
/* window is asked to close (at_window_should_close becomes true), so the   */
/* game loop ends. Check it after the loop to save the game or tell the     */
/* player why it closed. Resources can still be destroyed as usual; a new   */
/* renderer (with new resources) can be created afterwards to go on.        */
AT_API bool at_renderer_is_device_lost(const at_renderer *renderer);

/* For testing: acts as if the GPU had just been lost, to see what the game */
/* does then (the GPU itself keeps working).                                */
AT_API void at_renderer_debug_simulate_device_lost(at_renderer *renderer);

/* Starts a frame. The screen is cleared to the clear color before the   */
/* first draw (or at end_frame, if nothing was drawn).                    */
/* Returns false when the frame must be skipped (a minimized window, the  */
/* window being resized, a lost GPU): in that case, do not draw and do    */
/* not call at_renderer_end_frame.                                        */
AT_API bool at_renderer_begin_frame(at_renderer *renderer);

/* Finishes the frame and shows it on the window. */
AT_API void at_renderer_end_frame(at_renderer *renderer);

/* ------------------------------------------------------------------------ */
/* Draw commands: only valid between begin_frame and end_frame              */
/* ------------------------------------------------------------------------ */

/* Selects the pipeline used by the next draws. */
AT_API void at_renderer_bind_pipeline(at_renderer *renderer, at_pipeline *pipeline);

/* Selects the vertex buffer read by the next draws. */
AT_API void at_renderer_bind_vertex_buffer(at_renderer *renderer, at_buffer *buffer);

/* Selects the index buffer used by at_renderer_draw_indexed. */
AT_API void at_renderer_bind_index_buffer(at_renderer *renderer, at_buffer *buffer);

/* Connects a uniform buffer to "layout(set = 0, binding = N)" in the  */
/* shaders. The binding must be declared in the pipeline description.  */
AT_API void at_renderer_bind_uniform_buffer(at_renderer *renderer, uint32_t binding,
                                            at_buffer *buffer);

/* Same, for "layout(set = S, binding = N)". */
AT_API void at_renderer_bind_uniform_buffer_in_set(at_renderer *renderer, uint32_t set,
                                                   uint32_t binding, at_buffer *buffer);

/* Connects a texture to "layout(set = 0, binding = N) uniform sampler2D" */
/* in the shaders. The binding must be declared in the pipeline.         */
AT_API void at_renderer_bind_texture(at_renderer *renderer, uint32_t binding,
                                     at_texture *texture);

/* Same, for "layout(set = S, binding = N) uniform sampler2D". */
AT_API void at_renderer_bind_texture_in_set(at_renderer *renderer, uint32_t set,
                                            uint32_t binding, at_texture *texture);

/* Bound resources stay bound for the rest of the frame, also across   */
/* pipelines. Changing one only rebuilds its set, at the next draw;    */
/* binding the same resource again in the same place costs nothing.    */

/* Sends a small block of data (up to the pipeline's push_constant_size) */
/* straight to the shaders' push_constant block. Fast: meant to change   */
/* on every draw, e.g. the model matrix of each object.                  */
AT_API void at_renderer_push_constants(at_renderer *renderer, const void *data, uint32_t size);

/* Draws vertex_count vertices, in order, with the bound pipeline. */
AT_API void at_renderer_draw(at_renderer *renderer, uint32_t vertex_count);

/* Draws index_count vertices, picked by the bound index buffer. */
AT_API void at_renderer_draw_indexed(at_renderer *renderer, uint32_t index_count);

AT_EXTERN_C_END

#endif /* ARCHTYPE_RENDERER_RENDERER_H */
