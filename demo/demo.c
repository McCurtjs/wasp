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

#include "demo.h"
#include "wasp.h"

#include "SDL3/SDL.h"
#include "gl.h"

#include "graphics.h"
#include "renderer.h"

#ifdef __clang__
# pragma clang diagnostic ignored "-Wconstant-logical-operand"
#endif

static demo_t demo;

static renderer_t _renderer_basic = {
  .name = "Basic",
};
renderer_t* renderer_basic = &_renderer_basic;

static renderer_t _renderer_pbr = {
  .name = "PBR",
  .entity_register    = renderer_callback_entity_register,
  .entity_update      = renderer_callback_entity_update,
  .entity_unregister  = renderer_callback_entity_unregister,
  .entity_attributes  = renderer_callback_entity_attributes,
  .instance_update    = renderer_callback_instance_update,
  .render             = renderer_callback_render,
};
renderer_t* renderer_pbr = &_renderer_pbr;

static renderer_t _renderer_particles = {
  .name = "particles",
  .render = renderer_callback_render_particles
};

static renderer_t* renderers[] =
{ &_renderer_basic
, &_renderer_pbr
, &_renderer_particles
};

////////////////////////////////////////////////////////////////////////////////
// Mapping of keys to actions
////////////////////////////////////////////////////////////////////////////////

static keybind_t input_map[] = {
  { .name = IN_CLOSE, .key = SDLK_F4 },
  { .name = IN_JUMP, .key = 'w' },
  { .name = IN_LEFT, .key = 'a' },
  { .name = IN_DOWN, .key = 's' },
  { .name = IN_RIGHT, .key = 'd' },
  { .name = IN_KICK, .key = SDLK_LEFT },
  { .name = IN_SNAP_LIGHT, .key = 'r' },
  { .name = IN_CLICK, .button = SDL_BUTTON_LEFT, .type = BT_MOUSE },
  { .name = IN_CREATE_OBJECT, .button = SDL_BUTTON_LEFT, .type = BT_MOUSE },
  { .name = IN_DELETE_OBJECT, .key = SDLK_DELETE },
  { .name = IN_CLICK_MOVE, .button = SDL_BUTTON_RIGHT, .type = BT_MOUSE },
  { .name = IN_ROTATE_LIGHT, .key = 'e' },
  { .name = IN_CAM_DRAG, .key = SDL_BUTTON_RIGHT, .type = BT_MOUSE },
  { .name = IN_CAM_DRAG, .key = 'o' },
  { .name = IN_CAM_ROTATE, .key = SDL_BUTTON_MIDDLE, .type = BT_MOUSE },
  { .name = IN_CAM_ROTATE, .key = 'i' },
  { .name = IN_CAM_CENTER, .key = 'c' },
  { .name = IN_SHIFT, .key = 16 },
  { .name = IN_RELOAD, .key = 'p' },
  { .name = IN_LEVEL_1, .key = '1' },
  { .name = IN_LEVEL_2, .key = '2' },
  { .name = IN_LEVEL_3, .key = '3' },
  { .name = IN_LEVEL_4, .key = '4' },
  { .name = IN_TOGGLE_SHADER, .key = 'm' },
  { .name = IN_TOGGLE_GRID, .key = 'g' },
  { .name = IN_TOGGLE_LOCK, .key = SDLK_ESCAPE },
  { .name = IN_TOGGLE_UI, .key = SDLK_F2 },
  { .name = IN_INCREASE, .key = SDLK_UP },
  { .name = IN_DECREASE, .key = SDLK_DOWN },
  { .name = IN_INCREASE_FAST, .key = SDLK_PAGEUP },
  { .name = IN_DECREASE_FAST, .key = SDLK_PAGEDOWN },
  { .name = IN_DESELECT, .key = SDLK_ESCAPE },
  { .name = IN_JUMP, .type = BT_TOUCH, 
    .touch = &(touch_button_t) { .pos = svNzero, .radius = 0.1f}
  },
};

static touch_t touch_fingers[10];

static scene_load_fn_t demo_scenes[] =
{ scene_load_gears
, scene_load_wizard
, scene_load_monument
, scene_load_buddies
};

////////////////////////////////////////////////////////////////////////////////
// Pre-initializer to set window size and title
////////////////////////////////////////////////////////////////////////////////

//static void _slice_write_disable(slice_t str) {
//  UNUSED(str);
//}

void wasp_init(app_defaults_t* game) {
  game->window = v2i(1024, 768);
  game->title = str_copy("WASP Demo");

  demo = (demo_t) {
    .target = v3origin,
    .light_pos = v3f(4, 3, 5),
    .monument_extent = 10,
    .monument_size = 200,
  };

  game->demo = &demo;
}

////////////////////////////////////////////////////////////////////////////////
// Callback to update demo-specific render target size when window size changes
////////////////////////////////////////////////////////////////////////////////

void demo_callback_window_resize(Game game) {
  rt_resize(demo.render_target, game->resolution);
  rt_resize(demo.render_target_scaled, game->resolution);
}

////////////////////////////////////////////////////////////////////////////////
// Spinny cube to show while loading
////////////////////////////////////////////////////////////////////////////////

static void cheesy_loading_animation(Game game, float dt) {
  static float cubespin = 0;

  rt_bind_default();

  mat4 projview = camera_projection_view(&game->camera);

  shader_bind(demo.shaders.loading);
  int loc_pvm = shader_uniform_loc(demo.shaders.loading, "in_pvm_matrix");

  mat4 model = m4translation(v3f(0, 0, -3));
  model = m4mul(model, m4rotation(v3norm(v3f(1.f, 1.5f, -.7f)), cubespin));
  model = m4mul(model, m4rotation(v3norm(v3f(-4.f, 1.5f, 1.f)), cubespin / 3.6f));

  glUniformMatrix4fv(loc_pvm, 1, 0, m4mul(projview, model).f);
  model_render(demo.models.color_cube);
  cubespin += 2 * dt;

  GLenum err = glGetError();
  if (err) {
    str_log("[Demo.load_anim] Error: 0x{!x}", err);
  }
}

////////////////////////////////////////////////////////////////////////////////
// Game loader - start async loading and set up basic game parameters
////////////////////////////////////////////////////////////////////////////////

#ifdef far
# undef far // why does windows define "far", lol
#endif

bool wasp_load(Game game) {
  UNUSED(game);

  // Load images/materials
  //////////////////////////////////////////////////////////////////////////////

  /*
  slice_t _tex_names[] = {
    S("grass_green"),
    S("grass_rocky"),
    S("ground_ferns"),
    S("brass2"),
    S("rusty"),
    S("lava"),
    S("lava2"),
    S("tiles")
  };

  span_slice_t tex_names = span_slice(_tex_names, ARRAY_COUNT(_tex_names));

  demo.materials.atlas = mat_new(S("atlas"), mat_params_pbr);
  mat_load_multi_async(demo.materials.atlas, tex_names.view);

  /*/
  demo.materials.atlas =
    mat_new_atlas(S("test_sprites.png"), mat_params_diffuse, v2i(4, 4));
  demo.materials.atlas->weight_roughness = 0.3f;
  demo.materials.atlas->weight_metalness = 1.0f;
  //*/

  demo.materials.cards =
    mat_new_atlas(S("cards.jpg"), mat_params_diffuse, v2i(4, 4));
  demo.materials.cards->weight_roughness = 1.0f;

  /*
  Image save_test = img_load_async(S("./res/textures/rustediron2_r.jpg"));
  Image save_tes2 = img_load_async(S("./res/textures/rustediron2_m.jpg"));
  //img_set_channels(&save_test, 1);
  Image save_out = img_pack_channels(save_test, save_tes2, NULL);
  img_save_as(save_out, S("./res/textures/rustediron2_packtest.jpg"));
  img_delete(&save_test);
  img_delete(&save_tes2);
  img_delete(&save_out);
  //*/



  demo.materials.grass = mat_new(S("grass_rocky.jpg"), mat_params_norm_rough);
  demo.materials.grass->weight_roughness = 1.0f;

  demo.materials.crate = mat_new(S("crate.jpg"), mat_params_diffuse);
  demo.materials.crate->weight_roughness = 1.0f;

  demo.materials.tiles = mat_new(S("tiles.jpg"), mat_params_diffuse);

  demo.materials.sands = mat_new(S("brass2.jpg"), mat_params_norm);
  demo.materials.sands->weight_roughness = 1.0f;

  demo.materials.mudds = mat_new(S("rustediron2.jpg"), mat_params_pbr);
  demo.materials.mudds->weight_metalness = 1.0f;

  demo.materials.renderite = mat_new(S("renderite.jpg"), mat_params_none);
  demo.materials.renderite->weight_roughness = 0.2f;
  demo.materials.renderite->weight_metalness = 0.8f;

  // Load shaders
  //////////////////////////////////////////////////////////////////////////////

  demo.shaders.loading =
    shader_new_from_default(S("basic"));
  demo.shaders.basic =
    shader_new_from_files(S("deferred"), S("basic_vert"), S("basic_gbuf"));
  demo.shaders.pass =
    shader_new_from_default(S("quad"));
  demo.shaders.frame =
    shader_new_from_files(S("frame"), S("quad_vert"), S("pbr_light"));
  demo.shaders.warhol =
    shader_new_from_files(S("warhol"), S("quad_vert"), S("warhol"));
  demo.shaders.light =
    shader_new_from_files(S("light"), S("static_gbuf"), S("pbr_gbuf"));
  demo.shaders.light_inst =
    shader_new_from_files(S("light_inst"), S("static_gbuf_inst"), S("pbr_gbuf"));
  demo.shaders.light_inst->attrib_format = AF_MATERIAL_TINT;

  // Load models...
  //////////////////////////////////////////////////////////////////////////////

  demo.models.gear = model_new_load_obj(S("./res/models/gear.obj"));
  demo.models.card = model_new_load_obj(S("./res/models/card.obj"));
  demo.models.color_cube = model_new_primitive(MODEL_CUBE_COLOR);
  demo.models.box = model_new_primitive(MODEL_CUBE);
  demo.models.frame = model_new_primitive(MODEL_FRAME);
  demo.models.grid = model_new_grid_default(100);
  demo.models.gizmo = model_new_grid_default(0);

  Model glb_test = model_new_load_glb(S("./res/models/building-watermill.glb"));

  // Assign static sets of game params
  //////////////////////////////////////////////////////////////////////////////

  game->camera.perspective.far = 10000.0f;
  game->on_window_resize = demo_callback_window_resize;

  game->demo->render_target = rt_new(
    F_DEPTH_32, TF_RGB_8, TF_RG_16, TF_RGB_10_A_2, TF_R_32
  );
  game->demo->render_target->clear_color = v3f(0.f, 0.f, 0.8f);
  game->demo->render_target_scaled = rt_new(F_DEPTH_NONE, TF_RGB_8);

  rt_build(game->demo->render_target, game->window);
  rt_build(game->demo->render_target_scaled, game->resolution);

  _renderer_pbr.render_target = demo.render_target;
  _renderer_particles.render_target = demo.render_target;

  // Set params for PBR render group
  _renderer_pbr.shader = game->demo->shaders.light_inst;
  _renderer_pbr.groups = map_rg_new();

  game->input.keymap = span_keymap(input_map, ARRAY_COUNT(input_map));
  game->input.touch.fingers = span_fingers(touch_fingers, ARRAY_COUNT(touch_fingers));
  game->scenes = span_scene(demo_scenes, ARRAY_COUNT(demo_scenes));
  game->graphics->renderers = span_renderer(renderers, ARRAY_COUNT(renderers));

  str_write("[Demo.Load] Loading complete!");

  return true;
}

////////////////////////////////////////////////////////////////////////////////
// Game per-frame update
////////////////////////////////////////////////////////////////////////////////

bool wasp_update(Game game, float dt) {
  if (wasp_await_count())
    cheesy_loading_animation(game, dt);
  else
    game_update(game, dt);
  return true;
}

////////////////////////////////////////////////////////////////////////////////
// Game rendering after update
////////////////////////////////////////////////////////////////////////////////

#include "light.h"

#include <stdlib.h>
#include <string.h>

void wasp_render(Game game) {
  if (wasp_await_count()) return;

  rt_bind_clear(demo.render_target);
  game_render(game);

  if (i2eq(game->resolution, game->window)) {
    rt_bind_clear_default();
  }
  else {
    rt_bind_clear(game->demo->render_target_scaled);
  }

  Shader shader = demo.shaders.frame;
  if (demo.active_shader == 1) {
    shader = demo.shaders.warhol;
  }

  Texture lights = tex_from_lights();
  shader_bind(shader);
  int tex_sampler = shader_uniform_loc(shader, "samp_tex");
  int norm_sampler = shader_uniform_loc(shader, "samp_norm");
  int prop_sampler = shader_uniform_loc(shader, "samp_prop");
  int depth_sampler = shader_uniform_loc(shader, "samp_depth");
  int light_sampler = shader_uniform_loc(shader, "samp_light");
  int loc_invproj = shader_uniform_loc(shader, "in_proj_inverse");
  tex_apply(demo.render_target->textures[0], 0, tex_sampler);
  tex_apply(demo.render_target->textures[1], 1, norm_sampler);
  tex_apply(demo.render_target->textures[2], 2, prop_sampler);
  tex_apply(demo.render_target->textures[3], 3, depth_sampler);
  tex_apply(lights, 4, light_sampler);
  glUniformMatrix4fv(loc_invproj, 1, 0, m4inverse(game->camera.projection).f);

  model_render(demo.models.frame);

  if (!i2eq(game->resolution, game->window)) {
    rt_bind_clear_default();
    shader_bind(demo.shaders.pass);
    int frame_sampler = shader_uniform_loc(demo.shaders.pass, "samp_frame");
    tex_apply(demo.render_target_scaled->textures[0], 0, frame_sampler);
    model_render(demo.models.frame);
  }

  tex_delete(&lights);
}
