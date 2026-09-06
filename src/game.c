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
#include "game.h"
#undef MCLIB_INTERNAL_IMPL

#include "quat.h"
#include "light.h"
#include "graphics.h"
#include "particles.h"
#include "wasp.h"
#include "arena.h"

#define con_type struct entity_t
#define con_prefix entity
#include "slotmap.h"
#undef con_prefix
#undef con_type

#define con_type slotkey_t
#define con_prefix id
#include "array.h"
#undef con_prefix
#undef con_type

typedef struct behavior_key_t {
  slotkey_t entity_id;
  entity_update_fn_t behavior;
} behavior_key_t;

#define con_type behavior_key_t
#define con_prefix bk
#include "array.h"
#undef con_prefix
#undef con_type

typedef struct render_key_t {
  slotkey_t entity_id;
  entity_render_fn_t onrender;
} render_key_t;

#define con_type render_key_t
#define con_prefix rk
#include "array.h"
#undef con_prefix
#undef con_type

#include <stdlib.h>

////////////////////////////////////////////////////////////////////////////////
// Internal Game struct
////////////////////////////////////////////////////////////////////////////////

typedef struct Game_Internal {
  struct _opaque_Game_t pub;

  scene_unload_fn_t scene_unload;
  SlotMap_entity entities;

  Array_bk entity_actors;   // entities with attached behaviors
  Array_rk entity_render_updates; // entities with an onrender to update
  Array_id entity_updates;  // entities that have transforms to update
  Array_id entity_removals; // ids of entities to remove at end of frame

  // provides storage for per-frame allocations that don't need to be freed
  Arena frame_memory_arena;

} Game_Internal;

////////////////////////////////////////////////////////////////////////////////

#define GAME_INTERNAL                             \
  Game_Internal* game = (Game_Internal*)(_game);  \
  assert(game)                                    //

static Game _game_instance_primary = NULL;
static thread_local Game _game_instance_local = NULL;

#ifdef __WASM__
int export(canary)(int _) {
  UNUSED(_);
  slice_write = wasm_write;
  str_write("[Canary] WASM is connected!");
  return 0;
}
#endif

////////////////////////////////////////////////////////////////////////////////
// Closing and changing the game level
////////////////////////////////////////////////////////////////////////////////

static void _game_scene_close(Game_Internal* game) {
  if (game->scene_unload) {
    game->scene_unload((Game)game);
    game->scene_unload = NULL;
  }

  // Run all remaining entity ondelete functions in case they need to clear out
  //    other resources.
  // Should this be removed? We probably don't want game-related events to
  //    trigger here, like playing sounds or affecting score or the like.
  entity_t* smap_foreach(entity, game->entities) {
    if (entity->ondelete) {
      entity->ondelete((Game)game, entity);
    }
  }

  // smap_entity_clear(game->entities);
  smap_entity_free(game->entities);
  light_clear();
  arr_bk_clear(game->entity_actors);
  arr_id_clear(game->entity_updates);
  arr_id_clear(game->entity_removals);

  // Clear out instance data from the renderers
  gfx_clear_instances(game->pub.graphics);

  // Clear out emitters and instances from particle system
  ps_reset(game->pub.particle_system);

  arena_clear(game->frame_memory_arena);
}

////////////////////////////////////////////////////////////////////////////////

static void _game_scene_switch(Game_Internal* game) {

  // A value of -1 means "continue playing current scene"
  if (game->pub.next_scene < 0) {
    game->pub.next_scene = -1; // reset to -1 in case it went below
    return;
  }

  // Validate scene index is within count of available scenes
  index_t scene_count = span_scene_size(game->pub.scenes);
  if (game->pub.next_scene >= scene_count) {
    str_log("[Scene.switch] Scene index out of range: {}", game->pub.next_scene);
    game->pub.next_scene = -1;
    return;
  }

  _game_scene_close(game);

  // do this after closing the scene in case any allocated memory is referenced
  arena_clear(game->frame_memory_arena);

  // Reset camera to the default
  game->pub.camera.up = v3up;
  game->pub.camera.front = v3front;
  camera_build(&game->pub.camera);
  game->pub.scene_time = 0.0f;
  game->pub.frame_time = 0.016f;

  // Load the next scene
  scene_load_fn_t load_scene = span_scene_get(game->pub.scenes, game->pub.next_scene);
  assert(load_scene);
  game->scene_unload = load_scene((Game)game);
  game->pub.scene = game->pub.next_scene;
  game->pub.next_scene = -1;
}

////////////////////////////////////////////////////////////////////////////////
// Game initialization function
////////////////////////////////////////////////////////////////////////////////

Game export(game_init) (int x, int y) {
  app_defaults_t defaults = (app_defaults_t) {
    .window = v2i(x, y),
    .title = str_empty,
    .user_game = NULL,
  };

  wasp_init(&defaults);

#ifdef __WASM__
  defaults.window = v2i(x, y);
#endif

  Game game = game_new(defaults.title, defaults.window);
  game->user_game = defaults.user_game;
  return game;
}

////////////////////////////////////////////////////////////////////////////////

Game game_new(String title, vec2i window_size) {
  Game_Internal* ret = malloc(sizeof(Game_Internal));
  assert(ret);
  *ret = (Game_Internal){
    .pub = {
      .window = window_size,
      .resolution = window_size,
      .title = title,
      .scene = 0,
      .frame = 0,
      .scene_time = 0,
      .graphics = gfx_new(),
      .particle_system = ps_new(),
      .input = {
        .triggered = input_triggered,
        .pressed = input_pressed,
        .released = input_released,
      },
      .camera = {
        .type = CAMERA_PERSPECTIVE,
        .pos = v3origin,//v4f(0, 0, 60, 1),
        .front = v3front,
        .up = v3y,
        .perspective =
        { CAMERA_DEFAULT_FOV
        , i2aspect(window_size)
        , CAMERA_DEFAULT_NEAR
        , CAMERA_DEFAULT_FAR
        }
        //.ortho = {-6 * i2aspect(windim), 6 * i2aspect(windim), 6, -6, 0.1, 500}
      },
      .next_scene = 0,
    },
    .entities = smap_entity_new(),
    .entity_actors = arr_bk_new(),
    .entity_render_updates = arr_rk_new(),
    .entity_updates = arr_id_new(),
    .entity_removals = arr_id_new(),
    .frame_memory_arena = arena_new(),
  };

  Game p_ret = (Game)ret;

  if (!_game_instance_primary) {
    _game_instance_primary = p_ret;
  }

  if (!_game_instance_local) {
    _game_instance_local = p_ret;
  }

  camera_build(&ret->pub.camera);

  if (ret->pub.on_window_resize) {
    ret->pub.on_window_resize(p_ret);
  }

  return p_ret;
}

////////////////////////////////////////////////////////////////////////////////
// Deletes and cleans up the game
////////////////////////////////////////////////////////////////////////////////

void game_delete(Game* _game) {
  if (!_game || !*_game) return;
  Game_Internal* game = (Game_Internal*)*_game;
  _game_scene_close(game);
  smap_entity_delete(&game->entities);
  arr_bk_delete(&game->entity_actors);
  arr_id_delete(&game->entity_removals);
  arr_id_delete(&game->entity_updates);
  arena_delete(&game->frame_memory_arena);
  if (_game_instance_primary == *_game) _game_instance_primary = NULL;
  if (_game_instance_local == *_game) _game_instance_local = NULL;
  free(game);
  *_game = NULL;
}

////////////////////////////////////////////////////////////////////////////////
// Assign or get active primary or thread-local Game object
////////////////////////////////////////////////////////////////////////////////

void game_set_active(Game game) {
  _game_instance_primary = game;
}

////////////////////////////////////////////////////////////////////////////////

Game game_get_active(void) {
  assert(_game_instance_primary);
  return _game_instance_primary;
}

// Commented out for now because it's unused (mingw doesn't like that)
//static Game_Internal* game_get_active_internal(void) {
//  return (Game_Internal*)game_get_active();
//}

////////////////////////////////////////////////////////////////////////////////

void game_set_local(Game game) {
  _game_instance_local = game;
}

////////////////////////////////////////////////////////////////////////////////

Game game_get_local(void) {
  assert(_game_instance_local);
  return _game_instance_local;
}

static Game_Internal* game_get_local_internal(void) {
  return (Game_Internal*)game_get_local();
}

////////////////////////////////////////////////////////////////////////////////

static void _game_entity_remove_execute(Game_Internal* game, slotkey_t key) {
  entity_t* entity = smap_entity_ref(game->entities, key);
  if (!entity) return;

  if (entity->ondelete) {
    entity->ondelete((Game)game, entity);
  }

  // remove registrations from renderer, physics, etc queues here
  renderer_entity_unregister(entity);

  // manage the hierarchy connections
  slotkey_t parent_id = entity->parent_id;
  entity_disown(entity);
  if (entity->child_id.hash) {
    slotkey_t child_id = entity->child_id;

    do {
      Entity child = entity_ref(child_id);
      assert(child);
      child_id = child->sibling_id;
      child->parent_id = SK_NULL;
      child->sibling_id = SK_NULL;
      entity_set_parent_id(child, parent_id);
    } while (child_id.hash != entity->child_id.hash);

    entity->child_id = SK_NULL;
  }

  // remove from the primary list of game entities
  smap_entity_remove(game->entities, entity->id);
}

////////////////////////////////////////////////////////////////////////////////
// Per-entity update functions
////////////////////////////////////////////////////////////////////////////////

static void _game_entity_update_execute(Game_Internal* game, slotkey_t key) {
  Entity e = smap_entity_ref(game->entities, key);
  if (!e || !e->renderer || !e->is_dirty_renderer) return;

  if (e->render_id.hash) {
    if (!e->is_hidden) {
      renderer_entity_update(e);
    }
    else {
      renderer_entity_unregister(e);
    }
  }
  else if (!e->is_hidden) {
    renderer_entity_register(e->renderer, e);
  }
  // if there is no render id and it's hidden, no action needed

  e->is_dirty_renderer = false;
  e->is_dirty_static = false;
}

////////////////////////////////////////////////////////////////////////////////
// Per-frame call to update entity behaviors and clear input changes
////////////////////////////////////////////////////////////////////////////////

void game_update(Game _game, float dt) {
  GAME_INTERNAL;

  // If a scene change is requested, do that now
  if (game->pub.next_scene >= 0) {
    _game_scene_switch(game);
  }
  else {
    game->pub.frame_time = dt;
    game->pub.scene_time += dt;
    game->pub.frame += 1;
  }

  // Update "input" struct with active per-frame values
  input_update(&game->pub.input, game->pub.window);

  // Go through the list of "acting" entities with behaviors and update.
  // Clean up the actor list as we go by removing any stale keys or keys of
  //    entities that no longer have a behavior function.
  for (index_t i = 0; i < game->entity_actors->size; ) {
    behavior_key_t key = game->entity_actors->begin[i];
    Entity entity = smap_entity_ref(game->entities, key.entity_id);

    if (!entity || !entity->behavior || entity->behavior != key.behavior) {
      arr_bk_remove_unstable(game->entity_actors, i);
      continue;
    }

    entity->behavior(_game, entity, dt);
    ++i;
  }

  // Remove all the entities that were flagged for removal by either by their
  //    own behaviors or by another entity or system.
  // If an ondelete function causes more entities to be deleted, those entities
  //    should also be processed and removed on the same frame.
  slotkey_t* arr_foreach(key, game->entity_removals) {
    _game_entity_remove_execute(game, *key);
  }
  arr_id_clear(game->entity_removals);

  // Update values of entities flagged as having changed to reflect their
  //    current state in other systems, namely, updating the transform for
  //    rendering and converting it to view space.
  arr_foreach(key, game->entity_updates) {
    _game_entity_update_execute(game, *key);
  }
  arr_id_clear(game->entity_updates);

  // Execute the particle system simulation
  ps_update(game->pub.particle_system, dt);

  // Reset button triggers (only one frame on trigger/release)
  input_reset(&game->pub.input);

  // Reset the memory arena for the next frame
  arena_clear(game->frame_memory_arena);
}

////////////////////////////////////////////////////////////////////////////////
// Renders visible game objects
////////////////////////////////////////////////////////////////////////////////

void game_render(Game _game) {
  GAME_INTERNAL;
  game->pub.camera.projview = camera_projection_view(&game->pub.camera);
  game->pub.camera.view = camera_view(&game->pub.camera);

  for (index_t i = 0; i < game->entity_render_updates->size; ) {
    render_key_t key = game->entity_render_updates->begin[i];
    Entity entity = smap_entity_ref(game->entities, key.entity_id);

    if (!entity || !entity->onrender || entity->onrender != key.onrender) {
      arr_rk_remove_unstable(game->entity_render_updates, i);
      continue;
    }

    if (!entity->is_hidden) {
      entity->onrender(_game, entity);
    }

    ++i;
  }

  gfx_render(game->pub.graphics, _game);
}

////////////////////////////////////////////////////////////////////////////////

vec2i game_get_window_size(void) {
  Game game = game_get_active();
  return game->window;
}

////////////////////////////////////////////////////////////////////////////////

void* frame_alloc(index_t bytes) {
  Game_Internal* game = game_get_local_internal();
  return arena_alloc(game->frame_memory_arena, bytes);
}

void* frame_alloc_zeroed(index_t bytes) {
  Game_Internal* game = game_get_local_internal();
  return arena_alloc_zeroed(game->frame_memory_arena, bytes);
}

////////////////////////////////////////////////////////////////////////////////
// Entity management functions
////////////////////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////////////////////
// Adds a game entity
////////////////////////////////////////////////////////////////////////////////

static slotkey_t _entity_add(const entity_desc_t* proto, bool local_transform) {
  Game_Internal* game = game_get_local_internal();
  assert(proto);

  slotkey_t key;
  entity_t* entity = smap_entity_emplace(game->entities, &key);

  quat rotation;
  if (memcmp(&proto->rot, &q4zero, sizeof(quat)) == 0) rotation = q4identity;
  else rotation = proto->rot;

  float scale = proto->scale ? proto->scale : 1.0f;
  //vec4b tint = proto->use_tint ? proto->tint : b4white;

  // Get the name of the new object from the prototype (multiple options)
  assert(!proto->name_str || proto->name.size == 0);
  String name = str_empty;
  if (proto->name_str) {
    name = proto->name_str;
  }
  else if (proto->name.size) {
    assert(slice_is_valid(proto->name));
    name = str_copy(proto->name);
  }

  *entity = (entity_t) {
    .id = key,
    .parent_id = SK_NULL,
    .child_id = SK_NULL,
    .sibling_id = SK_NULL,
    .user_id = proto->user_id,
    .name = name,
    .create_time = game->pub.scene_time,
    .create_frame = game->pub.frame,
    .rot = rotation,
    .pos = proto->pos,
    .scale = scale,
    .rot_local = rotation,
    .pos_local = proto->pos,
    .scale_local = scale,
    .renderer = proto->renderer,
    .render_id = SK_NULL,
    .model = proto->model,
    .material = proto->material,
    .material_index = proto->material_index,
    .tint = proto->tint.w ? proto->tint : b4white,
    .is_hidden = proto->is_hidden,
    .is_static = proto->is_static,
    .behavior = proto->behavior,
    .onrender = proto->onrender,
    .oncreate = proto->oncreate,
    .ondelete = proto->ondelete,
  };

  entity->name = proto->name.begin ? str_copy(proto->name) : str_empty;
  entity->id = key;

  // Manage object hierarchy
  if (proto->parent_id.hash) {
    Entity parent = entity_ref(proto->parent_id);
    assert(parent);
    entity->parent_id = proto->parent_id;

    // Wire up hierarchy as applicable (only parent is explicitly provided)
    Entity sibling;
    if (parent->child_id.hash && (sibling = entity_ref(parent->child_id))) {
      entity->sibling_id = sibling->sibling_id;
      sibling->sibling_id = entity->id;
    }
    else {
      entity->sibling_id = entity->id;
      parent->child_id = entity->id;
    }

    if (local_transform) {
      vec3 pos_relative = v3rotate(entity->pos_local, parent->rot);
      entity->pos = v3add(parent->pos, pos_relative);
      entity->rot = q4mul(parent->rot, entity->rot_local);
      entity->scale = parent->scale * entity->scale_local;
    }
    else {
      // Update local transform to be relative to parent's global transform
      vec3 relative_offset = v3sub(entity->pos, parent->pos);
      quat parent_inverse_rotation = q4inv(parent->rot);
      entity->pos_local = v3rotate(relative_offset, parent_inverse_rotation);
      entity->rot_local = q4mul(entity->rot, parent_inverse_rotation);
      entity->scale_local = entity->scale / parent->scale;
    }
  }

  // Register new entity's behavior function if it has one
  if (entity->behavior) {
    behavior_key_t bkey = { .entity_id = key, .behavior = entity->behavior };
    arr_bk_push_back(game->entity_actors, bkey);
  }

  // Register a new entity's onrender function if it has one
  if (entity->onrender) {
    render_key_t rkey = { .entity_id = key, .onrender = entity->onrender };
    arr_rk_push_back(game->entity_render_updates, rkey);
  }

  // Register it with a renderer if it has one
  if (entity->renderer) {
    renderer_entity_register(entity->renderer, entity);

    //entity_set_tint(entity, entity->tint);
    //entity_set_material_index(entity, proto->material_index);
  }

  // Run on-create callback
  if (entity->oncreate) {
    entity->oncreate((Game)game, entity);
  }

  return key;
}

slotkey_t entity_add(const entity_desc_t* entity) {
  return _entity_add(entity, false);
}

slotkey_t entity_add_local(const entity_desc_t* entity) {
  return _entity_add(entity, true);
}

////////////////////////////////////////////////////////////////////////////////
// Don't delete entities right away, flag them for removal after updates.
////////////////////////////////////////////////////////////////////////////////

void entity_remove(slotkey_t id) {
  Game_Internal* game = game_get_local_internal();
  arr_id_push_back(game->entity_removals, id);
}

////////////////////////////////////////////////////////////////////////////////

index_t entity_count(void) {
  Game_Internal* game = game_get_local_internal();
  return game->entities ? game->entities->size : 0;
}

////////////////////////////////////////////////////////////////////////////////

entity_t* entity_next(slotkey_t* entity_id) {
  Game_Internal* game = game_get_local_internal();
  return smap_next((SlotMap)game->entities, entity_id);
}

////////////////////////////////////////////////////////////////////////////////

entity_t* entity_ref(slotkey_t id) {
  Game_Internal* game = game_get_local_internal();
  return smap_entity_ref(game->entities, id);
}

////////////////////////////////////////////////////////////////////////////////
// Setters for entity properties
////////////////////////////////////////////////////////////////////////////////

static void _entity_deparent(Entity entity) {
  Entity parent = entity_ref(entity->parent_id);
  assert(parent);
  if (entity->sibling_id.hash == entity->id.hash) {
    assert(parent->child_id.hash == entity->id.hash);
    parent->child_id = SK_NULL;
  }
  else if (entity->sibling_id.hash) {
    Entity sibling = entity;
    do {
      sibling = entity_ref(sibling->sibling_id);
    } while (sibling->sibling_id.hash != entity->id.hash);
    sibling->sibling_id = entity->sibling_id;
    if (parent->child_id.hash == entity->id.hash) {
      parent->child_id = sibling->id;
    }
  }
}

void entity_set_parent(Entity entity, Entity new_parent) {
  assert(entity);
  assert(new_parent);
  if (entity->parent_id.hash == new_parent->id.hash) return;
  if (!new_parent) {
    entity_disown(entity);
    return;
  }

  vec3 relative_offset = v3sub(entity->pos, new_parent->pos);
  quat parent_inv_rot = q4inv(new_parent->rot);
  entity->pos_local = v3rotate(relative_offset, parent_inv_rot);
  entity->rot_local = q4mul(entity->rot, parent_inv_rot);
  entity->scale_local = entity->scale / new_parent->scale;
  entity->parent_id = new_parent->id;

  if (entity->parent_id.hash) {
    _entity_deparent(entity);
  }

  if (new_parent->child_id.hash) {
    Entity new_sibling = entity_ref(new_parent->child_id);
    assert(new_sibling);
    entity->sibling_id = new_sibling->sibling_id;
    new_sibling->sibling_id = entity->id;
  }
  else {
    new_parent->child_id = entity->id;
    entity->sibling_id = entity->id;
  }
}

void entity_set_parent_id(Entity entity, slotkey_t new_parent_id) {
  Entity new_parent = entity_ref(new_parent_id);
  entity_set_parent(entity, new_parent);
}

void entity_disown(Entity entity) {
  assert(entity);
  if (!entity->parent_id.hash) return;
  _entity_deparent(entity);
  entity->transform_local = entity->transform;
  entity->parent_id = SK_NULL;
  entity->sibling_id = SK_NULL;
}

void entity_set_behavior(Entity entity, entity_update_fn_t behavior) {
  assert(entity);
  if (entity->behavior == behavior) return;
  entity->behavior = behavior;
  if (!behavior) return;
  Game_Internal* game = game_get_local_internal();
  behavior_key_t key = { .entity_id = entity->id, behavior };
  arr_bk_push_back(game->entity_actors, key);
}

void entity_set_onrender(Entity entity, entity_render_fn_t onrender) {
  assert(entity);
  if (entity->onrender == onrender) return;
  entity->onrender = onrender;
  if (!onrender) return;
  Game_Internal* game = game_get_local_internal();
  render_key_t key = { .entity_id = entity->id, onrender };
  arr_rk_push_back(game->entity_render_updates, key);
}

////////////////////////////////////////////////////////////////////////////////

mat4 entity_transform(Entity entity) {
  assert(entity);
  return m4trs(entity->pos, entity->rot, entity->scale);
}

////////////////////////////////////////////////////////////////////////////////

static void _entity_set_dirty(Entity entity) {
  if (!entity->is_dirty_renderer) {
    Game_Internal* game = game_get_local_internal();
    entity->is_dirty_renderer = true;
    arr_id_add_back(game->entity_updates, entity->id);
  }
}

void entity_set_renderer(Entity entity, renderer_t* renderer) {
  assert(entity);
  if (!renderer) {
    renderer_entity_unregister(entity);
  }
  else {
    renderer_entity_register(renderer, entity);
  }
}

void entity_set_hidden(Entity entity, bool is_hidden) {
  assert(entity);
  if (entity->is_hidden == is_hidden) return;
  entity->is_hidden = is_hidden;
  _entity_set_dirty(entity);
}

void entity_set_static(Entity entity, bool is_static) {
  assert(entity);
  if (entity->is_static == is_static) return;
  // if the value is changed multiple times, make sure the "dirty" flag always
  //    represents whether or not it's actually different from before. This is
  //    important because we need to know the previous flag in order to index
  //    into the correct render group table. This operation has to be handled
  //    in the user-provided callbacks.
  entity->is_static = is_static;
  entity->is_dirty_static = !entity->is_dirty_static;
  _entity_set_dirty(entity);
}

void entity_set_model(Entity entity, Model model) {
  assert(entity);
  assert(model);
  if (model == entity->model) return;

  if (entity->renderer) {
    renderer_entity_unregister(entity);
    entity->model = model;
    renderer_entity_register(entity->renderer, entity);
  }
  else {
    entity->model = model;
  }
}

void entity_set_material(Entity entity, Material material) {
  assert(entity);
  assert(material);
  if (material == entity->material) return;

  if (entity->renderer) {
    renderer_entity_unregister(entity);
    entity->material = material;
    renderer_entity_register(entity->renderer, entity);

    if (entity->material_index >= material->layers) {
      entity->material_index = material->layers - 1;
      assert(entity->material_index >= 0);
    }
  }
  else {
    entity->material = material;
  }
}

////////////////////////////////////////////////////////////////////////////////

void entity_set_material_index(Entity entity, index_t index) {
  assert(entity);
  assert(index >= 0);
  assert(entity->material);
  assert(index < entity->material->layers);
  if (entity->material_index == index) return;
  entity->material_index = index;
  _entity_set_dirty(entity);
}

void entity_set_tint(Entity entity, color4b tint) {
  assert(entity);
  if (entity->tint.value == tint.value) return;
  entity->tint = tint;
  _entity_set_dirty(entity);
}

////////////////////////////////////////////////////////////////////////////////

static void _entity_transform_propagate(Entity entity) {
  if (!entity->child_id.hash) return;

  slotkey_t child_id = entity->child_id;
  loop {
    Entity child = entity_ref(child_id);
    assert(child);

    child->pos = v3add(entity->pos, v3rotate(child->pos_local, entity->rot));
    child->rot = q4mul(entity->rot, child->rot_local);
    child->scale = entity->scale * child->scale_local;
    _entity_set_dirty(child);

    _entity_transform_propagate(child);
    child_id = child->sibling_id;
    until(child_id.hash == entity->child_id.hash);
  }
}

void entity_set_position(Entity entity, vec3 new_pos) {
  assert(entity);
  if (v3eq(entity->pos, new_pos)) return;
  entity->pos = new_pos;
  _entity_set_dirty(entity);

  if (!entity->parent_id.hash) {
    entity->pos_local = entity->pos;
    //entity->transform_local = entity->transform;
  }
  else {
    Entity parent = entity_ref(entity->parent_id);
    assert(parent);
    vec3 relative_offset = v3sub(new_pos, parent->pos);
    entity->pos_local = v3rotate(relative_offset, q4inv(parent->rot));
  }

  _entity_transform_propagate(entity);
}

void entity_set_rotation(Entity entity, quat new_rotation) {
  assert(entity);
  if (q4eq(entity->rot, new_rotation)) return;
  entity->rot = new_rotation;
  _entity_set_dirty(entity);

  if (!entity->parent_id.hash) {
    entity->rot_local = entity->rot;
    entity->transform_local = entity->transform;
  }
  else {
    Entity parent = entity_ref(entity->parent_id);
    assert(parent);
    entity->rot_local = q4mul(new_rotation, q4inv(parent->rot));
  }

  _entity_transform_propagate(entity);
}

void entity_set_rotation_a(Entity entity, vec3 axis, float angle) {
  entity_set_rotation(entity, q4axang(axis, angle));
}

void entity_set_scale(Entity entity, float new_scale) {
  assert(entity);
  if (entity->scale == new_scale) return;
  entity->scale = new_scale;
  _entity_set_dirty(entity);

  if (!entity->parent_id.hash) {
    entity->scale_local = entity->scale;
  }
  else {
    Entity parent = entity_ref(entity->parent_id);
    assert(parent);
    entity->scale_local = entity->scale / parent->scale;
  }

  _entity_transform_propagate(entity);
}

void entity_teleport(Entity entity, vec3 new_pos, quat new_rotation) {
  assert(entity);
  if (v3eq(entity->pos, new_pos) && q4eq(entity->rot, new_rotation)) return;
  entity->pos = new_pos;
  entity->rot = new_rotation;
  _entity_set_dirty(entity);

  if (!entity->parent_id.hash) {
    entity->transform_local = entity->transform;
  }
  else {
    Entity parent = entity_ref(entity->parent_id);
    assert(parent);
    vec3 relative_offset = v3sub(new_pos, parent->pos);
    entity->pos_local = v3rotate(relative_offset, q4inv(parent->rot));
    entity->rot_local = q4mul(new_rotation, q4inv(parent->rot));
  }

  _entity_transform_propagate(entity);
}

void entity_teleport_a(Entity entity, vec3 new_pos, vec3 axis, float angle) {
  entity_teleport(entity, new_pos, q4axang(axis, angle));
}

void entity_translate(Entity entity, vec3 dir) {
  entity_set_position(entity, v3add(entity->pos, dir));
}

void entity_rotate(Entity entity, quat rotation) {
  entity_set_rotation(entity, q4norm(q4mul(entity->rot, rotation)));
}

void entity_rotate_a(Entity entity, vec3 axis, float angle) {
  entity_set_rotation(entity, q4norm(q4mul(entity->rot, q4axang(axis, angle))));
}

////////////////////////////////////////////////////////////////////////////////

void entity_set_local_position(Entity entity, vec3 new_pos) {
  assert(entity);
  if (v3eq(entity->pos_local, new_pos)) return;
  entity->pos_local = new_pos;
  _entity_set_dirty(entity);

  if (!entity->parent_id.hash) {
    entity->pos = entity->pos_local;
  }
  else {
    Entity parent = entity_ref(entity->parent_id);
    assert(parent);
    entity->pos = v3add(parent->pos, v3rotate(entity->pos_local, parent->rot));
  }

  _entity_transform_propagate(entity);
}

void entity_set_local_rotation(Entity entity, quat new_rotation) {
  assert(entity);
  if (q4eq(entity->rot_local, new_rotation)) return;
  entity->rot_local = new_rotation;
  _entity_set_dirty(entity);

  if (!entity->parent_id.hash) {
    entity->rot = entity->rot_local;
  }
  else {
    Entity parent = entity_ref(entity->parent_id);
    assert(parent);
    entity->rot = q4mul(parent->rot, entity->rot_local);
  }

  _entity_transform_propagate(entity);
}

void entity_set_local_rotation_a(Entity entity, vec3 axis, float angle) {
  entity_set_local_rotation(entity, q4axang(axis, angle));
}

void entity_set_local_scale(Entity entity, float new_scale) {
  assert(entity);
  if (entity->scale_local == new_scale) return;
  entity->scale_local = new_scale;
  _entity_set_dirty(entity);

  if (!entity->parent_id.hash) {
    entity->scale = entity->scale_local;
  }
  else {
    Entity parent = entity_ref(entity->parent_id);
    assert(parent);
    entity->scale = entity->scale_local * parent->scale;
  }

  _entity_transform_propagate(entity);
}

void entity_teleport_local(Entity entity, vec3 pos, quat rotation) {
  assert(entity);
  if (v3eq(entity->pos_local, pos) && q4eq(entity->rot_local, rotation)) return;
  entity->pos_local = pos;
  entity->rot_local = rotation;
  _entity_set_dirty(entity);

  if (!entity->parent_id.hash) {
    entity->pos = entity->pos_local;
    entity->rot = entity->rot_local;
  }
  else {
    Entity parent = entity_ref(entity->parent_id);
    assert(parent);
    entity->pos = v3add(parent->pos, v3rotate(entity->pos_local, parent->rot));
    entity->rot = q4mul(parent->rot, entity->rot_local);
  }

  _entity_transform_propagate(entity);
}

void entity_teleport_local_a(Entity entity, vec3 pos, vec3 axis, float angle) {
  entity_teleport_local(entity, pos, q4axang(axis, angle));
}

void entity_translate_local(Entity entity, vec3 dir) {
  entity_set_local_position(entity, v3add(entity->pos_local, dir));
}

void entity_rotate_local(Entity entity, quat rotation) {
  entity_set_local_rotation(entity, q4norm(q4mul(entity->rot_local, rotation)));
}

void entity_rotate_local_a(Entity entity, vec3 axis, float angle) {
  quat rotation = q4axang(axis, angle);
  entity_set_local_rotation(entity, q4norm(q4mul(entity->rot, rotation)));
}
