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

#include "graphics.h"
#include "light.h"
#include "input.h"
#include "utility.h"

typedef struct tile_t {
  slotkey_t entity_id;
  float vel_y;
  color4b color;
  bool open;
} tile_t;

typedef struct unit_t {
  slotkey_t entity_id;
  vec2i pos;
} unit_t;

#define con_type tile_t
#define con_prefix tile
#include "slotmap.h"
#undef con_type
#undef con_prefix

#define con_type unit_t
#define con_prefix unit
#include "slotmap.h"
#undef con_type
#undef con_prefix

#define con_type slotkey_t
#define key_type vec2i
#define con_prefix vsk
#include "map.h"
#undef con_prefix
#undef key_type
#undef con_type

#define con_type slotkey_t
#define con_prefix sk
#include "array.h"
#undef con_type
#undef con_prefix

SlotMap_tile tiles = NULL;
HMap_vsk tile_map = NULL;
index_t tiles_settled = 0;

SlotMap_unit units = NULL;
HMap_vsk unit_map = NULL;

Array_sk cards = NULL;

slotkey_t selected_tile = { 0 };

vec2i selector = { 0 };

#include <math.h>

#define TILE_SCALE 0.9f

void _behavior_camera_test(Game game, entity_t* e, float dt);

static vec2i pos2key(vec3 pos) {
  return v2iv(v2add(v32xz(pos), v2f(0.5f, 0.5f)));
}

static Entity pos2ety(vec3 pos) {
  vec2i ipos = pos2key(pos);
  slotkey_t tile_id = map_vsk_get_or_default(tile_map, ipos, SK_NULL);
  tile_t* tile = smap_tile_ref(tiles, tile_id);
  if (!tile) return NULL;
  return entity_ref(tile->entity_id);
}

void _behavior_tile_selector(Game game, Entity _selector, float dt) {
  UNUSED(dt);
  UNUSED(_selector);
  UNUSED(game);

  if (tiles_settled < tiles->size) return;

  vec3 ray = camera_ray(&game->camera, game->input.mouse.pos);
  float t;

  if (!v3ray_plane(game->camera.pos, ray, v3origin, v3up, &t)) return;

  vec3 point = v3add(game->camera.pos, v3scale(ray, t));
  selector = pos2key(point);

  slotkey_t tile_id = map_vsk_get_or_default(tile_map, selector, SK_NULL);
  if (tile_id.hash && tile_id.hash != selected_tile.hash) {

    Entity e = entity_ref(selected_tile);
    if (e) {
      tile_t* tile = smap_tile_ref(tiles, e->user_id);
      entity_set_tint(e, tile->color);
    }

    tile_t* tile = smap_tile_ref(tiles, tile_id);
    if (tile->open) {
      e = entity_ref(tile->entity_id);
      entity_set_tint(e, b4blue);
      selected_tile = e->id;
    }
  }
}

void _behavior_tile(Game game, Entity e, float dt) {
  UNUSED(game);
  UNUSED(dt);
  tile_t* tile = smap_tile_ref(tiles, e->user_id);

  if (e->id.hash == selected_tile.hash) {
    entity_set_tint(e, b4blue);

    if (input_triggered(IN_CLICK)) {
      tile->color = b4black;
      tile->open = false;
    }
  }
  else {
    entity_set_tint(e, tile->color);
  }
}

void _behavior_tile_entry(Game game, Entity e, float dt) {
  UNUSED(game);
  const float settle_height = -(TILE_SCALE / 2.f);

  tile_t* tile = smap_tile_ref(tiles, e->user_id);
  assert(tile);

  entity_translate(e, v3f(0, tile->vel_y * dt * 2.f, 0));
  tile->vel_y -= 9.8f * dt * 2.f;

  if (tile->vel_y < 0 && e->pos.y <= settle_height) {
    // tile should settle at -1/2 so the top of the platform is at y = 0
    vec3 new_pos = e->pos;
    new_pos.y = settle_height;
    entity_set_position(e, new_pos);
    entity_set_behavior(e, _behavior_tile);
    ++tiles_settled;
  }
}

void _behavior_unit(Game game, Entity e, float dt) {
  UNUSED(game);
  UNUSED(dt);
  unit_t* unit = smap_unit_ref(units, e->user_id);


}

void _unload_buddies(Game game) {
  UNUSED(game);
  smap_tile_delete(&tiles);
  smap_unit_delete(&units);
  map_vsk_delete(&tile_map);
  map_vsk_delete(&unit_map);
}

scene_unload_fn_t scene_load_buddies(Game game) {
  demo_t* demo = game->demo;

  tiles = smap_tile_new();
  tile_map = map_vsk_new();
  units = smap_unit_new();
  unit_map = map_vsk_new();
  selected_tile = SK_NULL;
  tiles_settled = 0;

  game->camera.pos = v3f(4.5f, 8, 4.5f);
  game->camera.front = v3front;
  game->demo->target = v3f(0.5f, 0, 0.5f);
  camera_look_at(&game->camera, game->demo->target);

  light_add((light_t) {
    .intensity = 2000.f,
      .color = c4white.rgb,
      .pos = v3f(-10, 12, 5),
  });

  light_add((light_t) {
    .intensity = 100.f,
      .color = v3f(1, 1, 0.9f),
      .pos = game->camera.pos,
  });

  gfx_set_vsync(true);

  entity_add(&(entity_desc_t) {
    .name = S("Grid"),
    .model = demo->models.grid,
    .onrender = render_debug,
    .behavior = behavior_grid_toggle,
  });

  // Camera Controller
  entity_add(&(entity_desc_t) {
    .name = S("Camera controller"),
    .behavior = _behavior_camera_test,
  });

  /*
  // Tile selection logic
  slotkey_t board_id = entity_add(&(entity_desc_t) {
    .name = S("Game Board"),
    .behavior = _behavior_tile_selector,
  });

  // Tile map/chess board
  for (index_t j = 0; j < 8; ++j) {
    for (index_t i = 0; i < 8; ++i) {
      vec3 pos = v3f((float)(i - 4), 0.f, (float)(j - 4));
      float dist = v3dist(pos, v3f(5,0,5));
      pos.y = -2.f - dist / 4.f;
      pos.y += frand() / 4.f;

      color4b color = (i + j) % 2 ? b4gray : b4white;

      slotkey_t tile_slot;
      tile_t* tile_data = smap_tile_emplace(tiles, &tile_slot);

      vec2i key = v2i((int)pos.x, (int)pos.z);
      map_vsk_add(tile_map, key, tile_slot);

      slotkey_t entity_id = entity_add(&(entity_desc_t) {
        .name = S("tile"),
        .parent_id = board_id,
        .user_id = tile_slot,
        .model = demo->models.box,
        .material = demo->materials.crate,
        .pos = pos,
        .scale = TILE_SCALE,
        .tint = color,
        .renderer = renderer_pbr,
        .behavior = _behavior_tile_entry,
      });

      *tile_data = (tile_t) {
        .entity_id = entity_id,
        .open = true,
        .vel_y = 7.f + dist / 2.f + frand() / 4.f,
        .color = color,
      };
    }
  }

  // Put down some units
  Entity middle_tile = pos2ety(v3origin);
  entity_add(&(entity_desc_t) {
    .name = S("Unit"),
    .parent_id = middle_tile ? middle_tile->id : SK_NULL,
    .model = demo->models.box,
    .material = demo->materials.tiles,
    .pos = v3f(0, 0.25f, 0),
    .scale = 0.5f,
    .tint = b4white,
    .renderer = renderer_pbr,
    .behavior = _behavior_unit,
  });
  //*/

  // Create cards
  //vec3 fan_origin = v3add(game->camera.pos,
  //  v3sub(game->camera.front, v3scale(game->camera.up, 2.f))
  //);
  //quat fan_orientation = q4look(v3neg(game->camera.front), game->camera.up);

  slotkey_t fan_id = entity_add(&(entity_desc_t) {
    .name = S("card_fan"),
    .model = demo->models.color_cube,
    .onrender = render_basic,
  });

  slotkey_t card_id =
  entity_add(&(entity_desc_t) {
    .name = S("card_test"),
    .parent_id = fan_id,
    /*
    .model = demo->models.card,
    .material = demo->materials.atlas,
    .pos = fan_origin,
    .rot = fan_orientation,
    .renderer = renderer_pbr,
    /*/
    .model = demo->models.color_cube,
    .pos = v3f(2, 0, 0),
    .scale = 0.8f,
    .onrender = render_basic,
    //*/
    .tint = b4white,
  });

  //*
  entity_add(&(entity_desc_t) {
    .name = S("sub-child"),
    .parent_id = card_id,
    .model = demo->models.color_cube,
    //.pos = v3add(fan_origin, v3f(3, 1, 0)),
    .pos = v3f(4, 0, 0),
    //.rot = q4identity,
    .scale = 0.8f,
    .onrender = render_basic,
  });
  //*/

  return _unload_buddies;
}
