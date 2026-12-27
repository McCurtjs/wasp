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
#include "model_internal.h"

#include "str.h"

#include "gl.h"

#include <stdlib.h>
#include <string.h> // memcpy



// inlined static data declarations for model primitives
#include "../data/inline_primitives.h"

////////////////////////////////////////////////////////////////////////////////
// Basic 1x1x1 cube with UV, normals, and tangents
////////////////////////////////////////////////////////////////////////////////

Model model_new_cube(void) {
  static slice_t _name_cube = slice_static("cube");

  Model_Internal* model = malloc(sizeof(Model_Internal));
  assert(model);

  res_model_storage_arena_t storage = _model_gen_arena_storage(1, 1, 0);

  *storage.prims.begin = (model_primitive_t) {
    .vertex_count = 36,
    .mode = GL_TRIANGLES,
    .vertex_descriptor = VD_UV_NORM,
  };

  *storage.meshes.begin = (model_mesh_t) {
    .name = _default_mesh_name,
    .primitives = storage.prims.view,
  };

  *model = (Model_Internal) {
    .pub = {
      .name = _name_cube,
      .status = S_READY,
      .meshes = storage.meshes.view,
    },
    .storage_type = MODEL_STORAGE_ARENA,
    .storage_arena = storage.base,
  };

  GLsizeiptr size = sizeof(primitive_cube_uv_norm);

  glGenBuffers(1, &model->vbo);
  glBindBuffer(GL_ARRAY_BUFFER, model->vbo);
  glBufferData(GL_ARRAY_BUFFER, size, primitive_cube_uv_norm, GL_STATIC_DRAW);

  arr_model_push_back(_new_models, model);

  return (Model)model;
}

////////////////////////////////////////////////////////////////////////////////
// Vertex-color sample cube
////////////////////////////////////////////////////////////////////////////////

Model model_new_cube_color(void) {
  static slice_t _name_cube_color = slice_static("cube_color");

  Model_Internal* model = malloc(sizeof(*model));
  assert(model);

  res_model_storage_arena_t storage = _model_gen_arena_storage(1, 1, 0);

  *storage.prims.begin = (model_primitive_t) {
    .vertex_count = 14,
    .mode = GL_TRIANGLE_STRIP,
    .vertex_descriptor = VD_COLOR,
  };

  *storage.meshes.begin = (model_mesh_t) {
    .name = _default_mesh_name,
    .primitives = storage.prims.view,
  };

  *model = (Model_Internal){
    .pub = {
      .name = _name_cube_color,
      .status = S_READY,
      .meshes = storage.meshes.view,
    },
    .storage_type = MODEL_STORAGE_ARENA,
    .storage_arena = storage.base,
  };

  GLsizeiptr size = sizeof(primitive_cube_color);

  glGenBuffers(1, &model->vbo);
  glBindBuffer(GL_ARRAY_BUFFER, model->vbo);
  glBufferData(GL_ARRAY_BUFFER, size, primitive_cube_color, GL_STATIC_DRAW);

  arr_model_push_back(_new_models, model);

  return (Model)model;
}

////////////////////////////////////////////////////////////////////////////////
// Single-triangle for full-screen rendering/deferred
////////////////////////////////////////////////////////////////////////////////

Model model_new_frame(void) {
  static slice_t _name_frame = slice_static("frame");

  Model_Internal* model = malloc(sizeof(*model));
  assert(model);

  res_model_storage_arena_t storage = _model_gen_arena_storage(1, 1, 0);

  *storage.prims.begin = (model_primitive_t) {
    .vertex_count = 3,
    .mode = GL_TRIANGLES,
    .vertex_descriptor = VD_POS_ONLY,
  };

  *storage.meshes.begin = (model_mesh_t) {
    .name = _default_mesh_name,
    .primitives = storage.prims.view,
  };

  *model = (Model_Internal) {
    .pub = {
      .name = _name_frame,
      .status = S_READY,
      .meshes = storage.meshes.view,
    },
    .storage_type = MODEL_STORAGE_ARENA,
    .storage_arena = storage.base,
  };

  GLsizeiptr size = sizeof(primitive_frame);
  GLuint vbo;
  glGenBuffers(1, &vbo);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, size, primitive_frame, GL_STATIC_DRAW);

  arr_insert_back(_new_models, &model);
  arr_model_push_back(_new_models, model);

  return (Model)model;
}

////////////////////////////////////////////////////////////////////////////////
// Single-triangle for full-screen rendering/deferred
////////////////////////////////////////////////////////////////////////////////

Model model_new_particle(void) {
  static slice_t _name_particle = slice_static("particle");

  Model_Internal* model = malloc(sizeof(*model));
  assert(model);

  res_model_storage_arena_t storage = _model_gen_arena_storage(1, 1, 0);

  *storage.prims.begin = (model_primitive_t) {
    .vertex_count = 4,
    .mode = GL_TRIANGLE_STRIP,
    .vertex_descriptor = VD_UV,
  };

  *storage.meshes.begin = (model_mesh_t) {
    .name = _default_mesh_name,
    .primitives = storage.prims.view,
  };

  *model = (Model_Internal) {
    .pub = {
      .name = _name_particle,
      .status = S_READY,
      .meshes = storage.meshes.view,
    },
    .storage_type = MODEL_STORAGE_ARENA,
    .storage_arena = storage.base
  };

  GLsizeiptr size = sizeof(primitive_particle);
  GLuint vbo;
  glGenBuffers(1, &vbo);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, size, primitive_particle, GL_STATIC_DRAW);

  arr_insert_back(_new_models, &model);

  return (Model)model;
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

/*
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
//*/
