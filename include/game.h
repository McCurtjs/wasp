/*******************************************************************************
* MIT License
*
* Copyright (c) 2025 Curtis McCoy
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

#ifndef WASP_GAME_H_
#define WASP_GAME_H_

#ifndef CUSTOM_GAME_TYPE
#define CUSTOM_GAME_TYPE void
#endif

#ifndef CUSTOM_GAME_VAR
#define CUSTOM_GAME_VAR user_game
#endif

#include "vec.h"
#include "camera.h"
#include "entity.h"
#include "input.h"

typedef struct _opaque_Game_t* Game;
typedef struct _opaque_Graphics_t* Graphics;
typedef struct _opaque_ParticleSystem_t* ParticleSystem;

typedef void (*event_resize_window_fn_t)(Game game);

typedef              void (*scene_unload_fn_t)(Game game);
typedef scene_unload_fn_t (*scene_load_fn_t)(Game game);

#define con_type scene_load_fn_t
#define con_prefix scene
#include "span.h"
#undef con_type
#undef con_prefix

typedef struct scene_data_t {
  int preload;
  int loading;
  int load;
  int unload;
  int update;
  int onrender;
} scene_data_t;

typedef struct app_defaults_t {
  vec2i window;
  String title;
  CUSTOM_GAME_TYPE* CUSTOM_GAME_VAR;
} app_defaults_t;

typedef struct _opaque_Game_t {
  CUSTOM_GAME_TYPE* CUSTOM_GAME_VAR;

  // Window properties
  vec2i           CONST window;
  vec2i                 resolution;
  String          CONST title;

  index_t         CONST scene;      // index of current scene
  index_t         CONST frame;      // current frame
  float           CONST scene_time; // time since start of current scene
  float           CONST frame_time; // delta time between current and prev frames

  // systems
  Graphics        CONST graphics;
  ParticleSystem  CONST particle_system;

  // game setup
  input_t               input;
  span_scene_t          scenes;

  // reactive properties
  camera_t              camera;
  index_t               next_scene;
  bool                  should_exit;

  // settable events
  event_resize_window_fn_t on_window_resize;
}* Game;

Game game_init(int window_width, int window_height);
Game game_new(String title, vec2i window_size);
void game_delete(Game* game);

void game_set_active(Game game);
Game game_get_active(void);
void game_set_local(Game game);
Game game_get_local(void);

void game_update(Game game, float dt);
void game_render(Game game);

void* frame_alloc(index_t bytes);
void* frame_alloc_zeroed(index_t bytes);

#endif
