#ifndef SHADER_BINDINGS_INCLUDE
#define SHADER_BINDINGS_INCLUDE

// Shared between C++ and GLSL (GLSL defines GLSL before including this file).

#define GLOBAL_SET 0

// Bindless array of combined image samplers (every BindlessTexture lives here)
#define BINDING_TEXTURES 0

// Per-frame camera buffers, indexed with GlobalConstants::Cameras
#define BINDING_CAMERA_BUFFER (BINDING_TEXTURES + 1)

// Path tracer output: RGBA32F storage image where samples are accumulated
#define BINDING_ACCUMULATION_IMAGE (BINDING_CAMERA_BUFFER + 1)

// Per-frame / dynamic resources are reached through an index pushed in GlobalConstants:
// layout(set = GLOBAL_SET, binding = BINDING_CAMERA_BUFFER, std430) readonly buffer CameraDataBuffer
// {
//     CameraData data;
// } _Cameras[];
//
// New GPU data (scene geometry, BVH, materials...) should rather be reached through
// buffer device addresses (GL_EXT_buffer_reference) pushed in the constants:
// no descriptor to declare, just a 64 bit pointer.

#include "dTypes.h"

struct GlobalConstants
{
    dUint Cameras;          // index in _Cameras[] for the current frame
    dUint FrameIndex;       // monotonically increasing, use it to seed the RNG
    dUint AccumulatedCount; // number of samples already in the accumulation image
    dUint pad0;

    dUvec2 ScreenSize;
    dVec2 ScreenPixelSize;
};
#define COMMON_INDEXES_OFFSET 32

#ifndef GLSL
static_assert(sizeof(GlobalConstants) == COMMON_INDEXES_OFFSET, "Update COMMON_INDEXES_OFFSET");
#endif

#endif
