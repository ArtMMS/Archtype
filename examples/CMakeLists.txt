# C++ is only used here, to check that the engine's C headers work from C++
enable_language(CXX)

# C example
add_executable(hello_c c/hello/main.c)
target_link_libraries(hello_c PRIVATE Archtype::archtype)

# C++ example (uses the same C headers through extern "C")
add_executable(hello_cpp cpp/hello/main.cpp)
target_link_libraries(hello_cpp PRIVATE Archtype::archtype)

# Window and main loop example
add_executable(window_c c/window/main.c)
target_link_libraries(window_c PRIVATE Archtype::archtype)

# Renderer example (Vulkan instance and validation layers)
add_executable(renderer_c c/renderer/main.c)
target_link_libraries(renderer_c PRIVATE Archtype::archtype)

# First triangle (shaders and graphics pipeline)
add_executable(triangle_c c/triangle/main.c)
target_link_libraries(triangle_c PRIVATE Archtype::archtype)
archtype_add_shaders(triangle_c
    c/triangle/triangle.vert
    c/triangle/triangle.frag
)

# Quad drawn from vertex and index buffers
add_executable(quad_c c/quad/main.c)
target_link_libraries(quad_c PRIVATE Archtype::archtype)
archtype_add_shaders(quad_c
    c/quad/quad.vert
    c/quad/quad.frag
)

# Paint: draw a color-changing trail with the mouse
add_executable(paint_c c/paint/main.c)
target_link_libraries(paint_c PRIVATE Archtype::archtype)
archtype_add_shaders(paint_c
    c/paint/brush.vert
    c/paint/brush.frag
)

# Spinning quads in 3D: uniform buffer (camera) and push constants (per object)
add_executable(spin_c c/spin/main.c)
target_link_libraries(spin_c PRIVATE Archtype::archtype)
archtype_add_shaders(spin_c
    c/spin/spin.vert
    c/spin/spin.frag
)

# Textures: a generated checkerboard and an image loaded from a file.
# Put any PNG/JPG at c/texture/image.png and run CMake again to use it.
add_executable(texture_c c/texture/main.c)
target_link_libraries(texture_c PRIVATE Archtype::archtype)
archtype_add_shaders(texture_c
    c/texture/texture.vert
    c/texture/texture.frag
)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/c/texture/image.png")
    archtype_add_assets(texture_c textures c/texture/image.png)
endif()

# 2D camera: orthographic projection, drag to move, mouse wheel to zoom
add_executable(camera2d_c c/camera2d/main.c)
target_link_libraries(camera2d_c PRIVATE Archtype::archtype)
archtype_add_shaders(camera2d_c
    c/camera2d/camera2d.vert
    c/camera2d/camera2d.frag
)

# 2D renderer: rectangles, circles, triangles and lines in a few draw calls.
# Uses the engine's built-in shaders, so there are no shaders to compile here.
add_executable(shapes2d_c c/shapes2d/main.c)
target_link_libraries(shapes2d_c PRIVATE Archtype::archtype)

# 2D sprites: textures with rotation, origin, flipping and tint.
# Also shows c/texture/image.png in the middle, when it exists.
add_executable(sprites2d_c c/sprites2d/main.c)
target_link_libraries(sprites2d_c PRIVATE Archtype::archtype)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/c/texture/image.png")
    archtype_add_assets(sprites2d_c textures c/texture/image.png)
endif()

# 2D layers: draw order with layers (z-order), depth by Y, blend modes and a HUD
add_executable(layers2d_c c/layers2d/main.c)
target_link_libraries(layers2d_c PRIVATE Archtype::archtype)

# Sprite sheets, animations and a texture atlas built at runtime.
# Also packs c/texture/image.png into the atlas, when it exists and fits.
add_executable(atlas2d_c c/atlas2d/main.c)
target_link_libraries(atlas2d_c PRIVATE Archtype::archtype)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/c/texture/image.png")
    archtype_add_assets(atlas2d_c textures c/texture/image.png)
endif()

# Batching stress test: thousands of sprites, draw calls with an atlas
# versus one texture per image
add_executable(stress2d_c c/stress2d/main.c)
target_link_libraries(stress2d_c PRIVATE Archtype::archtype)

# 2D text with the built-in bitmap font: scales, colors, alignment, measuring
add_executable(text2d_c c/text2d/main.c)
target_link_libraries(text2d_c PRIVATE Archtype::archtype)

# 3D camera: perspective projection, free fly camera (debug) and the depth
# buffer, with a HUD drawn on top by the 2D renderer
add_executable(camera3d_c c/camera3d/main.c)
target_link_libraries(camera3d_c PRIVATE Archtype::archtype)
archtype_add_shaders(camera3d_c
    c/camera3d/camera3d.vert
    c/camera3d/camera3d.frag
)

# 3D meshes: the engine's primitive meshes (cube, plane, sphere), with debug
# views of their normals, texture coordinates and tangents
add_executable(meshes3d_c c/meshes3d/main.c)
target_link_libraries(meshes3d_c PRIVATE Archtype::archtype)
archtype_add_shaders(meshes3d_c
    c/meshes3d/meshes3d.vert
    c/meshes3d/meshes3d.frag
)

# 3D renderer: a scene drawn with the engine's built-in 3D shaders, so there
# are no shaders to compile here. Tab adds a crowd of cubes (draw calls).
add_executable(scene3d_c c/scene3d/main.c)
target_link_libraries(scene3d_c PRIVATE Archtype::archtype)

# 3D materials: colors, textures, highlights, emission, unlit, double-sided,
# alpha cutoff and transparency, and a floor with and without mipmaps
add_executable(materials3d_c c/materials3d/main.c)
target_link_libraries(materials3d_c PRIVATE Archtype::archtype)

# 3D lights: directional, point and spot lights (Blinn-Phong) on a night
# scene, each kind switched on and off with a key
add_executable(lights3d_c c/lights3d/main.c)
target_link_libraries(lights3d_c PRIVATE Archtype::archtype)

# 3D models: loads OBJ (with MTL materials) and glTF files (models/crate.obj
# and models/totem.gltf, or any file passed on the command line) and fits the
# camera to them
add_executable(models3d_c c/models3d/main.c)
target_link_libraries(models3d_c PRIVATE Archtype::archtype)
archtype_add_assets(models3d_c models
    c/models3d/crate.obj
    c/models3d/crate.mtl
    c/models3d/totem.gltf
)

# 3D normal maps: bricks, tiles and hammered metal made by code, on flat
# faces, lit by a moving light; N turns the normal maps on and off
add_executable(normalmaps3d_c c/normalmaps3d/main.c)
target_link_libraries(normalmaps3d_c PRIVATE Archtype::archtype)

# 3D sky: gradient skies (day, sunset) and a starry night made of six face
# textures generated by code. Put right.png, left.png, top.png, bottom.png,
# front.png and back.png in c/skybox3d/sky/ and run CMake again to also see
# your own skybox (key 4).
add_executable(skybox3d_c c/skybox3d/main.c)
target_link_libraries(skybox3d_c PRIVATE Archtype::archtype)

set(SKYBOX3D_IMAGES "")
foreach(face IN ITEMS right left top bottom front back)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/c/skybox3d/sky/${face}.png")
        list(APPEND SKYBOX3D_IMAGES c/skybox3d/sky/${face}.png)
    endif()
endforeach()
list(LENGTH SKYBOX3D_IMAGES SKYBOX3D_IMAGE_COUNT)
if(SKYBOX3D_IMAGE_COUNT EQUAL 6)
    archtype_add_assets(skybox3d_c skies ${SKYBOX3D_IMAGES})
    target_compile_definitions(skybox3d_c PRIVATE HAS_SKY_IMAGES)
endif()

# 3D shadows: the sun moves across the sky and everything casts shadows
# (shadow mapping with soft edges); F turns them on and off
add_executable(shadows3d_c c/shadows3d/main.c)
target_link_libraries(shadows3d_c PRIVATE Archtype::archtype)

# 2D over 3D: a HUD on top of a 3D scene, and names, health bars, off-screen
# arrows and aim brackets attached to 3D objects
add_executable(hud3d_c c/hud3d/main.c)
target_link_libraries(hud3d_c PRIVATE Archtype::archtype)

# Sprites and billboards in 3D: pixel-art trees facing the camera, fire and
# smoke particles, sprite sheet coins and flat sprites placed in the world
add_executable(sprites3d_c c/sprites3d/main.c)
target_link_libraries(sprites3d_c PRIVATE Archtype::archtype)

# Render to texture: a security camera shown on a TV in the world, a minimap
# and a rear-view mirror, each drawn into a render target every frame
add_executable(rendertarget3d_c c/rendertarget3d/main.c)
target_link_libraries(rendertarget3d_c PRIVATE Archtype::archtype)

# Render passes and post-processing: the scene into a render target, drawn
# onto the screen through color effects, with the HUD in a pass on top
add_executable(postfx3d_c c/postfx3d/main.c)
target_link_libraries(postfx3d_c PRIVATE Archtype::archtype)

# Debug drawing: grid, axes, bounds, velocity arrows, a camera's frustum and
# a ray from the crosshair, as lines over a 3D scene
add_executable(debug3d_c c/debug3d/main.c)
target_link_libraries(debug3d_c PRIVATE Archtype::archtype)
