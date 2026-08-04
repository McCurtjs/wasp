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

#define MCLIB_INTERNAL_IMPL
#include "model.h"
#include "str.h"

#include "gl.h"

#include <stdlib.h>
#include <string.h> // memcpy

// inlined static data declarations for model primitives
#include "../data/inline_primitives.h"

extern Array _new_models;

////////////////////////////////////////////////////////////////////////////////
// Primitives
////////////////////////////////////////////////////////////////////////////////

typedef struct Model_Internal_Primitive {
  MODEL_PROPS;

  // Hidden
  GLuint vbo;
  GLuint vao;
} Model_Internal_Primitive;

////////////////////////////////////////////////////////////////////////////////
// Basic 1x1x1 cube with UV, normals, and tangents
////////////////////////////////////////////////////////////////////////////////

static Model _model_new_cube(void) {
  static slice_t _name_cube = slice_static("cube");

  Model_Internal_Primitive* model = malloc(sizeof(Model_Internal_Primitive));
  assert(model);

  GLsizeiptr size = sizeof(primitive_cube_uv_norm);
  GLuint vbo;
  glGenBuffers(1, &vbo);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, size, primitive_cube_uv_norm, GL_STATIC_DRAW);

  *model = (Model_Internal_Primitive) {
    .type = MODEL_CUBE,
    .name = _name_cube,
    .status = S_READY,
    .format = VF_UV_NORM,
    .vert_count = 36,
    .index_count = 0,
    .vbo = vbo,
    .vao = 0,
  };

  arr_insert_back(_new_models, &model);

  return (Model)model;
}

////////////////////////////////////////////////////////////////////////////////
// Vertex-color sample cube
////////////////////////////////////////////////////////////////////////////////

static Model _model_new_cube_color(void) {
  static slice_t _name_cube_color = slice_static("cube_color");

  Model_Internal_Primitive* model = malloc(sizeof(Model_Internal_Primitive));
  assert(model);

  GLsizeiptr size = sizeof(primitive_cube_color);
  GLuint vbo;
  glGenBuffers(1, &vbo);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, size, primitive_cube_color, GL_STATIC_DRAW);

  *model = (Model_Internal_Primitive){
    .type = MODEL_CUBE_COLOR,
    .name = _name_cube_color,
    .status = S_READY,
    .format = VF_COLOR,
    .vert_count = 14,
    .index_count = 0,
    .vbo = vbo,
    .vao = 0,
  };

  arr_insert_back(_new_models, &model);

  return (Model)model;
}

////////////////////////////////////////////////////////////////////////////////
// Single-triangle for full-screen rendering/deferred
////////////////////////////////////////////////////////////////////////////////

static Model _model_new_frame(void) {
  static slice_t _name_frame = slice_static("frame");

  Model_Internal_Primitive* model = malloc(sizeof(Model_Internal_Primitive));
  assert(model);

  GLsizeiptr size = sizeof(primitive_frame);
  GLuint vbo;
  glGenBuffers(1, &vbo);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, size, primitive_frame, GL_STATIC_DRAW);

  *model = (Model_Internal_Primitive) {
    .type = MODEL_FRAME,
    .name = _name_frame,
    .status = S_READY,
    .format = VF_POS_ONLY,
    .vert_count = 3,
    .index_count = 0,
    .vbo = vbo,
    .vao = 0,
  };

  arr_insert_back(_new_models, &model);

  return (Model)model;
}

////////////////////////////////////////////////////////////////////////////////
// Single-triangle for full-screen rendering/deferred
////////////////////////////////////////////////////////////////////////////////

static Model _model_new_particle(void) {
  static slice_t _name_particle = slice_static("particle");

  Model_Internal_Primitive* model = malloc(sizeof(*model));
  assert(model);

  GLsizeiptr size = sizeof(primitive_particle);
  GLuint vbo;
  glGenBuffers(1, &vbo);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, size, primitive_particle, GL_STATIC_DRAW);

  *model = (Model_Internal_Primitive) {
    .type = MODEL_PARTICLE,
    .name = _name_particle,
    .status = S_READY,
    .format = VF_UV,
    .vert_count = 4,
    .index_count = 0,
    .vbo = vbo,
    .vao = 0,
  };

  arr_insert_back(_new_models, &model);

  return (Model)model;
}

////////////////////////////////////////////////////////////////////////////////
// Joint new basic primitive function
////////////////////////////////////////////////////////////////////////////////

Model model_new_primitive(model_type_t type) {
  switch (type) {

    case MODEL_CUBE:
      return _model_new_cube();

    case MODEL_CUBE_COLOR:
      return _model_new_cube_color();

    case MODEL_FRAME:
      return _model_new_frame();

    case MODEL_PARTICLE:
      return _model_new_particle();

    default:
      str_log("[Model.new_primitive] Not a primitive type: {}", (int)type);
      assert(0);
      break;
  }
  return NULL;
}

////////////////////////////////////////////////////////////////////////////////
// Generic binding function for primitive types
////////////////////////////////////////////////////////////////////////////////

void _model_bind_primitive(Model model) {
  Model_Internal_Primitive* prim = (Model_Internal_Primitive*)model;
  assert(prim);
  assert(prim->type == MODEL_CUBE
      || prim->type == MODEL_CUBE_COLOR
      || prim->type == MODEL_FRAME
      || prim->type == MODEL_PARTICLE
  );
  assert(prim->status == S_READY);
  assert(prim->vbo);

  glBindBuffer(GL_ARRAY_BUFFER, prim->vbo);
  vertex_bind(prim->format);
}

////////////////////////////////////////////////////////////////////////////////
// Primitive and basic render functions
////////////////////////////////////////////////////////////////////////////////

void _model_render_prim(Model model) {
  Model_Internal_Primitive* prim = (Model_Internal_Primitive*)model;
  assert(prim);

  if (!prim->vao) {
    glGenVertexArrays(1, &prim->vao);
    glBindVertexArray(prim->vao);
    model_bind((Model)prim);
  }
  else {
    glBindVertexArray(prim->vao);
  }

  if (prim->index_count) {
    glDrawElements(GL_TRIANGLES
    , (GLsizei)prim->index_count
    , GL_UNSIGNED_INT
    , 0
    );
  }
  else {
    glDrawArrays(GL_TRIANGLES
    , 0
    , (GLsizei)prim->vert_count
    );
  }
  glBindVertexArray(0);
}

////////////////////////////////////////////////////////////////////////////////

void _model_render_prim_strip(Model model) {
  Model_Internal_Primitive* prim = (Model_Internal_Primitive*)model;
  assert(prim);
  assert(prim->type == MODEL_CUBE_COLOR);

  if (!prim->vao) {
    glGenVertexArrays(1, &prim->vao);
    glBindVertexArray(prim->vao);
    model_bind((Model)prim);
  }
  else {
    glBindVertexArray(prim->vao);
  }

  glDrawArrays(GL_TRIANGLE_STRIP, 0, (GLsizei)prim->vert_count);
  glBindVertexArray(0);
}

////////////////////////////////////////////////////////////////////////////////

void _model_render_prim_strip_inst(Model model, index_t count) {
  Model_Internal_Primitive* prim = (Model_Internal_Primitive*)model;
  assert(prim);
  assert(prim->type == MODEL_PARTICLE);

  glDrawArraysInstanced(
    GL_TRIANGLE_STRIP, 0, (GLsizei)prim->vert_count, (GLsizei)count
  );
}
