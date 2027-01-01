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

#include <stdlib.h>

////////////////////////////////////////////////////////////////////////////////
// Models loaded from files
////////////////////////////////////////////////////////////////////////////////

#include "../loaders/obj.h"
#include "../loaders/glb.h"

////////////////////////////////////////////////////////////////////////////////

static void _model_build_obj_from_string(Model _model, slice_t text) {
  Model_Internal* model = (Model_Internal*)_model;
  assert(model);

  if (model->pub.status != S_BUILDING) return;

  model_obj_t obj = file_load_obj(text);

  if (!obj.verts || !obj.verts->size) {
    assert(0);
    model->pub.status = S_ERROR;
    goto new_obj_cleanup;
  }

  // the model name itself is based on the file
  slice_t model_name = S("OBJ_Model");
  if (model->file)
    model_name = str_between_last(model->file->name, "/", ".");

  // the mesh name is based on the "o" tag. Default mesh name if tag is missing
  slice_t mesh_name = S("mesh");
  if (obj.name)
    mesh_name = obj.name->slice;

  // allocate a block big enough for the combined mesh/prim/mesh_name data
  res_model_storage_arena_t storage = _model_gen_arena_storage(
    1, 1, model_name.size + mesh_name.size
  );

  index_t names_pos = 0;
  model->storage_type = MODEL_STORAGE_ARENA;
  model->storage_arena = storage.base;
  model->pub.meshes = storage.meshes.view;
  model->pub.primitives = storage.prims.view;
  model->pub.name = slice_copy_to(model_name, storage.strings, &names_pos);

  *storage.meshes.begin = (model_mesh_t) {
    .name = slice_copy_to(mesh_name, storage.strings, &names_pos),
    .primitives = storage.prims.view,
  };

  *storage.prims.begin = (model_primitive_t) {
    .vertex_descriptor = obj.vertex_descriptor,
    .vertex_count = obj.verts->size,
    .index_count = obj.verts->size,
    .index_type = GL_UNSIGNED_INT,
    .mode = GL_TRIANGLES,
  };

  // TODO: at this point, we should copy or take ownership of the data from the
  //    buffers for a "read only" or "editable" storage mode if that's set.

  // Generate and copy over OpenGL buffers
  glGenBuffers(2, model->buffers);

  glBindBuffer(GL_ARRAY_BUFFER, model->vbo);
  glBufferData(GL_ARRAY_BUFFER
  , obj.verts->size_bytes
  , obj.verts->begin
  , GL_STATIC_DRAW
  );

  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, model->ebo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER
  , obj.indices->size_bytes
  , obj.indices->begin
  , GL_STATIC_DRAW
  );

  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

  model->pub.status = S_READY;

new_obj_cleanup:

  arr_delete(&obj.verts);
  arr_delete(&obj.indices);
  str_delete(&obj.name);
}

////////////////////////////////////////////////////////////////////////////////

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
      .format = vertex_format_from_attributes(
        accessor->type, accessor->component_count, accessor->is_normalized
      ),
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

////////////////////////////////////////////////////////////////////////////////

res_model_storage_arena_t _model_gen_arena_storage(
  index_t meshes, index_t prims, index_t strings
) {
  res_model_storage_arena_t ret;

  ret.base = malloc
  ( meshes * sizeof(model_mesh_t)
  + prims * sizeof(model_primitive_t)
  + strings
  );
  assert(ret.base);

  ret.meshes = span_mesh((void*)ret.base, meshes);
  ret.prims = span_prim((void*)ret.meshes.end, prims);
  ret.strings = span_byte((void*)ret.prims.end, strings);

  return ret;
}

////////////////////////////////////////////////////////////////////////////////

static inline index_t align_4(index_t n) {
  return (n + 3) & ~(index_t)3;
}

static inline index_t align_8(index_t n) {
  return (n + 7) & ~(index_t)7;
}

static void _model_build_glb_from_data(Model _model, view_byte_t data) {
  Model_Internal* model = (Model_Internal*)_model;
  assert(model);

  if (model->pub.status != S_BUILDING) return;

  model_glb_t glb = file_load_glb(data);

  if (glb.status != S_READY) {
    model->pub.status = S_ERROR;
    model->pub.error = glb.error;
    glb_cleanup(&glb);
    return;
  }

  // the model name itself is based on the file
  slice_t model_name = S("GLB_Model");
  if (model->file)
    model_name = str_between_last(model->file->name, "/", ".");

  // calculate the required size of the shared buffers
  index_t vbo_size = 0;
  index_t ebo_size = 0;
  glb_buffer_view_t* arr_foreach(buffer_view, glb.buffer_views) {
    if (buffer_view->usage == GLB_VBO) {
      buffer_view->byte_offset_gl = vbo_size;
      vbo_size += align_4(buffer_view->byte_length);
    }
    else if (buffer_view->usage == GLB_EBO) {
      buffer_view->byte_offset_gl = ebo_size;
      ebo_size += align_4(buffer_view->byte_length);
    }
  }

  // create shared GPU buffers for each of all vertex and element buffers
  GLsizei buffer_object_count = 2;

  if (vbo_size <= 0) {
    model->pub.status = S_ERROR;
    model->pub.error = S("[Model.build] Final vertex count is zero (GLB)");
    glb_cleanup(&glb);
    return;
  }

  if (ebo_size <= 0) buffer_object_count = 1;

  glGenBuffers(buffer_object_count, model->buffers);

  glBindBuffer(GL_ARRAY_BUFFER, model->vbo);
  glBufferData(GL_ARRAY_BUFFER, vbo_size, NULL, GL_STATIC_DRAW);

  arr_foreach(buffer_view, glb.buffer_views) {
    if (buffer_view->usage == GLB_VBO) {
      glBufferSubData(GL_ARRAY_BUFFER
      , buffer_view->byte_offset_gl
      , buffer_view->byte_length
      , &glb.buffer.begin[buffer_view->byte_offset]
      );
    }
  }

  if (ebo_size > 0) {
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, model->ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, ebo_size, NULL, GL_STATIC_DRAW);

    arr_foreach(buffer_view, glb.buffer_views) {
      if (buffer_view->usage == GLB_EBO) {
        glBufferSubData(GL_ELEMENT_ARRAY_BUFFER
        , buffer_view->byte_offset_gl
        , buffer_view->byte_length
        , &glb.buffer.begin[buffer_view->byte_offset]
        );
      }
    }
  }

  // count primitive and mesh metadata to determine additional space required
  index_t mesh_count = glb.meshes->size;
  index_t prim_count = 0;
  index_t strings_size = model_name.size;
  glb_mesh_t* arr_foreach(mesh, glb.meshes) {
    prim_count += mesh->primitives->size;
    strings_size += mesh->name.size;
  }

  res_model_storage_arena_t storage = _model_gen_arena_storage(
    mesh_count, prim_count, strings_size
  );

  index_t names_pos = 0;
  model->storage_type = MODEL_STORAGE_ARENA;
  model->storage_arena = storage.base;
  model->pub.meshes = storage.meshes.view;
  model->pub.primitives = storage.prims.view;
  model->pub.name = slice_copy_to(model_name, storage.strings, &names_pos);

  // convert from GLB metadata formats to internal model format
  model_mesh_t* current_mesh = storage.meshes.begin;
  model_primitive_t* current_prim = storage.prims.begin;

  arr_foreach(mesh, glb.meshes) {
    current_mesh->name = slice_copy_to(mesh->name, storage.strings, &names_pos);
    current_mesh->primitives = view_prim(current_prim, mesh->primitives->size);

    glb_primitive_t* arr_foreach(prim, mesh->primitives) {
      *current_prim = _convert_glb_prim(prim, glb.accessors, glb.buffer_views);
      // TODO: for read-enabled storage, set prim->vertex_data here
      ++current_prim;
    }

    ++current_mesh;
  }

  model->pub.status = S_READY;

new_glb_cleanup:

  glb_cleanup(&glb);
}

////////////////////////////////////////////////////////////////////////////////

void _model_build_mesh(Model _model) {
  Model_Internal* model = (Model_Internal*)_model;
  assert(model);

  // should be loading, could also have failed
  if (model->pub.status != S_LOADING) return;
  assert(model->file);

  if (model->file->status == S_READY) {
    model->pub.status = S_BUILDING;
  }
  else if (model->file->status == S_FAILED) {
    model->pub.status = S_FAILED;
    str_log("[Model.build] File could not be opened: {}", model->file->name);
    file_delete(&model->file);
    return;
  }

  if (model->pub.status != S_BUILDING) return;

  str_log("[Model.build] Building model from file: {}", model->file->name);

  if (slice_ends_with(model->file->name, S(".obj"))) {
    _model_build_obj_from_string(model, model->file->slice);
  }
  else if (slice_ends_with(model->file->name, S(".glb"))) {
    _model_build_glb_from_data(model, model->file->data);
  }
  else {
    str_log("[Model.build] Unsupported file type: {}", model->file->name);
    model->pub.error = S("[Model.build] Unsupported file type");
    model->pub.status = S_ERROR;
  }
}

////////////////////////////////////////////////////////////////////////////////
// Load from OBJ
////////////////////////////////////////////////////////////////////////////////

Model model_new_load_obj(slice_t filename) {
  assert(!slice_is_empty(filename));

  Model_Internal* model = malloc(sizeof(*model));
  assert(model);

  str_log("[Model.new.obj] Loading from file: {}", filename);

  *model = (Model_Internal) {
    .pub = {
      .status = S_LOADING,
    },
    .file = file_new(filename, FM_READ),
  };

  arr_insert_back(_new_models, &model);

  return (Model)model;
}

////////////////////////////////////////////////////////////////////////////////

Model model_new_from_obj(slice_t obj_text) {
  assert(slice_is_valid(obj_text));

  Model_Internal* model = malloc(sizeof(*model));
  assert(model);

  str_write("[Model.new.obj] Loading from text...");

  *model = (Model_Internal) {
    .pub = {
      .status = S_BUILDING,
    },
  };

  arr_model_insert_back(_new_models, &model);

  _model_build_obj_from_string((Model)model, obj_text);

  str_log("[Model.new] Loaded model: {}", model->pub.name);

  return (Model)model;
}

////////////////////////////////////////////////////////////////////////////////

Model model_new_load_glb(slice_t filename) {
  assert(!slice_is_empty(filename));

  Model_Internal* model = malloc(sizeof(*model));
  assert(model);

  str_log("[Model.new.glb] Loading from file: {}", filename);

  *model = (Model_Internal) {
    .pub = {
      .status = S_LOADING,
    },
    .file = file_new(filename, FM_READ),
  };

  arr_model_insert_back(_new_models, &model);

  return (Model)model;
}

////////////////////////////////////////////////////////////////////////////////
// Binding and rendering
////////////////////////////////////////////////////////////////////////////////

/*

void _model_bind_mesh(const Model model) {
  Model_Internal* mesh = (Model_Internal*)model;
  assert(mesh->pub.status == S_READY);
  assert(mesh->vbo);
  assert(mesh->ebo);

  glBindBuffer(GL_ARRAY_BUFFER, mesh->vbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh->ebo);
  vertex_bind(model->format);
}

////////////////////////////////////////////////////////////////////////////////

void _model_render_mesh(Model model) {
  Model_Internal* mesh = (Model_Internal*)model;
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

//*/
