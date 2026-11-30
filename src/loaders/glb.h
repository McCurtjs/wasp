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

#include "view_byte.h"
#include "view_slice.h"

typedef struct model_glb_t {
  slice_t version;
  status_t status;
  slice_t error;

  view_slice_t extensions;
  view_byte_t buffer;

  Array buffer_views;
  Array accessors;
  Array meshes;
} model_glb_t;

// Resulting format can be either VF_UV_NORM or VF_UV_NORM_COLOR
model_glb_t file_load_glb(view_byte_t data);

#endif
