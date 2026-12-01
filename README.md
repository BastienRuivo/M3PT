# M3PT

GPU path tracer with progressive accumulation, written in C++20 / Vulkan, following *Physically Based Rendering* (PBRT, 4th edition).

Built on top of [M3VK](https://github.com/BastienRuivo/M3VK) (Vulkan base: bindless resources, shader objects, ImGui).

## Current state

Empty frame: an RGBA32F accumulation image is cleared, blitted to the swapchain, then ImGui is drawn.
The path tracing compute pass goes in `Pipeline::Execute` (see the `TODO`).

## Vulkan requirements

- Vulkan 1.3 device (target: RTX 3080 Ti)
- Enabled features: buffer device address, scalar block layout, descriptor indexing (bindless),
  timeline semaphores, `shaderInt64`, dynamic rendering, synchronization2, maintenance4,
  `VK_EXT_shader_object`, `VK_EXT_extended_dynamic_state3`
- Optional: `VK_KHR_acceleration_structure` + `VK_KHR_ray_query`, enabled automatically when supported
  (`ApplicationInfo::SupportsRayQuery()`)

## Build

Requirements: CMake ≥ 3.16, a C++20 compiler, the Vulkan SDK (with `glslc`).
GLFW, GLM, stb, SPIRV-Reflect and Dear ImGui are fetched by CMake.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
```
