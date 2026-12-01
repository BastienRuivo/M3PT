#ifndef GLOBAL_INCLUDE
#define GLOBAL_INCLUDE

#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_debug_printf : enable

#define UINT32_MAX 0xffffffff

#define GLSL 1
#include "../../common/ShaderBindings.h"
#include "../../common/Camera.h"

#endif
