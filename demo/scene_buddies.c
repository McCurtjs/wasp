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

typedef enum card_type_t {
  CARD_ROW,
  CARD_COL,
  CARD_EXACT
} card_type_t;

typedef enum card_zone_t {
  ZONE_CAST, // no targeting
  ZONE_UNIT, // choose a single unit
  ZONE_MOVE, // choose a unit then an empty square within range
  ZONE_PUSH, // choose a unit then an adjacent unit
  ZONE_TILE, // choose an empty tile
  ZONE_EDGE, // choose a tile on the board edge
  ZONE_OPEN, // choose any space with no tile
} card_zone_t;

typedef struct card_t {
  slice_t name;
  card_zone_t zone;
  int power;
  bool persist;
} card_t;

#define T slice_static

static card_t _card_library[] = {
  { .name = T("Move"),      .zone = ZONE_MOVE, .persist = false },
  { .name = T("Tower"),     .zone = ZONE_TILE, .persist = false },
  { .name = T("World"),     .zone = ZONE_OPEN, .persist = false },
  { .name = T("Attack"),    .zone = ZONE_PUSH, .persist = false },
  { .name = T("Buff 2"),    .zone = ZONE_EDGE, .persist = true, .power = 2 },
  { .name = T("Buff 3"),    .zone = ZONE_EDGE, .persist = true, .power = 3 },
  { .name = T("Buff 4"),    .zone = ZONE_EDGE, .persist = true, .power = 4 },
  { .name = T("Buff 5"),    .zone = ZONE_EDGE, .persist = true, .power = 5 },
  { .name = T("Shield 2"),  .zone = ZONE_EDGE, .persist = true, .power = 2 },
  { .name = T("Shield 3"),  .zone = ZONE_EDGE, .persist = true, .power = 3 },
  { .name = T("Shield 4"),  .zone = ZONE_EDGE, .persist = true, .power = 4 },
  { .name = T("Shield 5"),  .zone = ZONE_EDGE, .persist = true, .power = 5 },
  { .name = T("Wheel"),     .zone = ZONE_CAST, .persist = false },
  { .name = T("Death"),     .zone = ZONE_EDGE, .persist = true },
  { .name = T("Negate"),    .zone = ZONE_EDGE, .persist = false },
  { .name = T("Nothing"),   .zone = ZONE_CAST, .persist = false },
};

typedef enum tile_side_t {
  TILE_SIDE_NONE,
  TILE_SIDE_LEFT,
  TILE_SIDE_RIGHT
} tile_side_t;

typedef struct tile_t {
  slotkey_t entity_id;
  float vel_y;
  color4b color;
  bool open;
} tile_t;

typedef struct unit_t {
  slotkey_t entity_id;
  vec2i pos;
  float vel_y;
} unit_t;

typedef struct card_info_t {
  slotkey_t entity_id;
  card_type_t type;
  card_t* card;
  vec2i key_pos;
  vec3 pos;
} card_info_t;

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

#define con_type card_info_t
#define con_prefix card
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

SlotMap_card cards_placed = NULL;
Array_sk cards = NULL;

SlotMap_unit units = NULL;
HMap_vsk unit_map = NULL;

bool _cursor_in_card_zone = false;
bool _mouse_has_moved_since_last_selection = false;

tile_side_t _selected_tile_side = 0;
slotkey_t   _selected_tile_id = { 0 };
slotkey_t   _selected_card_id = { 0 };
slotkey_t   _card_fan_id = { 0 };
slotkey_t   _game_board_id = { 0 };

vec2i _grid_pos = { 0 };

#include <math.h>

#define _TILE_SCALE 0.9f
#define _GRAVITY 9.8f

static tile_t*  _add_tile_if_valid(Game game, vec2i key);
static tile_t*  _add_tile(Game game, vec2i key);
static unit_t*  _unit_ref_at(vec2i pos_key);
static Entity   _unit_ref_entity_at(vec2i pos_key);
static void     _unit_remove_at(vec2i pos_key);
static tile_t*  _tile_ref_at(vec2i pos_key);
static Entity   _tile_ref_entity_at(vec2i pos_key);
static void     _tile_remove_at(vec2i pos_key);

void _behavior_camera_test(Game game, entity_t* e, float dt);
void _behavior_card_selected(Game game, Entity card_entity, float dt);
void _behavior_tile_breaking(Game game, Entity tile_entity, float dt);

static vec2i pos2key(vec3 pos) {
  return v2iv(v2add(v32xz(pos), v2f(0.5f, 0.5f)));
}

static vec3 key2pos(vec2i pos_key) {
  return v23xz(v2vi(pos_key));
}

static Entity pos2tile_entity(vec3 pos) {
  vec2i ipos = pos2key(pos);
  slotkey_t tile_id = map_vsk_get_or_default(tile_map, ipos, SK_NULL);
  tile_t* tile = smap_tile_ref(tiles, tile_id);
  if (!tile) return NULL;
  return entity_ref(tile->entity_id);
}

void _card_select_clear(void) {
  if (!_selected_card_id.hash) return;
  Entity card = entity_ref(_selected_card_id);
  assert(card);
  assert(card->behavior == _behavior_card_selected);
  card->behavior = NULL;
  _selected_card_id = SK_NULL;
}

void _card_select(slotkey_t card_entity_id) {
  _card_select_clear();
  assert(!_selected_card_id.hash);
  Entity card_entity = entity_ref(card_entity_id);
  assert(card_entity);
  assert(card_entity->behavior == NULL);
  _selected_card_id = card_entity_id;
  entity_set_behavior(card_entity, _behavior_card_selected);
}

void _add_card_to_hand(Game game, int card_type) {
  assert(_card_fan_id.hash);
  assert(card_type >= 0);
  assert(card_type < game->demo->materials.atlas->layers);

  quat fan_tilt = q4axang(v3up, 0.1f);

  slotkey_t card_id = entity_add_local(&(entity_desc_t) {
    .name = S("card"),
    .parent_id = _card_fan_id,
    .model = game->demo->models.card,
    .material = game->demo->materials.cards,
    .material_index = card_type,
    .renderer = renderer_pbr,
    .rot = fan_tilt,
    .tint = b4white,
  });

  arr_sk_add_back(cards, card_id);
}

#define _CARD_PLACE_SPEED 15.f

void _behavior_card_placed(Game game, Entity card_entity, float dt) {
  UNUSED(game);
  UNUSED(dt);

  card_info_t* card_info = smap_card_ref(cards_placed, card_entity->user_id);
  assert(card_info);

  // update the highlight color of this card if it affects the selected tile
  Entity selected_tile = entity_ref(_selected_tile_id);
  entity_set_tint(card_entity, b4white);

  if (selected_tile) {
    vec2i key_pos = pos2key(selected_tile->pos);

    if (key_pos.x == card_info->key_pos.x) {
      entity_set_tint(card_entity, b4gray);
    }
  }
}

void _behavior_card_placing(Game game, Entity card_entity, float dt) {
  _behavior_card_placed(game, card_entity, dt);

  card_info_t* card_info = smap_card_ref(cards_placed, card_entity->user_id);
  assert(card_info);

  quat orientation = card_info->type == CARD_COL ? q4identity : q4right;
  orientation = q4mul(orientation, q4up);

  // when we're close to the target, swap with the non-moving version
  if (v3dist(card_entity->pos, card_info->pos) < 0.01f) {
    entity_teleport(card_entity, card_info->pos, orientation);
    entity_set_scale(card_entity, 1);
    entity_set_behavior(card_entity, _behavior_card_placed);
    return;
  }

  entity_teleport(card_entity
  , v3lerp(card_entity->pos, card_info->pos, _CARD_PLACE_SPEED * dt)
  , q4lerp(card_entity->rot, orientation, _CARD_PLACE_SPEED * dt)
  );
  entity_set_scale(card_entity
  , lerp(card_entity->scale, 1, _CARD_PLACE_SPEED * dt)
  );
}

void _card_place(slotkey_t card_entity_id, vec3 pos, card_type_t type) {
  Entity card_entity = entity_ref(card_entity_id);
  assert(card_entity);

  // transfer the card into world space
  entity_disown(card_entity);

  // remove from the "hand" list
  index_t card_list_index = arr_sk_find_index(cards, &_selected_card_id);
  assert(card_list_index != cards->size);
  arr_sk_remove(cards, card_list_index);

  // if this was the selected card, deselect
  if (_selected_card_id.hash == card_entity->id.hash) {
    _card_select_clear();
  }

  // store mappings to the card
  slotkey_t card_info_id = smap_card_add(cards_placed, (card_info_t) {
    .entity_id = card_entity_id,
    .type = type,
    .key_pos = pos2key(pos),
    .pos = pos,
  });

  assert(!card_entity->user_id.hash);
  card_entity->user_id = card_info_id;

  // switch the card to behave like a placed card
  entity_set_behavior(card_entity, _behavior_card_placing);
  entity_set_parent(card_entity, entity_ref(_game_board_id));
}

void _card_remove(slotkey_t card_entity_id) {
  Entity card_entity = entity_ref(card_entity_id);
  assert(card_entity);

  // remove held cards from the "hand" list
  if (card_entity->user_id.hash) {
    smap_card_remove(cards_placed, card_entity_id);
    card_entity->user_id = SK_NULL;
  }
  // remove placed cards from the placed map
  else {
    index_t card_list_index = arr_sk_find_index(cards, &_selected_card_id);
    assert(card_list_index != cards->size);
    arr_sk_remove(cards, card_list_index);
  }

  entity_remove(card_entity_id);

  if (_selected_card_id.hash == card_entity->id.hash) {
    _selected_card_id = SK_NULL;
  }
}

void _card_remove_at(vec2i card_pos) {
  UNUSED(card_pos);
}

card_info_t* _card_ref_info_at(vec2i card_pos) {
  card_info_t* smap_foreach(card_info, cards_placed) {
    if (i2eq(card_info->key_pos, card_pos)) {
      return card_info;
    }
  }
  return NULL;
}

tile_side_t _tile_get_adjacent_empty_location(
  Entity tile_entity, vec2i* out_key_pos
) {
  assert(tile_entity);
  assert(out_key_pos);

  vec2i key_pos = pos2key(tile_entity->pos);

  // figure out which adjacent slots have no tile
  vec2i key_br = v2i(key_pos.x + 1, key_pos.y);
  vec2i key_bl = v2i(key_pos.x, 1 + key_pos.y);
  slotkey_t slot_br = map_vsk_get_or_default(tile_map, key_br, SK_NULL);
  slotkey_t slot_bl = map_vsk_get_or_default(tile_map, key_bl, SK_NULL);
  tile_side_t out_tile_side = TILE_SIDE_NONE;

  if (!slot_br.hash && !slot_bl.hash) {
    if (_selected_tile_side == TILE_SIDE_RIGHT) {
      *out_key_pos = key_br;
      out_tile_side = TILE_SIDE_RIGHT;
    }
    else {
      assert(_selected_tile_side == TILE_SIDE_LEFT);
      *out_key_pos = key_bl;
      out_tile_side = TILE_SIDE_LEFT;
    }
  }
  else if (!slot_br.hash) {
    *out_key_pos = key_br;
    out_tile_side = TILE_SIDE_RIGHT;
  }
  else if (!slot_bl.hash) {
    *out_key_pos = key_bl;
    out_tile_side = TILE_SIDE_LEFT;
  }
  else {
    return TILE_SIDE_NONE;
  }

  // returns true if there is no card already at that location
  if (_card_ref_info_at(*out_key_pos)) {
    return TILE_SIDE_NONE;
  }

  return out_tile_side;
}

bool _card_cast(Game game, index_t card_number, Entity card_entity) {
  assert(card_number >= 0);
  if (card_number >= ARRAY_COUNT(_card_library)) return false;
  card_t oracle = _card_library[card_number];

  Entity selected_tile = entity_ref(_selected_tile_id);
  unit_t* selected_unit = NULL;
  tile_side_t orientation = TILE_SIDE_LEFT;
  vec2i persist_pos = _grid_pos;

  // Validate castability of the card based on its parameters
  switch (oracle.zone) {
    case ZONE_CAST: {
      assert(!oracle.persist);
    } break;

    case ZONE_TILE: {
      if (!selected_tile) return false;
    } break;

    case ZONE_UNIT: {
      if (!selected_tile) return false;
      selected_unit = _unit_ref_at(pos2key(selected_tile->pos));
      if (!selected_unit) return false;
    }

    case ZONE_EDGE: {
      if (!selected_tile) return false;
      orientation = _tile_get_adjacent_empty_location(
        selected_tile, &persist_pos
      );
      if (!orientation) return false;
    } break;

    case ZONE_OPEN: {
      if (selected_tile) return false;
    } break;

    default: {
      return false;
    } break;
  };

  // Place the card if it persists on the board
  if (oracle.persist) {
    _card_place(card_entity->id
    , v23xzf(v2vi(persist_pos), 0.1f)
    , orientation
    );
  }
  else {
    _card_remove(card_entity->id);
  }

  // Do specific effects for certain cards
  if (slice_eq(oracle.name, S("Tower"))) {
    assert(selected_tile);
    entity_set_behavior(selected_tile, _behavior_tile_breaking);
  }
  else if (slice_eq(oracle.name, S("World"))) {
    _add_tile_if_valid(game, persist_pos);
  }
  else if (slice_eq(oracle.name, S("Wheel"))) {
    _add_card_to_hand(game, 1);
    _add_card_to_hand(game, 2);
    _add_card_to_hand(game, 12);
  }
  else if (slice_eq(oracle.name, S("Negate"))) {
    _card_remove_at(persist_pos);
  }

  return true;
}

void _behavior_card_selected(Game game, Entity card_entity, float dt) {
  UNUSED(dt);
  UNUSED(game);

  assert(_selected_card_id.hash == card_entity->id.hash);

  if (input_triggered(IN_DESELECT)) {
    _mouse_has_moved_since_last_selection = true;
    _card_select_clear();
    return;
  }

  bool play_card_triggered = input_triggered(IN_CLICK)
  || (game->input.touch.count == 1 && game->input.touch.first->released)
  ;

  if (!_cursor_in_card_zone && play_card_triggered) {
    index_t card_number = card_entity->material_index;
    _card_cast(game, card_number, card_entity);
  }
}

void _behavior_tile_selector(Game game, Entity _selector, float dt) {
  UNUSED(dt);
  UNUSED(_selector);
  UNUSED(game);

  if (tiles_settled < tiles->size) return;

  vec2 input_pos = game->input.touch.count == 1
  ? game->input.touch.first->pos : game->input.mouse.pos;

  vec3 ray = camera_ray(&game->camera, input_pos);
  float t;

  if (!v3ray_plane(game->camera.pos, ray, v3origin, v3up, &t)) return;

  vec3 point = v3add(game->camera.pos, v3scale(ray, t));
  _grid_pos = pos2key(point);

  slotkey_t tile_id = map_vsk_get_or_default(tile_map, _grid_pos, SK_NULL);
  Entity selected_tile_entity = entity_ref(_selected_tile_id);

  // if there's a different selected tile already, clear its tint
  if (selected_tile_entity && _selected_tile_id.hash != tile_id.hash) {
    tile_t* tile = smap_tile_ref(tiles, selected_tile_entity->user_id);
    entity_set_tint(selected_tile_entity, tile->color);
    _selected_tile_id = SK_NULL;
  }

  // if we are indeed hovering over a tile
  if (tile_id.hash) {
    if (!_selected_tile_id.hash) {
      tile_t* tile = smap_tile_ref(tiles, tile_id);
      assert(tile);
      if (tile->open) {
        Entity tile_entity = entity_ref(tile->entity_id);
        entity_set_tint(tile_entity, b4blue);
        _selected_tile_id = tile_entity->id;

        // figure out which side the pointer is on
        vec3 cam_right = v3cross(game->camera.front, game->camera.up);
        vec3 tile_to_cursor = v3sub(point, tile_entity->pos);

        if (v3dot(tile_to_cursor, cam_right) > 0) {
          _selected_tile_side = TILE_SIDE_RIGHT;
        }
        else {
          _selected_tile_side = TILE_SIDE_LEFT;
        }
      }
    }
  }
}

static unit_t* _unit_ref_at(vec2i pos_key) {
  unit_t* smap_foreach(unit, units) {
    if (i2eq(unit->pos, pos_key)) {
      return unit;
    }
  }
  return NULL;
}

static Entity _unit_ref_entity_at(vec2i pos_key) {
  unit_t* unit_info = _unit_ref_at(pos_key);
  if (!unit_info) return NULL;
  return entity_ref(unit_info->entity_id);
}

static void _unit_remove_at(vec2i pos_key) {
  unit_t* unit_info = _unit_ref_at(pos_key);
  if (!unit_info) return;

  Entity unit_entity = entity_ref(unit_info->entity_id);
  assert(unit_entity);

  unit_entity->behavior = NULL;
  entity_remove(unit_entity->id);
  smap_unit_remove(units, unit_entity->user_id);
}

static tile_t* _tile_ref_at(vec2i pos_key) {
  slotkey_t tile_id = map_vsk_get_or_default(tile_map, pos_key, SK_NULL);
  if (!tile_id.hash) return NULL;
  tile_t* ret = smap_tile_ref(tiles, tile_id);
  assert(ret);
  return ret;
}

static Entity _tile_ref_entity_at(vec2i pos_key) {
  tile_t* tile_info = _tile_ref_at(pos_key);
  if (!tile_info) return NULL;
  return entity_ref(tile_info->entity_id);
}

static void _tile_remove_at(vec2i pos_key) {
  tile_t* tile_info = _tile_ref_at(pos_key);
  if (!tile_info) return;

  Entity tile_entity = entity_ref(tile_info->entity_id);
  assert(tile_entity);

  if (_selected_tile_id.hash == tile_entity->id.hash) {
    _selected_tile_id = SK_NULL;
  }

  tile_entity->behavior = NULL;
  entity_remove(tile_entity->id);
  smap_tile_remove(tiles, tile_entity->user_id);
  map_vsk_erase(tile_map, pos_key);
}

void _behavior_tile_breaking(Game game, Entity tile_entity, float dt) {
  UNUSED(game);
  tile_t* tile = smap_tile_ref(tiles, tile_entity->user_id);
  assert(tile);

  entity_translate(tile_entity, v3f(0, tile->vel_y * dt, 0));
  tile->vel_y -= _GRAVITY * dt;
  entity_set_tint(tile_entity, tile->color);

  if (tile_entity->pos.y < -10) {
    _tile_remove_at(pos2key(tile_entity->pos));
  }
}

void _behavior_tile(Game game, Entity tile_entity, float dt) {
  UNUSED(game);
  UNUSED(dt);
  tile_t* tile = smap_tile_ref(tiles, tile_entity->user_id);

  if (tile_entity->id.hash == _selected_tile_id.hash) {
    entity_set_tint(tile_entity, b4blue);
  }
  else {
    entity_set_tint(tile_entity, tile->color);
  }
}

void _behavior_tile_entry(Game game, Entity e, float dt) {
  UNUSED(game);
  const float settle_height = -(_TILE_SCALE / 2.f);

  tile_t* tile = smap_tile_ref(tiles, e->user_id);
  assert(tile);

  entity_translate(e, v3f(0, tile->vel_y * dt * 2.f, 0));
  tile->vel_y -= _GRAVITY * dt * 2.f;

  if (tile->vel_y < 0 && e->pos.y <= settle_height) {
    // tile should settle at -1/2 so the top of the platform is at y = 0
    vec3 new_pos = e->pos;
    new_pos.y = settle_height;
    entity_set_position(e, new_pos);
    entity_set_behavior(e, _behavior_tile);
    ++tiles_settled;
    tile->vel_y = 0;
  }
}

static tile_t* _add_tile(Game game, vec2i key) {
  vec3 pos = v3f((float)key.x, 0, (float)key.y);
  float dist = v3dist(pos, v3f(5, 0, 5));
  pos.y = -2.f - dist / 4.f;
  pos.y += frand() / 4.f;

  color4b color = (key.x + key.y) % 2 ? b4gray : b4white;

  slotkey_t tile_slot;
  tile_t* tile_data = smap_tile_emplace(tiles, &tile_slot);
  map_vsk_add(tile_map, key, tile_slot);

  slotkey_t entity_id = entity_add(&(entity_desc_t) {
    .name = S("tile"),
    .parent_id = _game_board_id,
    .user_id = tile_slot,
    .model = game->demo->models.box,
    .material = game->demo->materials.crate,
    .pos = pos,
    .scale = _TILE_SCALE,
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

  return tile_data;
}

static tile_t* _add_tile_if_valid(Game game, vec2i key) {
  if (map_vsk_has_key(tile_map, key)) return NULL;

  return _add_tile(game, key);
}

////////////////////////////////////////////////////////////////////////////////

static slotkey_t _cards_backlight = { 0 };

void _behavior_fan_spawn(Game game, Entity e, float dt) {
  UNUSED(game);
  UNUSED(dt);

  if (tiles_settled < tiles->size) return;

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

  entity_remove(e->id);
}

void _behavior_fan_ui(Game game, Entity e, float dt) {

  // Position the cards within the hand
  if (cards->size) {
    index_t card_count = cards->size - (_selected_card_id.hash ? 1 : 0);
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

    if (game->input.touch.count == 1) {
      mouse_x = game->input.touch.first->pos.x / fan_scale * fan_width / 2.f;
      mouse_y = game->input.touch.first->pos.y;
    }
    else if (!_mouse_has_moved_since_last_selection) {
      if (v2dist(game->input.mouse.move, v2zero) < 0.001f) {
        mouse_x = 0;
        mouse_y = 0;
      }
      else {
        _mouse_has_moved_since_last_selection = true;
      }
    }

    _cursor_in_card_zone
    =  mouse_x < fan_width / 2.f + spacing / 2.f
    && mouse_x > -fan_width / 2.f - spacing / 2.f
    && mouse_y < -0.55f - (0.2f * (mouse_x * mouse_x))
    ;

    // Temporary behavior to make moving the camera possible
    if (!_cursor_in_card_zone) {
      _behavior_camera_test(game, e, dt);
    }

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

    quat fan_tilt = q4axang(v3up, 0.1f);

    slotkey_t hovered = SK_NULL;

    for (index_t i = 0; i < cards->size; ++i) {
      Entity card = entity_ref(cards->begin[i]);

      vec3 target_pos = v3f(slot_pos, 0, 0);
      quat target_tilt = fan_tilt;

      target_pos.y = sinf(2.f * game->scene_time + 4.f * slot_pos) * 0.02f;
      target_pos.y -= 0.2f * (slot_pos * slot_pos);

      // Mark a card as selected when clicked
      if (card->id.hash == _selected_card_id.hash) {
        target_pos = v3f(fan_width / fan_scale / 2.3f, 0.5f, 0.f);
        target_tilt = q4axang(v3up, -0.1f);
      }

      // adjust the hovered card to appear above the others
      else {
        if (_cursor_in_card_zone) {
          // hovered card is pulled up and stationary
          if (mouse_x > slot_pos - spacing / 2.f
          &&  mouse_x <= slot_pos + spacing / 2.f
          ) {
            target_pos.y = 0.12f;
            target_pos.z = 0.03f;
            hovered = card->id;
          }
          // un-hovered cards spread out around the hovered one
          else {
            target_pos.x -= 0.03f * i2aspect(game->window) * copysignf
            ( logf((float)fabs(mouse_x - slot_pos))
            , mouse_x - slot_pos
            );
          }
        }

        slot_pos += spacing;
      }

      target_pos = v3lerp(card->pos_local, target_pos, 30.f * dt);
      target_tilt = q4lerp(card->rot_local, target_tilt, 30.f *dt);
      entity_teleport_local(card, target_pos, target_tilt);
    }

    bool select_triggered = input_triggered(IN_CLICK)
    || (game->input.touch.count == 1 && game->input.touch.first->released)
    ;

    // On click, put the card in a "selected" state
    if (hovered.hash && select_triggered) {
      _card_select(hovered);
      _mouse_has_moved_since_last_selection = false;
    }
  }
}

////////////////////////////////////////////////////////////////////////////////

#define _UNIT_FLOOR_HEIGHT 0.25f

void _behavior_unit(Game game, Entity unit_entity, float dt) {
  UNUSED(game);
  UNUSED(dt);
  unit_t* unit = smap_unit_ref(units, unit_entity->user_id);
  tile_t* tile = smap_tile_ref(tiles, _selected_tile_id);

  if (input_triggered(IN_CLICK)) {

  }
}

void _behavior_unit_entering(Game game, Entity unit_entity, float dt) {
  UNUSED(game);

  unit_t* unit_info = smap_unit_ref(units, unit_entity->user_id);
  assert(unit_info);

  entity_translate(unit_entity, v3scale(v3down, unit_info->vel_y * dt));
  unit_info->vel_y += _GRAVITY * dt;

  if (unit_entity->pos.y < _UNIT_FLOOR_HEIGHT) {
    vec3 new_pos = unit_entity->pos; new_pos.y = _UNIT_FLOOR_HEIGHT;
    entity_set_position(unit_entity, new_pos);
    entity_set_behavior(unit_entity, _behavior_unit);
  }
}

void _add_unit_to_board(Game game, vec2i pos, int side) {
  UNUSED(game);

  slotkey_t unit_id;
  unit_t* unit_info = smap_unit_emplace(units, &unit_id);

  slotkey_t entity_id = entity_add(&(entity_desc_t) {
    .name = side ? S("Unit_P1") : S("Unit_P2"),
    .parent_id = _game_board_id,
    .user_id = unit_id,
    .model = game->demo->models.box,
    .material = game->demo->materials.tiles,
    .pos = v3add(key2pos(pos), v3scale(v3up, 10)),
    .scale = 0.5f,
    .tint = b4white,
    .renderer = renderer_pbr,
    .behavior = _behavior_unit_entering,
  });

  *unit_info = (unit_t) {
    .entity_id = entity_id,
    .pos = pos,
    .vel_y = 0,
  };

}

////////////////////////////////////////////////////////////////////////////////

void _unload_buddies(Game game) {
  UNUSED(game);
  smap_tile_delete(&tiles);
  smap_unit_delete(&units);
  smap_card_delete(&cards_placed);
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
  cards_placed = smap_card_new();
  _selected_tile_id = SK_NULL;
  _selected_card_id = SK_NULL;
  tiles_settled = 0;

  game->camera.pos = v3f(5.5f, 8, 5.5f);
  game->camera.front = v3front;
  game->demo->target = v3f(1.5f, 0, 1.5f);
  camera_look_at(&game->camera, game->demo->target);

  light_add((light_t) {
    .intensity = 0.9f,
    .color = c4white.rgb,
    .pos = v3f(-10, 12, 5),
    .radius = 1000,
    .dir = v3norm(v3f(1, -1, 1)),
  });

  _cards_backlight = light_add((light_t) {
    .intensity = 0.001f,
    .radius = 2.f,
    .color = c4black.rgb,//v3f(1, 1, 0.9f),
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
    // .behavior = _behavior_camera_test,
  });

  //*
  // Tile selection logic
  _game_board_id = entity_add(&(entity_desc_t) {
    .name = S("Game Board"),
    .behavior = _behavior_tile_selector,
  });

  // Tile map/chess board
  for (int j = 0; j < 8; ++j) {
    for (int i = 0; i < 8; ++i) {
      _add_tile(game, v2i(i-4, j-4));
    }
  }

  // Create cards
  vec3 fan_origin = v3add(game->camera.pos,
    v3sub(game->camera.front, v3scale(game->camera.up, 2.f))
  );
  quat fan_orientation = q4look(v3neg(game->camera.front), game->camera.up);

  entity_add(&(entity_desc_t) {
    .name = S("card_spawner"),
    .behavior = _behavior_fan_spawn,
  });

  _card_fan_id = entity_add(&(entity_desc_t) {
    .name = S("card_fan"),
    .pos = fan_origin,
    .rot = fan_orientation,
    .scale = 0.36f,
    .behavior = _behavior_fan_ui,
  });

  // Make some units
  _add_unit_to_board(game, v2i(0, 0), 0);

  /*
  slotkey_t card_id = entity_add_local(&(entity_desc_t) {
    .name = S("block_line_test"),
    .parent_id = _card_fan_id,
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
