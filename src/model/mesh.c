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

#include "gl.h"

#include <stdlib.h>

extern Array _new_models;

////////////////////////////////////////////////////////////////////////////////
// Models loaded from files
////////////////////////////////////////////////////////////////////////////////

#include "../loaders/obj.h"
#include "../loaders/glb.h"

typedef struct Model_Internal_Mesh {
  MODEL_PROPS;

  // Secrets

  String name_internal;
  File file;

  union {
    GLuint buffers[2];
    struct {
      GLuint vbo; // buffer for verts
      GLuint ebo; // buffer for indices/"elements"
    };
  };
  GLuint vao;

} Model_Internal_Mesh;

typedef struct Model_Internal2 {
  struct _opaque_Model_2 pub;

  String name;
  File file;

  byte* metadata_store;
  
  union {
    GLuint buffers[2];
    struct {
      GLuint vbo; // buffer for verts
      GLuint ebo; // buffer for indices/"elements"
    };
  };
} Model_Internal2;

////////////////////////////////////////////////////////////////////////////////

static void _model_build_obj_from_string(Model model, slice_t text) {
  Model_Internal_Mesh* mesh = (Model_Internal_Mesh*)model;
  assert(mesh);
  assert(mesh->type == MODEL_MESH);

  if (mesh->status != S_BUILDING) return;

  model_obj_t obj = file_load_obj(text);

  if (!obj.verts || !obj.verts->size) {
    assert(0);
    mesh->status = S_ERROR;
    goto new_obj_cleanup;
  }

  if (obj.name == NULL) {
    if (mesh->file)
      obj.name = str_copy(str_between_last(mesh->file->name, "/", "."));
    else
      obj.name = str_copy("OBJ_Model");
  }

  mesh->status = S_READY;
  mesh->format = obj.format;
  mesh->vert_count = obj.verts->size;
  mesh->index_count = obj.indices->size;
  mesh->name_internal = obj.name;
  mesh->name = obj.name->slice;

  glGenBuffers(2, mesh->buffers);

  glBindBuffer(GL_ARRAY_BUFFER, mesh->vbo);
  glBufferData(GL_ARRAY_BUFFER
  , obj.verts->size_bytes
  , obj.verts->begin
  , GL_STATIC_DRAW
  );

  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh->ebo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER
  , obj.indices->size_bytes
  , obj.indices->begin
  , GL_STATIC_DRAW
  );

  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

new_obj_cleanup:

  arr_delete(&obj.verts);
  arr_delete(&obj.indices);
}

////////////////////////////////////////////////////////////////////////////////

#define con_type model_mesh_t
#define con_prefix mesh
#define con_view_type view_mesh_t
#include "span.h"
#undef con_type
#undef con_prefix
#undef con_view_type

#define con_type model_primitive_t
#define con_prefix prim
#define con_view_type view_prim_t
#include "span.h"
#undef con_type
#undef con_prefix
#undef con_view_type

static model_primitive_t _convert_glb_prim(
  glb_primitive_t* glb_prim, Array accessors, Array buffer_views
) {
  model_primitive_t ret = { .mode = glb_prim->mode };

  glb_accessor_t* accessor;
  glb_buffer_view_t* buffer_view;

  // for each vertex semantic, convert the offsets from the related attribute
  for (index_t i = 0; i < VS_COUNT; ++i) {
    if (glb_prim->attributes[i] < 0) continue; // unused attribute

    accessor = arr_ref(accessors, glb_prim->attributes[i]);
    buffer_view = arr_ref(buffer_views, accessor->buffer_view_index);

    ret.vertex_count = accessor->count; // all attributes have the same count

    ret.vertex_descriptor.attributes[i] = (vertex_attribute_t) {
      .format = (short)accessor->component_type,
      .offset = buffer_view->byte_offset_gl + accessor->byte_offset,
      .stride = (short)accessor->byte_stride
    };
  }

  // do the same for index buffer, which is optional and must have int type
  if (glb_prim->indices >= 0) {
    accessor = arr_ref(accessors, glb_prim->indices);
    buffer_view = arr_ref(buffer_views, accessor->buffer_view_index);

    ret.index_count = accessor->count;
    ret.index_offset = buffer_view->byte_offset_gl + accessor->byte_offset;
    ret.index_type = (uint)accessor->component_type;
  }

  return ret;
}

static void _model_build_glb_from_data(Model _model, view_byte_t data) {
  Model_Internal_Mesh* model = (Model_Internal_Mesh*)_model;
  assert(model);
  assert(model->type == MODEL_MESH);

  if (model->status != S_BUILDING) return;

  model_glb_t glb = file_load_glb(data);

  if (glb.status != S_READY) {
    model->status = S_ERROR;
    goto new_glb_cleanup;
  }

  // calculate the required size of the shared buffers
  index_t vbo_size = 0;
  index_t ebo_size = 0;
  glb_buffer_view_t* arr_foreach(buffer_view, glb.buffer_views) {
    if (buffer_view->usage == GLB_VBO) {
      vbo_size += buffer_view->byte_length;
    }
    else if (buffer_view->usage == GLB_EBO) {
      ebo_size += buffer_view->byte_length;
    }
  }

  // create shared GPU buffers for each of all vertex and element buffers
  GLsizei buffer_object_count = 2;

  if (vbo_size <= 0) {
    model->status = S_ERROR;
    goto new_glb_cleanup;
  }

  if (ebo_size <= 0) buffer_object_count = 1;

  glGenBuffers(buffer_object_count, model->buffers);

  glBindBuffer(GL_ARRAY_BUFFER, model->vbo);
  glBufferData(GL_ARRAY_BUFFER, vbo_size, NULL, GL_STATIC_DRAW);

  GLintptr offset = 0;
  arr_foreach(buffer_view, glb.buffer_views) {
    if (buffer_view->usage == GLB_VBO) {
      glBufferSubData(GL_ARRAY_BUFFER
      , offset
      , buffer_view->byte_length
      , &glb.buffer.begin[buffer_view->byte_offset]
      );
      buffer_view->byte_offset_gl = offset;
      offset += buffer_view->byte_length;
    }
  }

  if (ebo_size > 0) {
    glBindBuffer(GL_ARRAY_BUFFER, model->ebo);
    glBufferData(GL_ARRAY_BUFFER, ebo_size, NULL, GL_STATIC_DRAW);

    offset = 0;
    arr_foreach(buffer_view, glb.buffer_views) {
      if (buffer_view->usage == GLB_EBO) {
        glBufferSubData(GL_ARRAY_BUFFER
        , offset
        , buffer_view->byte_length
        , &glb.buffer.begin[buffer_view->byte_offset]
        );
        buffer_view->byte_offset_gl = offset;
        offset += buffer_view->byte_length;
      }
    }
  }

  // count primitive and mesh metadata to determine additional space required
  index_t store_size = 0;
  index_t prim_count = 0;

  glb_mesh_t* arr_foreach(mesh, glb.meshes) {
    store_size += sizeof(model_mesh_t);
    store_size += mesh->primitives->size * sizeof(model_primitive_t);
    store_size += mesh->name.size;
    prim_count += mesh->primitives->size;
  }

  byte* model_metadata = malloc(store_size + 1);
  assert(model_metadata);

  span_mesh_t meshes = {
    .begin = (void*)model_metadata,
    .end = (model_mesh_t*)model_metadata + glb.meshes->size
  };
  span_prim_t prims = {
    .begin = (void*)meshes.end,
    .end = (model_primitive_t*)meshes.end + prim_count
  };
  span_byte_t names = {
    .begin = (void*)prims.end,
    .end = model_metadata + store_size
  };

  // convert from GLB metadata formats to internal model format
  model_mesh_t* current_mesh = meshes.begin;
  model_primitive_t* current_prim = prims.begin;
  index_t names_pos = 0;

  arr_foreach(mesh, glb.meshes) {
    current_mesh->name = slice_copy_to(mesh->name, names, &names_pos);

    current_mesh->primitives =
      span_prim(current_prim, mesh->primitives->size).view;

    glb_primitive_t* arr_foreach(prim, mesh->primitives) {
      *current_prim = _convert_glb_prim(prim, glb.accessors, glb.buffer_views);
      ++current_prim;
    }

    ++current_mesh;
  }

  model->status = S_READY;

new_glb_cleanup:

  glb_cleanup(&glb);
}

////////////////////////////////////////////////////////////////////////////////

void _model_build_mesh(Model model) {
  Model_Internal_Mesh* mesh = (Model_Internal_Mesh*)model;
  assert(mesh);
  assert(mesh->type == MODEL_MESH);

  // should be loading, could also have failed
  if (mesh->status != S_LOADING) return;
  assert(mesh->file);

  if (mesh->file->status == S_READY) {
    mesh->status = S_BUILDING;
  }
  else if (mesh->file->status == S_FAILED) {
    mesh->status = S_FAILED;
    str_log("[Model.build] File could not be opened: {}", mesh->file->name);
    file_delete(&mesh->file);
  }

  if (mesh->status != S_BUILDING) return;

  str_log("[Model.build] Building model from file: {}", mesh->file->name);

  if (slice_ends_with(mesh->file->name, S(".obj"))) {
    _model_build_obj_from_string(model, mesh->file->slice);
  }
  else if (slice_ends_with(mesh->file->name, S(".glb"))) {
    _model_build_glb_from_data(model, mesh->file->data);
  }
  else {
    str_log("[Model.build] Unsupported file type: {}", mesh->file->name);
    mesh->status = S_ERROR;
  }
}

////////////////////////////////////////////////////////////////////////////////
// Load from OBJ
////////////////////////////////////////////////////////////////////////////////

Model model_new_load_obj(slice_t filename) {
  assert(!slice_is_empty(filename));

  Model_Internal_Mesh* model = malloc(sizeof(*model));
  assert(model);

  str_log("[Model.new.obj] Loading from file: {}", filename);

  *model = (Model_Internal_Mesh) {
  .type = MODEL_MESH,
  .status = S_LOADING,
  .file = file_new(filename, FM_READ),
  };

  arr_insert_back(_new_models, &model);

  return (Model)model;
}

////////////////////////////////////////////////////////////////////////////////

Model model_new_from_obj(slice_t obj_text) {
  assert(slice_is_valid(obj_text));

  Model_Internal_Mesh* model = malloc(sizeof(*model));
  assert(model);

  str_write("[Model.new.obj] Loading from text...");

  *model = (Model_Internal_Mesh){
  .type = MODEL_MESH,
  .status = S_BUILDING,
  };

  arr_insert_back(_new_models, &model);

  _model_build_obj_from_string((Model)model, obj_text);

  str_log("[Model.new] Loaded model: {}", model->name);

  return (Model)model;
}

////////////////////////////////////////////////////////////////////////////////

Model model_new_load_glb(slice_t filename) {
  assert(!slice_is_empty(filename));

  Model_Internal_Mesh* model = malloc(sizeof(*model));
  assert(model);

  str_log("[Model.new.glb] Loading from file: {}", filename);

  *model = (Model_Internal_Mesh) {
  .type = MODEL_MESH,
  .status = S_LOADING,
  .file = file_new(filename, FM_READ),
  };

  arr_insert_back(_new_models, &model);

  return (Model)model;
}

////////////////////////////////////////////////////////////////////////////////
// Binding and rendering
////////////////////////////////////////////////////////////////////////////////

void _model_bind_mesh(const Model model) {
  Model_Internal_Mesh* mesh = (Model_Internal_Mesh*)model;
  assert(mesh->type == MODEL_MESH);
  assert(mesh->status == S_READY);
  assert(mesh->vbo);
  assert(mesh->ebo);

  glBindBuffer(GL_ARRAY_BUFFER, mesh->vbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh->ebo);
  vertex_bind(model->format);
}

////////////////////////////////////////////////////////////////////////////////

void _model_render_mesh(Model model) {
  Model_Internal_Mesh* mesh = (Model_Internal_Mesh*)model;
  assert(mesh->type == MODEL_MESH);
  assert(mesh->status == S_READY);
  assert(mesh->index_count);
  assert(mesh->vbo);
  assert(mesh->ebo);

  if (!mesh->vao) {
    glGenVertexArrays(1, &mesh->vao);
    glBindVertexArray(mesh->vao);
    model_bind((Model)mesh);
  }
  else {
    glBindVertexArray(mesh->vao);
  }

  glDrawElements
  ( GL_TRIANGLES
  , (GLsizei)mesh->index_count
  , GL_UNSIGNED_INT
  , 0
  );

  glBindVertexArray(0);
}
