/*******************************************************************************
* MIT License
*
* Copyright (c) 2026 Curtis McCoy
*
* Permission is hereby granted, free of charge, to any person obtaining a copy
* of this software and associated documentation files (the "Software"), to deal
* in the Software without restriction, including without limitation the rights
* to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
* copies of the Software, and to permit persons to whom the Software is
* furnished to do so, subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included in all
* copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
* AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
* OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
* SOFTWARE.
*/

#ifndef WASP_VERTEX_H_
#define WASP_VERTEX_H_

// Describes different vertex structures and their descriptors

#include "vec.h"
#include "mat.h"

////////////////////////////////////////////////////////////////////////////////
// Vertex descriptors
////////////////////////////////////////////////////////////////////////////////

#define WASP_MAX_VERTEX_TEXCOORDS 4
#define WASP_MAX_VERTEX_COLORS    2
#define WASP_MAX_VERTEX_SKIN_SETS 2

typedef enum vertex_format_t {
  VF_POS_ONLY,      // vertex_base_t
  VF_COLOR,         // vertex_color_t
  VF_UV,            // vertex_uv_t
  VF_UV_NORM,       // vertex_uv_norm_t
  VF_UV_NORM_COLOR, // vertex_uv_norm_color_t
  VF_SPRITES,       // vertex_sprites_t
  VF_SUPPORTED_MAX,

  VF_UNUSED = 0,

  // Primary supported glTF2.0 formats
  VF_FLOAT_1,
  VF_FLOAT_2,
  VF_FLOAT_3,
  VF_FLOAT_4,
  VF_U8_1,
  VF_U8_2,
  VF_U8_3,
  VF_U8_4,
  VF_U8_1_NORM,
  VF_U8_2_NORM,
  VF_U8_3_NORM,
  VF_U8_4_NORM,
  VF_U16_1,
  VF_U16_2,
  VF_U16_3,
  VF_U16_4,
  VF_U16_1_NORM,
  VF_U16_2_NORM,
  VF_U16_3_NORM,
  VF_U16_4_NORM,

  // Additional GL supported formats
  VF_U32_1,
  VF_U32_2,
  VF_U32_3,
  VF_U32_4,
  VF_I8_1,
  VF_I8_2,
  VF_I8_3,
  VF_I8_4,
  VF_I8_1_NORM,
  VF_I8_2_NORM,
  VF_I8_3_NORM,
  VF_I8_4_NORM,
  VF_I16_1,
  VF_I16_2,
  VF_I16_3,
  VF_I16_4,
  VF_I16_1_NORM,
  VF_I16_2_NORM,
  VF_I16_3_NORM,
  VF_I16_4_NORM,
  VF_I32_1,
  VF_I32_2,
  VF_I32_3,
  VF_I32_4,

  VF_COUNT
} vertex_format_t;

typedef enum vertex_semantic_t {
  VS_POSITION,
  VS_NORMAL,
  VS_TANGENT,
  VS_TEXCOORD_0,
  VS_TEXCOORD_1,
  VS_TEXCOORD_2,
  VS_TEXCOORD_3,
  VS_COLOR_0,
  VS_COLOR_1,
  VS_JOINT_0,
  VS_JOINT_1,
  VS_WEIGHTS_0,
  VS_WEIGHTS_1,
  VS_COUNT
} vertex_semantic_t;

typedef struct vertex_attribute_t {
  ushort  format;
  ushort  stride;
  index_t offset;
} vertex_attribute_t;

typedef struct vertex_descriptor_t {
  union {
    vertex_attribute_t attributes[VS_COUNT];
    struct {
      vertex_attribute_t position;
      vertex_attribute_t normal;
      vertex_attribute_t tangent;
      vertex_attribute_t texcoord[WASP_MAX_VERTEX_TEXCOORDS];
      vertex_attribute_t color[WASP_MAX_VERTEX_COLORS];
      vertex_attribute_t joint[WASP_MAX_VERTEX_SKIN_SETS];
      vertex_attribute_t weights[WASP_MAX_VERTEX_SKIN_SETS];
    };
  };
} vertex_descriptor_t;

typedef struct vertex_base_t {
  vec3  pos;
} vertex_base_t;

static const vertex_descriptor_t VD_POS_ONLY = {
  .position = { .format = VF_FLOAT_3, .stride = sizeof(vertex_base_t) }
};

typedef struct vertex_color_t {
  vec3  pos;
  vec3  color;
} vertex_color_t;

static const vertex_descriptor_t VD_COLOR = {
  .position = { .format = VF_FLOAT_3, .stride = sizeof(vertex_color_t) },
  .color[0] = {
    .format = VF_FLOAT_3,
    .offset = offsetof(vertex_color_t, color),
    .stride = sizeof(vertex_color_t)
  },
};

typedef struct vertex_uv_t {
  vec3  pos;
  vec2  uv;
} vertex_uv_t;

static const vertex_descriptor_t VD_UV = {
  .position = {.format = VF_FLOAT_3, .stride = sizeof(vertex_uv_t) },
  .texcoord[0] = {
    .format = VF_FLOAT_2,
    .offset = offsetof(vertex_uv_t, uv),
    .stride = sizeof(vertex_uv_t)
  },
};

typedef struct vertex_uv_norm_t {
  vec3  pos;
  vec2  uv;
  vec3  norm;
  vec4  tangent;
} vertex_uv_norm_t;

static const vertex_descriptor_t VD_UV_NORM = {
  .position = { .format = VF_FLOAT_3, .stride = sizeof(vertex_uv_norm_t) },
  .texcoord[0] = {
    .format = VF_FLOAT_2,
    .offset = offsetof(vertex_uv_norm_t, uv),
    .stride = sizeof(vertex_uv_norm_t)
  },
  .normal = {
    .format = VF_FLOAT_3,
    .offset = offsetof(vertex_uv_norm_t, norm),
    .stride = sizeof(vertex_uv_norm_t)
  },
  .tangent = {
    .format = VF_FLOAT_4,
    .offset = offsetof(vertex_uv_norm_t, tangent),
    .stride = sizeof(vertex_uv_norm_t) 
  },
};

typedef struct vertex_uv_norm_color_t {
  vec3  pos;
  vec2  uv;
  vec3  norm;
  vec4  tangent;
  vec3  color;
} vertex_uv_norm_color_t;

static const vertex_descriptor_t VD_UV_NORM_COLOR = {
  .position = { .format = VF_FLOAT_3, .stride = sizeof(vertex_uv_norm_color_t) },
  .texcoord[0] = {
    .format = VF_FLOAT_2,
    .offset = offsetof(vertex_uv_norm_color_t, uv),
    .stride = sizeof(vertex_uv_norm_color_t)
  },
  .normal = {
    .format = VF_FLOAT_3,
    .offset = offsetof(vertex_uv_norm_color_t, norm),
    .stride = sizeof(vertex_uv_norm_color_t)
  },
  .tangent = {
    .format = VF_FLOAT_4,
    .offset = offsetof(vertex_uv_norm_color_t, tangent),
    .stride = sizeof(vertex_uv_norm_color_t)
  },
  .color[0] = {
    .format = VF_FLOAT_3,
    .offset = offsetof(vertex_uv_norm_color_t, color),
    .stride = sizeof(vertex_uv_norm_color_t)
  },
};

typedef struct vertex_sprites_t {
  vec2  pos;
  vec2  uv;
  vec3  norm;
  vec3b color;
} vertex_sprites_t;

static const vertex_descriptor_t VD_SPRITES = {
  .position = { .format = VF_FLOAT_2, .stride = sizeof(vertex_sprites_t) },
  .texcoord[0] = {
    .format = VF_FLOAT_2,
    .offset = offsetof(vertex_sprites_t, uv),
    .stride = sizeof(vertex_sprites_t)
  },
  .normal = {
    .format = VF_FLOAT_3,
    .offset = offsetof(vertex_sprites_t, norm),
    .stride = sizeof(vertex_sprites_t)
  },
  .color[0] = {
    .format = VF_U8_3,
    .offset = offsetof(vertex_sprites_t, color),
    .stride = sizeof(vertex_sprites_t)
  },
};

void    vertex_bind(vertex_format_t);
index_t vertex_size(vertex_format_t);
void    vertex_bind_as(vertex_format_t actual, vertex_format_t as);

void    vertex_bind_desc(vertex_descriptor_t);

#endif
