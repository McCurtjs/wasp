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
slotkey_t selected_card = { 0 };
slotkey_t card_fan_id = { 0 };

vec2i selector = { 0 };

#include <math.h>

#define TILE_SCALE 0.9f

void _behavior_camera_test(Game game, entity_t* e, float dt);

static vec2i pos2key(vec3 pos) {
  return v2iv(v2add(v32xz(pos), v2f(0.5f, 0.5f)));
}

static Entity pos2tile_entity(vec3 pos) {
  vec2i ipos = pos2key(pos);
  slotkey_t tile_id = map_vsk_get_or_default(tile_map, ipos, SK_NULL);
  tile_t* tile = smap_tile_ref(tiles, tile_id);
  if (!tile) return NULL;
  return entity_ref(tile->entity_id);
}

void _add_card_to_hand(Game game, int card_type) {
  assert(card_fan_id.hash);
  assert(card_type >= 0);
  assert(card_type < game->demo->materials.atlas->layers);

  quat fan_tilt = q4axang(v3up, 0.1f);

  slotkey_t card_id = entity_add_local(&(entity_desc_t) {
    .name = S("card"),
    .parent_id = card_fan_id,
    .model = game->demo->models.card,
    .material = game->demo->materials.atlas,
    .material_index = card_type,
    .renderer = renderer_pbr,
    .rot = fan_tilt,
    .tint = b4white,
  });

  arr_sk_add_back(cards, card_id);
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

      if (selected_card.hash) {
        Entity card = entity_ref(selected_card);

        vec2i key = pos2key(e->pos);
        vec2i bl = i2add(key, v2i(0, 1));
        //vec2i br = i2add(key, v2i(1, 0));

        slotkey_t left = map_vsk_get_or_default(tile_map, bl, SK_NULL);
        //slotkey_t right = map_vsk_get_or_default(tile_map, br, SK_NULL);

        if (!left.hash) {
          v3f((float)bl.x, (float)bl.y, 0);
          selected_card = SK_NULL;
        }
      }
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

////////////////////////////////////////////////////////////////////////////////

static slotkey_t _cards_backlight = { 0 };

void _behavior_fan_ui(Game game, Entity e, float dt) {
  UNUSED(dt);

  // Center the card fan at the bottom of the screen in front of the camera
  vec3 cam_right = v3cross(game->camera.front, game->camera.up);
  vec3 cam_up = v3norm(v3cross(cam_right, game->camera.front));

  vec3 fan_origin = v3add(game->camera.pos,
    v3sub(game->camera.front, v3scale(cam_up, 0.5f))
  );
  quat fan_orientation = q4look(v3neg(game->camera.front), cam_up);
  entity_teleport(e, fan_origin, fan_orientation);

  // Always keep the light behind the card fan
  light_t* light = light_ref(_cards_backlight);
  if (light) {
    light->pos = game->camera.pos;
  }

  // Position the cards within the hand
  if (cards->size) {
    index_t card_count = cards->size - (selected_card.hash ? 1 : 0);
    float fan_scale = 0.8f;
    float fan_width = i2aspect(game->window) * fan_scale;
    float spacing = 0;
    if (card_count > 1) {
      float max_spacing = 0.25f;
      spacing = MIN(max_spacing, fan_width / ((float)card_count - 1.f));
    }
    float slot_pos = -(spacing / 2.f * ((float)card_count - 1));

    float mouse_x = game->input.mouse.pos.x / fan_scale * fan_width / 2.f;
    float mouse_y = game->input.mouse.pos.y;

    slotkey_t hovered = SK_NULL;

    for (index_t i = 0; i < cards->size; ++i) {
      Entity card = entity_ref(cards->begin[i]);

      vec3 target_pos = v3f(slot_pos, 0, 0);

      target_pos.y = sinf(2.f * game->scene_time + 4.f * slot_pos) * 0.02f;
      target_pos.y -= 0.2f * (slot_pos * slot_pos);


      // Mark a card as selected when clicked
      if (card->id.hash == selected_card.hash) {
        target_pos = v3f(fan_width / fan_scale / 2.3f, 0.5f, 0.f);
      }

      // adjust the hovered card to appear above the others
      else {
        if (mouse_x < fan_width / 2.f + spacing / 2.f
        &&  mouse_x > -fan_width / 2.f - spacing / 2.f
        &&  mouse_y < -0.55f - (0.2f * (mouse_x * mouse_x))
        ) {
          if (mouse_x > slot_pos - spacing / 2.f
          &&  mouse_x <= slot_pos + spacing / 2.f
          ) {
            target_pos.y = 0.12f;
            target_pos.z = 0.03f;
            hovered = card->id;
          }
          else {
            target_pos.x -= 0.04f * i2aspect(game->window) * copysignf
            ( logf((float)fabs(mouse_x - slot_pos))
            , mouse_x - slot_pos
            );
          }
        }

        slot_pos += spacing;
      }


      target_pos = v3lerp(card->pos_local, target_pos, 30.f * dt);
      entity_set_local_position(card, target_pos);
    }

    if (hovered.hash && input_triggered(IN_CLICK)) {
      selected_card = hovered;
    }
  }
}

////////////////////////////////////////////////////////////////////////////////

void _unload_buddies(Game game) {
  UNUSED(game);
  smap_tile_delete(&tiles);
  smap_unit_delete(&units);
  map_vsk_delete(&tile_map);
  map_vsk_delete(&unit_map);
  arr_sk_delete(&cards);
}

////////////////////////////////////////////////////////////////////////////////

scene_unload_fn_t scene_load_buddies(Game game) {
  demo_t* demo = game->demo;

  tiles = smap_tile_new();
  tile_map = map_vsk_new();
  units = smap_unit_new();
  unit_map = map_vsk_new();
  cards = arr_sk_new();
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

  _cards_backlight = light_add((light_t) {
    .intensity = 40.f,
    .color = v3f(1, 1, 0.9f),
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

  //*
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
  Entity middle_tile = pos2tile_entity(v3origin);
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
  vec3 fan_origin = v3add(game->camera.pos,
    v3sub(game->camera.front, v3scale(game->camera.up, 2.f))
  );
  quat fan_orientation = q4look(v3neg(game->camera.front), game->camera.up);

  card_fan_id = entity_add(&(entity_desc_t) {
    .name = S("card_fan"),
    .pos = fan_origin,
    .rot = fan_orientation,
    .scale = 0.6f,
    .behavior = _behavior_fan_ui,
  });

  _add_card_to_hand(game, 0);
  _add_card_to_hand(game, 1);
  _add_card_to_hand(game, 2);
  _add_card_to_hand(game, 3);
  _add_card_to_hand(game, 4);
  _add_card_to_hand(game, 5);
  _add_card_to_hand(game, 6);
  _add_card_to_hand(game, 7);
  _add_card_to_hand(game, 8);
  _add_card_to_hand(game, 9);
  _add_card_to_hand(game, 10);
  _add_card_to_hand(game, 11);
  _add_card_to_hand(game, 12);
  _add_card_to_hand(game, 13);
  _add_card_to_hand(game, 14);
  _add_card_to_hand(game, 15);

  /*
  slotkey_t card_id = entity_add_local(&(entity_desc_t) {
    .name = S("block_line_test"),
    .parent_id = card_fan_id,
    .model = demo->models.color_cube,
    .pos = v3f(2, 0, 0),
    .scale = 0.8f,
    .onrender = render_basic,
    .tint = b4white,
  });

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
