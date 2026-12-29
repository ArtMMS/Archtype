
# Archtype

<p align="center">
  <img src="assets/archtype_logo.svg" alt="Archtype Logo" width="320">
</p>

<p align="center">
  <img src="https://img.shields.io/badge/status-in%20development-red" alt="Status">
  <img src="https://img.shields.io/badge/version-0.1-lightblue" alt="Version">
  <a href="LICENSE">
    <img src="https://img.shields.io/badge/license-GPLv3-lightgrey" alt="License">
  </a>
  <img src="https://img.shields.io/badge/platform-Windows%2011-blue" alt="Windows 11">
  <img src="https://img.shields.io/badge/platform-Linux-green" alt="Linux">
</p>


Archtype is an independent project focused on exploring game engine development using C. The goal is to build a flexible and lightweight foundation for game creation.

The project is currently in its early stages of development.

## Build and Run

Third-party libraries (SDL3, SDL3_image, volk and cgltf) are downloaded and built automatically by CMake the first time you configure the project, so the first build takes a little longer. They are linked statically: the executables only need a Vulkan driver to run.

### Windows (MSYS2 UCRT64)

1. Install the [Vulkan SDK](https://vulkan.lunarg.com/). Its installer sets the `VULKAN_SDK` environment variable, which CMake uses to find it.
2. Install [MSYS2](https://www.msys2.org/) and, in the **UCRT64** terminal, install the compiler and tools:

   ```
   pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-lld
   ```

3. Configure, build and run an example:

   ```
   cmake -S . -B build -G Ninja
   cmake --build build
   ./build/bin/triangle_c.exe
   ```

#### Windows (MSVC)

From a **Developer PowerShell for Visual Studio** (with the Vulkan SDK installed):

```
cmake -S . -B build -G "Visual Studio 17 2022"
cmake --build build --config Debug
.\build\bin\Debug\triangle_c.exe
```

### Linux (Ubuntu / Debian)

1. Install the compiler, the tools, the Vulkan development files and the headers SDL3 needs to open windows (X11 and Wayland):

   ```
   sudo apt install build-essential cmake ninja-build pkg-config \
       libvulkan-dev vulkan-validationlayers glslc \
       libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxtst-dev libxfixes-dev \
       libwayland-dev libxkbcommon-dev wayland-protocols libdecor-0-dev
   ```

   You can also use the [Vulkan SDK](https://vulkan.lunarg.com/) from LunarG instead of the distribution's Vulkan packages. On other distributions, install the equivalent packages.

2. Configure, build and run an example:

   ```
   cmake -S . -B build -G Ninja
   cmake --build build
   ./build/bin/triangle_c
   ```

### Build types

Single-config generators (Ninja, Makefiles) build in **Debug** by default. For an optimized build:

```
cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-release
```

### Options

| Option | Default | Description |
|---|---|---|
| `ARCHTYPE_BUILD_EXAMPLES` | `ON` | Build the example programs. |
| `ARCHTYPE_BUILD_TESTS` | `ON` | Build the tests. |
| `BUILD_SHARED_LIBS` | `OFF` | Build Archtype as a shared library instead of a static one. |

Example: `cmake -S . -B build -G Ninja -DARCHTYPE_BUILD_TESTS=OFF`

### Tests

```
ctest --test-dir build
```

### Examples

Executables are placed in `build/bin/`, next to the compiled shaders (`shaders/`) and assets (`textures/`, `models/`, `skies/`).

| Example | What it shows |
|---|---|
| `hello_c` / `hello_cpp` | Using the engine from C and from C++ (prints the version). |
| `window_c` | Window and main loop, with delta time and FPS in the title. |
| `renderer_c` | Vulkan renderer clearing the screen with a changing color. |
| `triangle_c` | First triangle: shaders and graphics pipeline. |
| `quad_c` | Vertex and index buffers. |
| `paint_c` | Drawing a color-changing trail with the mouse. |
| `spin_c` | 3D quads with a uniform buffer (camera) and push constants (objects). |
| `texture_c` | Textures: a generated checkerboard and an image loaded from a file. |
| `camera2d_c` | 2D orthographic camera: drag with the left mouse button to move, mouse wheel to zoom toward the cursor. |
| `shapes2d_c` | 2D renderer shapes: rectangles, circles, triangles and lines, drawn in a few draw calls. |
| `sprites2d_c` | Textured sprites with rotation, origin, flipping and tint. Shows `c/texture/image.png` when it exists. |
| `layers2d_c` | Draw order with layers (z-order), depth sorting by Y, alpha and additive blending, and a HUD. |
| `atlas2d_c` | Sprite sheets, frame animations and a texture atlas packed at runtime. Packs `c/texture/image.png` when it exists. |
| `stress2d_c` | Batching stress test with up to 100k sprites: draw calls with an atlas versus one texture per image. |
| `text2d_c` | Text with the built-in bitmap font: scales, colors, alignment, measuring and a stats HUD. |
| `camera3d_c` | 3D perspective camera with a free fly camera (right mouse button to look, WASD to move) and the depth buffer, with a 2D HUD on top. |
| `meshes3d_c` | Primitive meshes (cube, plane, sphere) with debug views of their normals, texture coordinates and tangents (Tab or 1 to 4). |
| `scene3d_c` | A scene drawn with the engine's 3D renderer, with no shaders of its own; Tab adds a crowd of 2500 cubes to watch the draw calls. |
| `materials3d_c` | Materials: highlights, textures, emission, unlit, double-sided, alpha cutoff and transparency; M turns the floor's mipmaps on and off. |
| `lights3d_c` | Directional, point and spot lights (Blinn-Phong) on a night scene; keys 1 to 4 switch each kind of light on and off. |
| `models3d_c` | 3D models: an OBJ with its MTL materials (`models/crate.obj`) and a glTF (`models/totem.gltf`), switched with M, or any `.obj`, `.gltf` or `.glb` file passed on the command line, with the camera fitted to it; F shows its wireframe. |
| `normalmaps3d_c` | Normal maps made by code (bricks, tiles, hammered metal) on flat faces, under a moving light; N turns them on and off, - and = change their strength. |
| `skybox3d_c` | Skies: a clear day and a sunset (gradients with a sun), a starry night made of six face textures generated by code, and your own skybox images from `c/skybox3d/sky/` (keys 0 to 4). |
| `shadows3d_c` | Shadows from the sun (shadow mapping with soft edges) as it moves across the sky; F turns them on and off, 1 to 3 change their softness, - and = their distance. |
| `hud3d_c` | 2D over 3D: a HUD on top of a 3D scene, and names, health bars, arrows at the edges of the screen and aim brackets that follow the 3D objects; Space hits the target under the crosshair. |
| `sprites3d_c` | Sprites and billboards in 3D: a forest of pixel-art trees that face the camera (B: upright or flat to the screen), a campfire with fire and smoke particles, spinning coins from a sprite sheet, and flat sprites placed in the world. |
| `rendertarget3d_c` | Render to texture: a security camera shown on a TV in the world (with a 2D "REC" drawn into it), a minimap seen from above and a rear-view mirror in the HUD; keys 1 to 3 turn each one on and off. |
| `postfx3d_c` | Render passes and post-processing: the scene drawn into a render target, then onto the screen through color effects (keys 0 to 5: cinematic, noir, retro, dream, night vision; Space fades to black), with the HUD in its own pass listing the passes of each frame. |
| `debug3d_c` | Debug drawing: a grid, axes, bounding boxes and spheres, velocity arrows, a second camera's frustum and a ray from the crosshair, as lines over a 3D scene; T draws them on top of everything, M switches the wireframe (over the meshes or edges only), H the engine's stats panel (frame times graph, draw calls, passes); F9 simulates a lost GPU. |


## Technologies

### Language and API

- **C99** | The engine is written in strict C99 (`-std=c99`). Its public headers are wrapped in `extern "C"`, so games can be written in **C** or **C++**. **Lua** support is planned through bindings.
- **Vulkan 1.3** | Graphics API. The renderer uses Vulkan 1.3 features: **dynamic rendering** (no render pass or framebuffer objects) and **synchronization2** (simpler barriers and queue submits).

### Build

| Technology | Description |
|---|---|
| **CMake** (3.20+) | Build system. Third-party libraries are downloaded automatically with `FetchContent`. |
| **Ninja** | Recommended build generator. |
| **GCC / MinGW-w64** | Compiler on Windows (MSYS2 UCRT64) and Linux. MSVC is also supported. |
| **LLD** | Linker used with MinGW when available, since GNU `ld` can crash when linking the Vulkan code. |

### Libraries

| Library | Used for | License |
|---|---|---|
| [**Vulkan SDK**](https://vulkan.lunarg.com/) | Vulkan headers, validation layers (debugging) and the `glslc` shader compiler. | Apache 2.0 |
| [**SDL3**](https://www.libsdl.org/) | Window creation, input events, time, the executable's folder, Vulkan loading and surface creation. Built as a static library. | zlib |
| [**SDL3_image**](https://github.com/libsdl-org/SDL_image) | Loading images (PNG, JPG, BMP, TGA, GIF, QOI...) for textures, with its built-in decoders (no libpng or libjpeg). Built as a static library. | zlib |
| [**volk**](https://github.com/zeux/volk) | Loads Vulkan at runtime, so there is no Vulkan library to link against. Device functions are loaded straight from the driver for faster calls. | MIT |
| [**cgltf**](https://github.com/jkuhlmann/cgltf) | Reads glTF 2.0 models (`.gltf` and `.glb`). A single header, compiled into the engine. | MIT |

### GPU memory allocator

GPU memory is managed by Archtype's own allocator, written in C99 (`src/renderer/vulkan/vk_allocator.c`), with no third-party code:

- Vulkan limits how many memory allocations can exist at once, so memory is allocated in large blocks and each buffer or image gets a piece of one.
- Buffers and images use separate blocks for each memory type.
- Free space is tracked as a list of ranges: allocating takes the first one that fits, and freeing merges the range with its neighbors.
- Resources bigger than half a block get memory of their own.
- CPU-visible memory is mapped once and stays mapped.

### Shaders

Shaders are written in **GLSL** and compiled to **SPIR-V** at build time with **glslc** (included in the Vulkan SDK). The examples' compiled `.spv` files are placed next to the executables and loaded at runtime. The engine's own shaders (such as the 2D and 3D renderers' and the sky's) are compiled into the library as C arrays, so games don't need to ship them.


## 📋 License

Archtype is licensed under the GNU General Public License v3.0 (GPL-3.0).

See the [LICENSE](LICENSE) file for details.
