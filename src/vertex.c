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

#include "vertex.h"

#include "gl.h"

#ifdef _MSC_VER
// Disable the warning about not checking for null - the last argument for
//    glVertexAttribPointer is an offset into the object, but is given as a
//    pointer which lets us use the actual name of the offset when the source
//    value is null. We're not actually dereferencing the object though, but
//    MSVC doesn't know that.
# pragma warning ( disable : 6011 )

// Disable warning for the _vert_format[...] return line:
//    C33010: "Unchecked lower bound for enum format used as index"
// Obviously the bound is being checked in the assert...
# pragma warning ( disable : 33010 )
#endif

typedef struct vert_format_desc_t {
  int size;
} vert_format_desc_t;

static const vert_format_desc_t _vert_format[VF_SUPPORTED_MAX] = {
  { sizeof(vertex_base_t) },
  { sizeof(vertex_color_t) },
  { sizeof(vertex_uv_t) },
  { sizeof(vertex_uv_norm_t) },
  { sizeof(vertex_uv_norm_color_t) },
  { sizeof(vertex_sprites_t) }
};

#define SLOT_POS  0 // v3f Vertex position
#define SLOT_UV   1 // v2f UV coordinate
#define SLOT_NORM 2 // v3f Vertex normal
#define SLOT_TANG 3 // v4f Vertex tangent
#define SLOT_TINT 4 // v3f tint color (should be v3b or v4b)

static uint _shader_slots[VS_COUNT] = {
  0,  // position
  2,  // normal
  3,  // tangent
  1,  // uv[0]
  5,  // uv[1]
  6,  // uv[2]
  7,  // uv[3]
  4,  // color[0]
  8,  // color[1]
  9,  // joint[0]
  10, // joint[1]
  11, // weight[0]
  12, // weight[1]
};

typedef struct vertex_format_info_t {
  GLint component_count;
  GLenum type;
  bool normalized;
} vertex_format_info_t;

static const vertex_format_info_t _vertex_format[VF_COUNT] = {
  [VF_UNUSED] = { 0 },

  [VF_FLOAT_1]    = { 1,        GL_FLOAT,           false },
  [VF_FLOAT_2]    = { v2floats, GL_FLOAT,           false },
  [VF_FLOAT_3]    = { v3floats, GL_FLOAT,           false },
  [VF_FLOAT_4]    = { v4floats, GL_FLOAT,           false },
  [VF_U8_1]       = { 1,        GL_UNSIGNED_BYTE,   false },
  [VF_U8_2]       = { 2,        GL_UNSIGNED_BYTE,   false },
  [VF_U8_3]       = { b3bytes,  GL_UNSIGNED_BYTE,   false },
  [VF_U8_4]       = { b4bytes,  GL_UNSIGNED_BYTE,   false },
  [VF_U8_1_NORM]  = { 1,        GL_UNSIGNED_BYTE,   true },
  [VF_U8_2_NORM]  = { 2,        GL_UNSIGNED_BYTE,   true },
  [VF_U8_3_NORM]  = { b3bytes,  GL_UNSIGNED_BYTE,   true },
  [VF_U8_4_NORM]  = { b4bytes,  GL_UNSIGNED_BYTE,   true },
  [VF_U16_1]      = { 1,        GL_UNSIGNED_SHORT,  false },
  [VF_U16_2]      = { 2,        GL_UNSIGNED_SHORT,  false },
  [VF_U16_3]      = { 3,        GL_UNSIGNED_SHORT,  false },
  [VF_U16_4]      = { 4,        GL_UNSIGNED_SHORT,  false },
  [VF_U16_1_NORM] = { 1,        GL_UNSIGNED_SHORT,  true },
  [VF_U16_2_NORM] = { 2,        GL_UNSIGNED_SHORT,  true },
  [VF_U16_3_NORM] = { 3,        GL_UNSIGNED_SHORT,  true },
  [VF_U16_4_NORM] = { 4,        GL_UNSIGNED_SHORT,  true },

  [VF_U32_1]      = { 1,        GL_UNSIGNED_INT,    false },
  [VF_U32_2]      = { 2,        GL_UNSIGNED_INT,    false },
  [VF_U32_3]      = { 3,        GL_UNSIGNED_INT,    false },
  [VF_U32_4]      = { 4,        GL_UNSIGNED_INT,    false },
  [VF_I8_1]       = { 1,        GL_BYTE,            false },
  [VF_I8_2]       = { 2,        GL_BYTE,            false },
  [VF_I8_3]       = { 3,        GL_BYTE,            false },
  [VF_I8_4]       = { 4,        GL_BYTE,            false },
  [VF_I8_1_NORM]  = { 1,        GL_BYTE,            true },
  [VF_I8_2_NORM]  = { 2,        GL_BYTE,            true },
  [VF_I8_3_NORM]  = { 3,        GL_BYTE,            true },
  [VF_I8_4_NORM]  = { 4,        GL_BYTE,            true },
  [VF_I16_1]      = { 1,        GL_SHORT,           false },
  [VF_I16_2]      = { 2,        GL_SHORT,           false },
  [VF_I16_3]      = { 3,        GL_SHORT,           false },
  [VF_I16_4]      = { 4,        GL_SHORT,           false },
  [VF_I16_1_NORM] = { 1,        GL_SHORT,           true },
  [VF_I16_2_NORM] = { 2,        GL_SHORT,           true },
  [VF_I16_3_NORM] = { 3,        GL_SHORT,           true },
  [VF_I16_4_NORM] = { 4,        GL_SHORT,           true },
  [VF_I32_1]      = { 1,        GL_INT,             false },
  [VF_I32_2]      = { 2,        GL_INT,             false },
  [VF_I32_3]      = { 3,        GL_INT,             false },
  [VF_I32_4]      = { 4,        GL_INT,             false },
};

static inline void _vertex_bind_base(vertex_format_t format) {
  const vertex_base_t* base = NULL;
  const GLsizei stride = _vert_format[format].size;
  GLint channels = format == VF_SPRITES ? v2floats : v3floats;

  glEnableVertexAttribArray(SLOT_POS);
  glVertexAttribPointer(
    SLOT_POS, channels, GL_FLOAT, false, stride, &base->pos
  );
}

static inline void _vertex_bind_color(void) {
  const vertex_color_t* base = NULL;
  const GLsizei stride = sizeof(*base);

  glEnableVertexAttribArray(SLOT_TINT);
  glVertexAttribPointer(
    SLOT_TINT, v3floats, GL_FLOAT, false, stride, &base->color
  );
}

static inline void _vertex_bind_uv(void) {
  const vertex_uv_t* base = NULL;
  const GLsizei stride = sizeof(*base);

  glEnableVertexAttribArray(SLOT_UV);
  glVertexAttribPointer(
    SLOT_UV, v2floats, GL_FLOAT, false, stride, &base->uv
  );
}

static inline void _vertex_bind_uv_norm(void) {
  const vertex_uv_norm_t* base = NULL;
  const GLsizei stride = sizeof(*base);

  glEnableVertexAttribArray(SLOT_UV);
  glVertexAttribPointer(
    SLOT_UV, v2floats, GL_FLOAT, false, stride, &base->uv
  );

  glEnableVertexAttribArray(SLOT_NORM);
  glVertexAttribPointer(
    SLOT_NORM, v3floats, GL_FLOAT, false, stride, &base->norm
  );

  glEnableVertexAttribArray(SLOT_TANG);
  glVertexAttribPointer(
    SLOT_TANG, v4floats, GL_FLOAT, false, stride, &base->tangent
  );
}

static inline void _vertex_bind_uv_norm_color(void) {
  const vertex_uv_norm_color_t* base = NULL;
  const GLsizei stride = sizeof(*base);

  glEnableVertexAttribArray(SLOT_UV);
  glVertexAttribPointer(
    SLOT_UV, v2floats, GL_FLOAT, false, stride, &base->uv
  );

  glEnableVertexAttribArray(SLOT_NORM);
  glVertexAttribPointer(
    SLOT_NORM, v3floats, GL_FLOAT, false, stride, &base->norm
  );

  glEnableVertexAttribArray(SLOT_TANG);
  glVertexAttribPointer(
    SLOT_TANG, v4floats, GL_FLOAT, false, stride, &base->tangent
  );

  glEnableVertexAttribArray(SLOT_TINT);
  glVertexAttribPointer(
    SLOT_TINT, v3floats, GL_FLOAT, false, stride, &base->color
  );
}

static inline void _vertex_bind_sprites(void) {
  const vertex_sprites_t* base = NULL;
  const GLsizei stride = sizeof(*base);

  glEnableVertexAttribArray(SLOT_POS);
  glVertexAttribPointer(
    SLOT_POS, v2floats, GL_FLOAT, false, stride, &base->pos
  );

  glEnableVertexAttribArray(SLOT_UV);
  glVertexAttribPointer(
    SLOT_UV, v2floats, GL_FLOAT, false, stride, &base->uv
  );

  glEnableVertexAttribArray(SLOT_NORM);
  glVertexAttribPointer(
    SLOT_NORM, v3floats, GL_FLOAT, false, stride, &base->norm
  );

  glEnableVertexAttribArray(SLOT_TINT);
  glVertexAttribPointer(
    SLOT_TINT, b3bytes, GL_UNSIGNED_BYTE, false, stride, &base->color
  );
}

void vertex_bind(vertex_format_t format) {
  assert(format >= 0 && format < VF_SUPPORTED_MAX);

  // Every vertex format binds the position in slot 0
  _vertex_bind_base(format);

  switch (format) {
    case VF_POS_ONLY:                                     break;
    case VF_COLOR:          _vertex_bind_color();         break;
    case VF_UV:             _vertex_bind_uv();            break;
    case VF_UV_NORM:        _vertex_bind_uv_norm();       break;
    case VF_UV_NORM_COLOR:  _vertex_bind_uv_norm_color(); break;
    case VF_SPRITES:        _vertex_bind_sprites();       break;
    default:                assert(false);                break;
  }
}

void vertex_bind_desc(vertex_descriptor_t desc) {
  for (index_t i = 0; i < VS_COUNT; ++i) {
    short format = desc.attributes[i].format;
    if (format == VF_UNUSED) continue;

    glEnableVertexAttribArray(_shader_slots[i]);
    glVertexAttribPointer(
      _shader_slots[i],
      _vertex_format[format].component_count,
      _vertex_format[format].type,
      _vertex_format[format].normalized,
      desc.attributes[i].stride,
      (void*)desc.attributes[i].offset
    );
  }
}

index_t vertex_size(vertex_format_t format) {
  assert(format >= 0 && format < VF_SUPPORTED_MAX);
  return _vert_format[format].size;
}
