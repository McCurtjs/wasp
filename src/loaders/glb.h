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

#ifndef WASP_LOADER_GLB_H_
#define WASP_LOADER_GLB_H_

#include "file.h"
#include "array.h"
#include "model.h"
#include "vertex.h"

#include "data_tree.h"
#include "view_byte.h"
#include "view_slice.h"
#include "view_double.h"

// GLB header code containing "glTF"
#define GLB_HEADER_MAGIC 0x46546C67

// Supported GLB version
#define GLB_HEADER_VERSION 2

// Chunk types
#define GLB_CHUNK_TYPE_JSON 0x4E4F534A
#define GLB_CHUNK_TYPE_BIN  0x004E4942

typedef enum glb_type_t {
  GLB_INVALID, GLB_SCALAR,
  GLB_VEC2, GLB_VEC3, GLB_VEC4,
  GLB_MAT2, GLB_MAT3, GLB_MAT4
} glb_type_t;

typedef enum glb_usage_t {
  GLB_UNUSED, GLB_VBO, GLB_EBO
} glb_usage_t;

typedef struct glb_buffer_view_t {
  index_t       buffer;
  index_t       byte_length;
  index_t       byte_offset;
  index_t       byte_stride;
  index_t       target;

  glb_usage_t   usage;
  index_t       byte_offset_gl;
} glb_buffer_view_t;

typedef struct glb_accessor_t {
  // required
  index_t       component_type;
  index_t       count;
  glb_type_t    type;

  // optional
  index_t       buffer_view_index;
  index_t       byte_offset;
  view_double_t max;
  view_double_t min;
  DataView      sparse;
  bool          is_normalized;

  // derived
  index_t       component_count;
  index_t       component_size;
  index_t       element_size;
  index_t       byte_stride;
  index_t       byte_length;
  bool          is_sparse;

  // metadata
  bool          is_referenced;
} glb_accessor_t;

typedef struct material_t {
  slice_t name;
} material_t;

// 'attributes' match the layout of vertex_descriptor_t in vertex.h
typedef struct glb_primitive_t {

  // attributes
  union {
    int attributes[VS_COUNT];
    struct {
      int position;
      int normal;
      int tangent;
      int texcoord[WASP_MAX_VERTEX_TEXCOORDS];
      int color[WASP_MAX_VERTEX_COLORS];
      int joints[WASP_MAX_VERTEX_SKIN_SETS];
      int weights[WASP_MAX_VERTEX_SKIN_SETS];
    };
  };

  // etc
  int indices;
  int material;
  int mode;
  // targets?
  // extensions
  // extras
} glb_primitive_t;

#define con_type glb_primitive_t
#define con_prefix prim
#include "array.h"
#undef con_type
#undef con_prefix

typedef struct glb_mesh_t {
  slice_t       name;
  Array_prim    primitives;
  view_double_t weights;
} glb_mesh_t;

typedef struct model_glb_t {
  slice_t version;
  status_t status;
  slice_t error;

  view_slice_t extensions_used;
  view_slice_t extensions_required;
  view_byte_t buffer;

  Array buffer_views;
  Array accessors;
  Array materials;
  Array meshes;
  
} model_glb_t;

// Resulting format can be either VF_UV_NORM or VF_UV_NORM_COLOR
model_glb_t file_load_glb(view_byte_t data);

void glb_cleanup(model_glb_t* glb);

#endif
