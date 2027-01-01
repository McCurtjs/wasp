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

//
// WASP Loader for GLB file format (glTF 2.0)
// https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html
//

#include "glb.h"
#include "mat.h"

#include "str.h"
#include "view_byte.h"
#include "data_tree.h"

// Load gl.h for definitions of constants
#include "gl.h"

// Slug for error log printing
#define GLB_SLUG_BUILD "[Model.build.glb] "

// default primitive has all values set to -1 to indicate "not present"
static glb_primitive_t glb_prim_default = {
  .normal = -1,
  .position = -1,
  .tangent = -1,
  .texcoord = {-1, -1, -1, -1},
  .color = {-1, -1},
  .joints = {-1, -1},
  .weights = {-1, -1},
  .indices = -1,
  .material = -1,
  .mode = GL_TRIANGLES,
};

#pragma pack(push, 1)
typedef struct glb_chunk_t {
  uint32_t chunk_size;
  uint32_t type;
} glb_chunk_t;

typedef struct glb_header_t {
  uint32_t magic;
  uint32_t version;
  uint32_t file_size;

  glb_chunk_t json;
} glb_header_t;
#pragma pack(pop)

////////////////////////////////////////////////////////////////////////////////

static bool _check_header(model_glb_t* model, view_byte_t data) {
  glb_header_t* header = (glb_header_t*)data.begin;
  index_t data_size = view_byte_size(data);

  // Error checking for header validity
  if (header->magic != GLB_HEADER_MAGIC) {
    model->error = S("Bad header start");
    str_print(GLB_SLUG_BUILD "Bad header start: {!x}", header->magic);
  }
  else if (header->version != GLB_HEADER_VERSION) {
    model->error = S("Header version mismatch");
  }
  else if (header->file_size != data_size) {
    model->error = S("Header data size mismatch");
    str_print(GLB_SLUG_BUILD "{} - expected: {}, actual: {}",
      model->error, header->file_size, data_size);
  }
  else if (header->json.type != GLB_CHUNK_TYPE_JSON) {
    model->error = S("First chunk not JSON");
  }
  else if (header->json.chunk_size % 4 != 0) {
    model->error = S("JSON chunk must be padded to an alignment of 4");
  }
  else {
    return true;
  }

  return false;
}

////////////////////////////////////////////////////////////////////////////////

static bool _check_version(DataTree json, model_glb_t* model) {
  if (!dview_read(json->view, S("asset.version"), &model->version)) {
    model->error = S("Asset section missing or incomplete");
  }
  else if (!slice_eq(model->version, S("2.0"))) {
    model->error = S("Unsupported asset.version");
  }
  else {
    return true;
  }

  return false;
}

////////////////////////////////////////////////////////////////////////////////

static bool _check_extensions(DataTree json, model_glb_t* model) {
  UNUSED(model);
  model->extensions_used =
    dview_ref_strs(json->view, S("extensionsUsed"));
  model->extensions_required =
    dview_ref_strs(json->view, S("extensionsRequired"));
  return true;
}

////////////////////////////////////////////////////////////////////////////////

static bool _check_buffer(DataTree json, model_glb_t* model, view_byte_t data) {
  if (!dview_contains(json->view, S("buffers"))) {
    // no BIN section required when buffers are not present
    return true;
  }

  if (view_byte_size(data) < sizeof(glb_chunk_t)) {
    model->error = S("BIN portion not large enough to store header");
    return false;
  }

  glb_chunk_t* chunk_header = (glb_chunk_t*)data.begin;
  data = view_byte_drop(data, (index_t)sizeof(glb_chunk_t));
  index_t data_size = view_byte_size(data);

  if (dview_get_array_size(json->view, S("buffers")) != 1) {
    model->error = S("Unsupported number of buffers for glb file");
  }
  else if (dview_contains(json->view, S("buffers[0].uri"))) {
    model->error = S("BIN buffer cannot contain data URI");
  }
  else if (dview_get_long(json->view, S("buffers[0].byteLength")) > data_size) {
    model->error = S("Listed buffer size too large for available data");
  }
  else if (chunk_header->chunk_size % 4 != 0) {
    model->error = S("BIN size must have an alignment of 4");
  }
  else if (chunk_header->chunk_size > data_size) {
    model->error = S("Incorrect bin chunk size");
  }
  else if (chunk_header->type != GLB_CHUNK_TYPE_BIN) {
    model->error = S("Buffer chunk not BIN");
  }
  else {
    model->buffer = data;
    return true;
  }

  return false;
}

////////////////////////////////////////////////////////////////////////////////

static bool _check_buffer_views(DataTree json, model_glb_t* model) {
  view_dview_t buffer_views = dview_ref_objects(json->view, S("bufferViews"));
  index_t buffer_view_count = view_dview_size(buffer_views);
  index_t data_size = view_byte_size(model->buffer);

  if (!buffer_view_count) {
    if (dview_contains(json->view, S("bufferViews"))) {
      model->error = S("Buffer views not an object");
      return false;
    }
    return true;
  }
  else if (data_size == 0) {
    model->error = S("Buffer must be present for buffer views");
    return false;
  }

  model->buffer_views = arr_new(glb_buffer_view_t);

  const dview_t* view_foreach(node, buffer_views) {
    glb_buffer_view_t buffer_view;

    buffer_view.buffer = dview_get_long(node, S("buffer"));
    buffer_view.byte_length = dview_get_long(node, S("byteLength"));
    buffer_view.byte_offset = dview_get_long(node, S("byteOffset"));
    buffer_view.byte_stride = dview_get_long(node, S("byteStride"));
    buffer_view.target = dview_get_long(node, S("target"));
    buffer_view.usage = GLB_UNUSED;

    if (buffer_view.buffer != 0) {
      model->error = S("Buffer view currently only supports buffer 0");
      str_print(GLB_SLUG_BUILD "{}: {}", model->error, buffer_view.buffer);
    }
    else if
    (  buffer_view.target != 0
    && buffer_view.target != GL_ARRAY_BUFFER
    && buffer_view.target != GL_ELEMENT_ARRAY_BUFFER
    ) {
      model->error = S("Unsupported buffer view target type");
      str_print(GLB_SLUG_BUILD "{}: {}", model->error, buffer_view.target);
    }
    else if
    (  buffer_view.target == GL_ELEMENT_ARRAY_BUFFER
    && buffer_view.byte_stride != 0
    ) {
      model->error = S("Index buffer view can't have a stride");
    }
    else if
    (  buffer_view.byte_length < 1
    || buffer_view.byte_offset < 0
    || buffer_view.byte_length + buffer_view.byte_offset > data_size
    ) {
      model->error = S("Buffer view length and/or offset out of bounds");
    }
    else if
    (  buffer_view.byte_stride != 0
    && ( buffer_view.byte_stride < 4
      || buffer_view.byte_stride > 252
      || buffer_view.byte_stride % 4 != 0
      )
    ) {
      model->error = S("Buffer view stride out of bounds");
      str_print(GLB_SLUG_BUILD "{}: {}", model->error, buffer_view.byte_stride);
    }
    else {
      arr_insert_back(model->buffer_views, &buffer_view);
      continue;
    }

    return false;
  }

  return true;
}

////////////////////////////////////////////////////////////////////////////////

static glb_type_t _accessor_parse_type(slice_t type_string) {
  if (type_string.size != 4) {
    if (slice_eq(type_string, S("SCALAR"))) {
      return GLB_SCALAR;
    }
  }
  else {
    if (slice_starts_with(type_string, S("VEC"))) {
      switch (type_string.begin[3]) {
        case '2': return GLB_VEC2;
        case '3': return GLB_VEC3;
        case '4': return GLB_VEC4;
      }
    }
    else if (slice_starts_with(type_string, S("MAT"))) {
      switch (type_string.begin[3]) {
        case '2': return GLB_MAT2;
        case '3': return GLB_MAT3;
        case '4': return GLB_MAT4;
      }
    }
  }

  return GLB_INVALID;
}

////////////////////////////////////////////////////////////////////////////////

static index_t _accessor_get_comp_count(glb_type_t type) {
  switch (type) {
    case GLB_SCALAR: return 1;
    case GLB_VEC2: return 2;
    case GLB_VEC3: return 3;
    case GLB_VEC4: return 4;
    case GLB_MAT2: return 4;
    case GLB_MAT3: return 9;
    case GLB_MAT4: return 16;
    default: return 0;
  }
}

////////////////////////////////////////////////////////////////////////////////

static index_t _accessor_get_comp_size(index_t component_type) {
  switch (component_type) {
    case GL_BYTE:           return 1;
    case GL_UNSIGNED_BYTE:  return 1;
    case GL_SHORT:          return 2;
    case GL_UNSIGNED_SHORT: return 2;
    case GL_UNSIGNED_INT:   return 4;
    case GL_FLOAT:          return 4;
    default: return 0;
  }
}

////////////////////////////////////////////////////////////////////////////////

static bool _check_accessors(DataTree json, model_glb_t* model) {
  if (!dview_contains(json->view, S("accessors"))) return true;

  view_dview_t accessors = dview_ref_objects(json->view, S("accessors"));

  model->accessors = arr_new(glb_accessor_t);

  const dview_t* view_foreach(node, accessors) {
    glb_accessor_t accessor = { 0 };

    accessor.type = _accessor_parse_type(dview_get_str(node, S("type")));
    accessor.count = dview_get_long(node, S("count"));
    accessor.component_type = dview_get_long(node, S("componentType"));
    accessor.component_count = _accessor_get_comp_count(accessor.type);
    accessor.component_size = _accessor_get_comp_size(accessor.component_type);
    //index_t byte_count
    //= accessor.component_count * accessor.component_size * accessor.count;

    accessor.buffer_view_index =
      dview_get_or_default_long(node, S("bufferView"), -1);

    accessor.byte_offset = dview_get_long(node, S("byteOffset"));
    accessor.is_normalized = dview_get_bool(node, S("normalized"));
    accessor.sparse = dview_ref_object(node, S("sparse"));
    accessor.is_sparse = accessor.sparse != NULL;
    accessor.min = dview_ref_floats(node, S("min"));
    accessor.max = dview_ref_floats(node, S("max"));

    index_t min_comp_count = view_double_size(accessor.min);
    index_t max_comp_count = view_double_size(accessor.max);

    if (accessor.type == GLB_INVALID) {
      model->error = S("Invalid accessor type");
    }
    else if (accessor.component_size == 0) {
      model->error = S("Invalid accessor component type");
    }
    else if (accessor.count <= 0) {
      model->error = S("Accessor element count must not be empty");
    }
    else if (accessor.buffer_view_index < 0) {
      // TODO: remove this check once default-zeroed buffers are supported
      model->error = S("Currently doesn't support non-buffered accessors");
    }
    else if (accessor.buffer_view_index >= 0
    &&       accessor.buffer_view_index >= model->buffer_views->size
    ) {
      model->error = S("Accessor buffer view index out of bounds");
    }
    else if (accessor.byte_offset < 0) {
      model->error = S("Accessor byte offset must be non-negative");
    }
    else if (min_comp_count && min_comp_count != accessor.component_count) {
      model->error = S("Accessor MIN array size must match component count");
    }
    else if (max_comp_count && max_comp_count != accessor.component_count) {
      model->error = S("Accessor MAX array size must match component count");
    }
    else {
      accessor.element_size
        = accessor.component_count * accessor.component_size;

      // TODO: index may be -1 if not present, indicating default-zero buffer
      if (accessor.buffer_view_index >= 0) {
        glb_buffer_view_t* buffer_view =
          arr_ref(model->buffer_views, accessor.buffer_view_index);

        accessor.byte_stride
          = buffer_view->byte_stride
          ? buffer_view->byte_stride
          : accessor.element_size;

        accessor.byte_length
          = (accessor.count - 1) * accessor.byte_stride
          + accessor.element_size;

        if
        ( accessor.byte_offset + accessor.byte_length > buffer_view->byte_length
        ) {
          model->error = S("Accessor byte range out of bounds for buffer view");
          return false;
        }
      }

      arr_insert_back(model->accessors, &accessor);
      continue;
    }

    return false;
  }

  return true;
}

////////////////////////////////////////////////////////////////////////////////

// TODO: stub function to make sure the materials array is instantiated
static bool _check_materials(DataTree json, model_glb_t* model) {
  if (!dview_contains(json->view, S("materials"))) return true;

  view_dview_t materials = dview_ref_objects(json->view, S("materials"));

  model->materials = arr_new(material_t);

  const dview_t* view_foreach(node, materials) {
    material_t material = { 0 };

    dview_read_slice(node, S("name"), &material.name);

    arr_insert_back(model->materials, &material);
  }

  return true;
}

////////////////////////////////////////////////////////////////////////////////

static bool _mark_buffer_view_used(
  model_glb_t* model, index_t buffer_view_id, glb_usage_t usage
) {
  glb_buffer_view_t* buffer_view = arr_ref(model->buffer_views, buffer_view_id);

  if (buffer_view->usage != GLB_UNUSED && buffer_view->usage != usage) {
    model->error = S("Cannot mix usage types of buffer view");
    return false;
  }
  else {
    buffer_view->usage = usage;
  }

  return true;
}

////////////////////////////////////////////////////////////////////////////////

static bool _check_attribute(
  int attribute_id, model_glb_t* model, index_t* count
) {
  if (attribute_id < 0) return true;

  if (attribute_id >= model->accessors->size) {
    model->error = S("Attribute accessor index out of bounds");
    return false;
  }

  glb_accessor_t* accessor = arr_ref(model->accessors, attribute_id);

  if (*count == 0) {
    *count = accessor->count;
  }
  else if (accessor->count != *count) {
    model->error = S("All accessors for a primitive must have the same count");
    return false;
  }

  return _mark_buffer_view_used(model, accessor->buffer_view_index, GLB_VBO);
}

////////////////////////////////////////////////////////////////////////////////

static bool _check_position(
  int position_id, model_glb_t* model, index_t* count
) {
  if (position_id < 0) {
    // note: technically, position attribute is optional, but meshes without it
    //       shouldn't be rendered regardless.
    model->error = S("Primitive attributes missing position data");
    return false;
  }

  if (!_check_attribute(position_id, model, count)) return false;

  glb_accessor_t* accessor = arr_ref(model->accessors, position_id);

  if (!view_double_size(accessor->min) || !view_double_size(accessor->max)) {
    model->error = S("Position accessor must have MIN and MAX fields set");
    return false;
  }

  return true;
}

////////////////////////////////////////////////////////////////////////////////

static bool _check_indices(int id, model_glb_t* model) {
  if (id < 0) return true;

  if (id >= model->accessors->size) {
    model->error = S("Index accessor ID out of bounds");
    return false;
  }

  glb_accessor_t* accessor = arr_ref(model->accessors, id);

  switch (accessor->component_type) {
    case GL_UNSIGNED_BYTE:
    case GL_UNSIGNED_SHORT:
    case GL_UNSIGNED_INT:
      break;

    default:
      model->error = S("Invalid index component type");
      return false;
  }

  if (accessor->type != GLB_SCALAR) {
    model->error = S("Index accessor must be SCALAR");
  }
  else if (accessor->is_normalized) {
    model->error = S("Index accessor cannot be normalized");
  }
  else {
    return _mark_buffer_view_used(model, accessor->buffer_view_index, GLB_EBO);
  }

  return false;
}

////////////////////////////////////////////////////////////////////////////////

static bool _check_mesh(
  DataView mesh_node, glb_mesh_t* mesh, model_glb_t* model
) {
  view_dview_t primitives = dview_ref_objects(mesh_node, S("primitives"));
  index_t prim_count = view_dview_size(primitives);
  if (prim_count < 1) {
    model->error = S("Each mesh must contain at least one primitive");
    return false;
  }

  mesh->name = dview_get_str(mesh_node, S("name"));
  mesh->weights = dview_ref_floats(mesh_node, S("weights"));

  // todo: weights must match number of morph targets

  // if there are no accessors, we can't actually have primitives, can we?
  if (!model->accessors) {
    model->error = S("No accessors present for mesh primitives to reference");
    return false;
  }

  mesh->primitives = arr_prim_new();

  const dview_t* view_foreach(prim_node, primitives) {
    glb_primitive_t prim = glb_prim_default;

    DataView attrib_node = dview_ref_object(prim_node, S("attributes"));
    if (!attrib_node || attrib_node->object.size < 1) {
      model->error = S("Mesh primitives must contain attributes");
      return false;
    }

    dview_read_int(attrib_node, S("POSITION"), &prim.position);
    dview_read_int(attrib_node, S("NORMAL"), &prim.normal);
    dview_read_int(attrib_node, S("TANGENT"), &prim.tangent);
    dview_read_int(attrib_node, S("TEXCOORD_0"), &prim.texcoord[0]);
    dview_read_int(attrib_node, S("TEXCOORD_1"), &prim.texcoord[1]);
    dview_read_int(attrib_node, S("TEXCOORD_2"), &prim.texcoord[2]);
    dview_read_int(attrib_node, S("TEXCOORD_3"), &prim.texcoord[3]);
    dview_read_int(attrib_node, S("COLOR_0"), &prim.color[0]);
    dview_read_int(attrib_node, S("COLOR_1"), &prim.color[1]);
    dview_read_int(attrib_node, S("JOINTS_0"), &prim.joints[0]);
    dview_read_int(attrib_node, S("JOINTS_1"), &prim.joints[1]);
    dview_read_int(attrib_node, S("WEIGHTS_0"), &prim.weights[0]);
    dview_read_int(attrib_node, S("WEIGHTS_1"), &prim.weights[1]);

    index_t count = 0;

    if (!_check_position(prim.position, model, &count)
    ||  !_check_attribute(prim.normal, model, &count)
    ||  !_check_attribute(prim.tangent, model, &count)
    ||  !_check_attribute(prim.texcoord[0], model, &count)
    ||  !_check_attribute(prim.texcoord[1], model, &count)
    ||  !_check_attribute(prim.texcoord[2], model, &count)
    ||  !_check_attribute(prim.texcoord[3], model, &count)
    ||  !_check_attribute(prim.color[0], model, &count)
    ||  !_check_attribute(prim.color[1], model, &count)
    ||  !_check_attribute(prim.joints[0], model, &count)
    ||  !_check_attribute(prim.joints[1], model, &count)
    ||  !_check_attribute(prim.weights[0], model, &count)
    ||  !_check_attribute(prim.weights[1], model, &count)
    ) {
      return false;
    }

    dview_read_int(prim_node, S("indices"), &prim.indices);
    dview_read_int(prim_node, S("material"), &prim.material);
    dview_read_int(prim_node, S("mode"), &prim.mode);

    if (prim.mode < 0 || prim.mode > 6) {
      model->error = S("Primitive mode must be between 0 and 6");
    }
    else if (prim.material >= 0
    && (!model->materials || model->materials->size <= prim.material)
    ) {
      model->error = S("Mesh material index out of bounds");
    }
    else if (_check_indices(prim.indices, model)) {
      arr_prim_insert_back(mesh->primitives, &prim);
      continue;
    }

    return false;
  }

  return true;
}

////////////////////////////////////////////////////////////////////////////////

static bool _check_meshes(DataTree json, model_glb_t* model) {
  view_dview_t meshes = dview_ref_objects(json->view, S("meshes"));
  index_t mesh_count = view_dview_size(meshes);
  if (!mesh_count) return true;

  model->meshes = arr_new(glb_mesh_t);

  const dview_t* view_foreach(mesh_node, meshes) {
    glb_mesh_t mesh = { 0 };
    if (!_check_mesh(mesh_node, &mesh, model)) return false;
    arr_insert_back(model->meshes, &mesh);
  }

  return true;
}

////////////////////////////////////////////////////////////////////////////////

model_glb_t file_load_glb(view_byte_t data) {
  VIEW_VALID(data.base);

  model_glb_t model = { 0 };
  glb_header_t* header = (glb_header_t*)data.begin;

  str_write("[Model.build] Parsing GLB...");

  if (view_byte_size(data) < sizeof(glb_header_t)) {
    model.error = S("Incoming data doesn't contain a header");
    goto load_fail;
  }

  if (!_check_header(&model, data)) goto load_fail;

  // Remove header from remaining data set
  data = view_byte_drop(data, sizeof(glb_header_t));

  // Split remaining data segment between the JSON chunk and remainder
  pair_view_byte_t chunks = view_byte_split_at(data, header->json.chunk_size);
  data = chunks.right;

  // Get the json chunk as a slice we can parse
  slice_t json_text = view_byte_to_slice(chunks.left);

  if (slice_is_empty(json_text)) {
    model.error = S("File JSON read error");
    goto load_fail;
  }

  // Parse the JSON section as a data tree
  DataTree json = dtree_from_json(json_text);
  if (json->status != DS_READY) {
    model.error = S("File JSON parse error");
    goto load_fail_cleanup;
  }

  // Extract and check each section for validity in order...
  if (!_check_version(json, &model)) goto load_fail_cleanup;
  if (!_check_extensions(json, &model)) goto load_fail_cleanup;
  if (!_check_buffer(json, &model, data)) goto load_fail_cleanup;
  if (!_check_buffer_views(json, &model)) goto load_fail_cleanup;
  if (!_check_accessors(json, &model)) goto load_fail_cleanup;
  if (!_check_materials(json, &model)) goto load_fail_cleanup;
  if (!_check_meshes(json, &model)) goto load_fail_cleanup;


  str_write("done");

  model.status = S_READY;
  return model;

load_fail_cleanup:
  dtree_delete(&json);

load_fail:
  str_print(GLB_SLUG_BUILD "{}", model.error);
  return (model_glb_t) { .status = S_FAILED, .error = model.error };
}

////////////////////////////////////////////////////////////////////////////////

void glb_cleanup(model_glb_t* glb) {
  if (!glb) return;

  //dtree_delete(&(DataTree)glb->data); // TODO: delete crashes?
  arr_delete(&glb->buffer_views);
  arr_delete(&glb->accessors);
  arr_delete(&glb->materials);
  arr_delete(&glb->meshes);
}
