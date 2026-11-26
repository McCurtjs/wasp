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

// GLB header code containing "glTF"
#define GLB_HEADER_MAGIC 0x46546C67

// Supported GLB version
#define GLB_HEADER_VERSION 2

// Chunk types
#define GLB_CHUNK_TYPE_JSON 0x4E4F534A
#define GLB_CHUNK_TYPE_BIN  0x004E4942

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

model_glb_t file_load_glb(view_byte_t data) {
  VIEW_VALID(data.base);
  assert(view_byte_size(data) >= sizeof(glb_header_t));

  model_glb_t model = { .format = VF_UV_NORM };
  glb_header_t* header = (glb_header_t*)data.begin;

  str_write("[Model.build] Parsing GLB...");

  // Error checking for header validity
  if (header->magic != GLB_HEADER_MAGIC) {
    str_print("[Model.build.glb] Bad header start: {!x}", header->magic);
    return model;
  }

  if (header->version != GLB_HEADER_VERSION) {
    str_print("[Model.build.glb] Version mismatch {}", header->version);
  }

  if (header->file_size != view_byte_size(data)) {
    str_print("[Model.build.glb] Data size mismatch - expected: {}, actual: {}",
      header->file_size, view_byte_size(data));
    return model;
  }

  if (header->json.type != GLB_CHUNK_TYPE_JSON) {
    str_write("[Model.build.glb] First chunk not JSON");
    return model;
  }

  // Remove header from remaining data set
  data = view_byte_drop(data, sizeof(glb_header_t));

  // Split remaining data segment between the JSON chunk and remainder
  pair_view_byte_t chunks = view_byte_split_at(data, header->json.chunk_size);
  data = chunks.right;

  // Get the json chunk as a slice we can parse
  slice_t json_text = view_byte_to_slice(chunks.left);

  if (!slice_is_valid(json_text)) {
    str_write("[Model.build.glb] File JSON read error");
    return model;
  }

  DataTree json = dtree_from_json(json_text);
  if (json->status != DS_READY) goto cleanup_dtree;

  


cleanup_dtree:
  dtree_delete(&json);

  return model;
}
