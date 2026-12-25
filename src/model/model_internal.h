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

#ifndef WASP_MODEL_INTERNAL_H_
#define WASP_MODEL_INTERNAL_H_

#define MCLIB_INTERNAL_IMPL
#include "model.h"

#include "gl.h"

#include "str.h"
#include "file.h"

typedef enum model_storage_t {
  MODEL_STORAGE_NONE,
  MODEL_STORAGE_READ_ONLY,
  MODEL_STORAGE_EDITABLE
} model_storage_t;

typedef struct model_storage_arena_t {
  int x;
} model_storage_arena_t;

typedef struct model_storage_editable_t {
  double y;
} model_storage_editable_t;

typedef struct Model_Internal {
  struct _opaque_Model_t pub;

  // GL buffer indices
  union {
    uint buffers[2];
    struct {
      uint vbo; // buffer identifier for vertex data
      uint ebo; // buffer identifier for index/element data
    };
  };

  // internal storage for persistent objects
  String  name_internal;
  File    file;
  byte*   storage_data;

  // optional storage info at the end of the struct
  model_storage_t storage_type;
  union {
    model_storage_arena_t* storage_arena;
    model_storage_editable_t* storage_editable;
  };

} Model_Internal;

Model_Internal* model_new_base

#endif
