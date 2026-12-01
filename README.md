# M3PT

GPU path tracer with progressive accumulation, written in C++20 / Vulkan, following *Physically Based Rendering* (PBRT, 4th edition).

Built on top of [M3VK](https://github.com/BastienRuivo/M3VK) (Vulkan base: bindless resources, GPU-driven pipeline, asset importer).

## Assets

M3PT loads `.m3vkasset` / `.m3vkmaterial` files. They are produced by the standalone
[M3VK_AssetExporter](https://github.com/BastienRuivo/M3VK_AssetExporter) (assimp → BC-compressed textures + vertices).
The exporter is a separate tool: M3PT only knows the importer side of the format.

## Build

Requirements: CMake ≥ 3.16, a C++20 compiler, the Vulkan SDK (with `glslc`).
GLFW, GLM, stb, SPIRV-Reflect and Dear ImGui are fetched by CMake.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
```
