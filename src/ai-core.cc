/*
 * ai-core.cc - Computer player of the Amiga original, core
 *
 * Copyright (C) 2026  Wicked_Digger <wicked_digger@mail.ru>
 *
 * This file is part of freeserf.
 *
 * freeserf is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * freeserf is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with freeserf.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <cstddef>
#include <set>

#include "src/ai-controller.h"
#include "src/ai-internal.h"
#include "src/misc.h"

static const std::set<AIController::SiteCategory> site_categories[5] = {
    {AIController::SiteFlag},
    {AIController::SiteStoneMine, AIController::SiteCoalMine,
     AIController::SiteIronMine, AIController::SiteGoldMine,
     AIController::SiteGeologist},
    {AIController::SiteFisher, AIController::SiteLumberjack,
     AIController::SiteBoatbuilder, AIController::SiteStonecutter,
     AIController::SiteForester, AIController::SiteHut, AIController::SiteMill},
    {AIController::SiteFisher, AIController::SiteLumberjack,
     AIController::SiteBoatbuilder, AIController::SiteStonecutter,
     AIController::SiteForester, AIController::SiteStock, AIController::SiteHut,
     AIController::SiteFarm, AIController::SiteButcher,
     AIController::SitePigFarm, AIController::SiteMill, AIController::SiteBaker,
     AIController::SiteSawmill, AIController::SiteSteelSmelter,
     AIController::SiteToolMaker, AIController::SiteWeaponSmith,
     AIController::SiteTower, AIController::SiteFortress,
     AIController::SiteGoldSmelter},
    {AIController::SiteCastle},
};

static const unsigned int occupation_rows[17][4] = {
    {4, 4, 4, 4}, {4, 4, 4, 3}, {4, 4, 4, 2}, {4, 4, 3, 2}, {4, 4, 3, 1},
    {4, 4, 2, 1}, {4, 3, 2, 1}, {4, 3, 2, 0}, {4, 3, 1, 0}, {4, 3, 0, 0},
    {4, 2, 0, 0}, {4, 1, 0, 0}, {3, 1, 0, 0}, {2, 1, 0, 0}, {2, 0, 0, 0},
    {1, 0, 0, 0}, {0, 0, 0, 0}};

static const unsigned int knights_per_level[3][5] = {
    {1, 1, 2, 2, 3}, {1, 2, 3, 4, 6}, {1, 3, 6, 9, 12}};

/* ---- Statistics of the player ---- */

/* Unowned tiles use a distinct owner rather than a packed height bit. */
int
AIController::owner_at(MapPos pos) {
  return map->has_owner(pos) ? static_cast<int>(map->get_owner(pos)) : -1;
}

int
AIController::player_owner() {
  return player.get_index();
}

static bool
is_building_obj(int obj) {
  return obj >= Map::ObjectSmallBuilding && obj <= Map::ObjectCastle;
}

/* Owner pattern for player; a player without castle builds on land
   without owner. */
int
AIController::cursor_own() {
  if (!player.has_castle()) return -1;
  return player_owner();
}

int
AIController::cursor_triangle_class(unsigned int type) {
  if (type < 4) return 2;
  if (type < 8) return 0;
  if (type >= 11 && type < 15) return 1;
  return 2;
}

/* Military buildings in the second shell only (spiral 7..18). */
int
AIController::cursor_military_near(MapPos pos) {
  for (int i = 7; i <= 18; i++) {
    MapPos p = map->pos_add_spirally(pos, i);
    if (is_building_obj(map->get_obj(p))) {
      Building* b = game->get_building(map->get_obj_index(p));
      Building::Type t = b->get_type();
      if (t == Building::TypeHut || t == Building::TypeTower ||
          t == Building::TypeFortress || t == Building::TypeCastle) {
        return 1;
      }
    }
  }
  return 0;
}

void
AIController::cursor_possible_building(MapPos pos, int own, Cursor* c) {
  bool has_castle = player.has_castle();

  for (int i = 1; i <= 6; i++) {
    if (owner_at(map->pos_add_spirally(pos, i)) != own) return;
  }

  MapPos p4 = map->pos_add_spirally(pos, 4);
  MapPos p5 = map->pos_add_spirally(pos, 5);
  MapPos p6 = map->pos_add_spirally(pos, 6);
  int cls = cursor_triangle_class(map->type_up(pos)) |
            cursor_triangle_class(map->type_down(pos)) |
            cursor_triangle_class(map->type_down(p4)) |
            cursor_triangle_class(map->type_up(p5)) |
            cursor_triangle_class(map->type_down(p5)) |
            cursor_triangle_class(map->type_up(p6));
  if (cls >= 2) return;
  if (cls == 1) {
    /* Some mountain, the rest grass: a mine. */
    if (has_castle) c->possibility = AIController::BuildMine;
    return;
  }
  if (has_castle) c->possibility = AIController::BuildSmall;

  c->military_known = 1;
  c->no_military = cursor_military_near(pos);

  /* Large: the first shell passable (flags allowed), no large
     building or castle in the second, all grass, small enough
     height differences. */
  for (int i = 1; i <= 6; i++) {
    AISpace sp = ai_space_from_obj[map->get_obj(map->pos_add_spirally(pos, i))];
    if (sp >= AISpaceImpassable && sp != AISpaceFlag) return;
  }
  for (int i = 7; i <= 18; i++) {
    if (ai_space_from_obj[map->get_obj(map->pos_add_spirally(pos, i))] >=
        AISpaceLargeBuilding) {
      return;
    }
  }

  if ((map->type_up(pos) != Map::TerrainGrass1 ||
       map->type_down(pos) != Map::TerrainGrass1))
    return;
  if ((map->type_down(p4)) != 5) return;
  if ((map->type_up(p5) != Map::TerrainGrass1 ||
       map->type_down(p5) != Map::TerrainGrass1))
    return;
  if ((map->type_up(p6)) != Map::TerrainGrass1) return;

  unsigned int h_min = 31, h_max = 0;
  for (int i = 7; i <= 18; i++) {
    unsigned int h = map->get_height(map->pos_add_spirally(pos, i));
    if (h <= h_min) h_min = h;
    if (h > h_max) h_max = h;
  }
  for (int i = 19; i <= 36; i++) {
    MapPos p = map->pos_add_spirally(pos, i);
    if (map->get_obj(p) != Map::ObjectLargeBuilding) continue;
    Building* b = game->get_building(map->get_obj_index(p));
    if (b->is_done() || b->get_progress() != 0) continue;
    unsigned int h = b->get_level();
    if (h <= h_min) h_min = h;
    if (h > h_max) h_max = h;
  }
  if (((h_max - h_min)) >= 9) return;

  c->possibility =
      has_castle ? AIController::BuildLarge : AIController::BuildCastle;
}

void
AIController::cursor_build_possibility(MapPos pos, int own, Cursor* c) {
  if (ai_space_from_obj[map->get_obj(pos)] != AISpaceOpen) return;

  /* All six triangles water? */
  if ((map->type_up(pos) <= Map::TerrainWater3 &&
       map->type_down(pos) <= Map::TerrainWater3) &&
      (map->type_down(map->pos_add_spirally(pos, 4)) <= Map::TerrainWater3) &&
      (map->type_up(map->pos_add_spirally(pos, 5)) <= Map::TerrainWater3 &&
       map->type_down(map->pos_add_spirally(pos, 5)) <= Map::TerrainWater3) &&
      (map->type_up(map->pos_add_spirally(pos, 6)) <= Map::TerrainWater3)) {
    return;
  }

  bool flag_near = false;
  for (int i = 1; i <= 6; i++) {
    if (ai_space_from_obj[map->get_obj(map->pos_add_spirally(pos, i))] ==
        AISpaceFlag) {
      flag_near = true;
      break;
    }
  }
  if (!flag_near) {
    c->no_flag = 0;
    if (player.has_castle()) c->possibility = AIController::BuildFlag;
  }
  if (c->cursor_type == AIController::CursorPath) return;

  for (int i = 1; i <= 6; i++) {
    if (ai_space_from_obj[map->get_obj(map->pos_add_spirally(pos, i))] >=
        AISpaceSmallBuilding) {
      return;
    }
  }
  if (c->cursor_type != AIController::CursorClearByFlag &&
      ai_space_from_obj[map->get_obj(map->pos_add_spirally(pos, 2))] !=
          AISpaceOpen) {
    return;
  }

  /* No other flag next to the building's flag. */
  static const int flag_ring[] = {7, 8, 14, 1, 3};
  for (int i = 0; i < 5; i++) {
    if (ai_space_from_obj[map->get_obj(
            map->pos_add_spirally(pos, flag_ring[i]))] == AISpaceFlag) {
      return;
    }
  }

  /* Triangles around the building flag must be land (L12). */
  if ((map->type_up(map->pos_add_spirally(pos, 1)) <= Map::TerrainWater3) ||
      (map->type_down(map->pos_add_spirally(pos, 3)) <= Map::TerrainWater3) ||
      (map->type_up(map->pos_add_spirally(pos, 2)) <= Map::TerrainWater3) ||
      (map->type_down(map->pos_add_spirally(pos, 2)) <= Map::TerrainWater3)) {
    return;
  }

  cursor_possible_building(pos, own, c);
}

void
AIController::cursor_clear(MapPos pos, int own, Cursor* c) {
  MapPos p2 = map->pos_add_spirally(pos, 2);

  if (ai_space_from_obj[map->get_obj(p2)] == AISpaceFlag) {
    c->cursor_type = AIController::CursorClearByFlag;
  } else if (map->paths(p2) != 0) {
    c->cursor_type = AIController::CursorClearByPath;
  } else {
    c->cursor_type = AIController::CursorClear;
  }
  cursor_build_possibility(pos, own, c);
}

void
AIController::cursor_reset(Cursor* c) {
  c->cursor_type = AIController::CursorNone;
  c->possibility = AIController::BuildNone;
  c->no_flag = 1;
  c->no_military = 0;
  c->military_known = 0;
}

/* What the player can do at pos, as determine_map_cursor_type of the
   original decides it for the panel and the build actions. */
void
AIController::get_map_cursor(MapPos pos, Cursor* c) {
  int own = cursor_own();
  cursor_reset(c);

  if (owner_at(pos) != own) return;

  AISpace sp = ai_space_from_obj[map->get_obj(pos)];
  if (sp == AISpaceFlag) {
    if (map->has_path(pos, DirectionUpLeft) &&
        ai_space_from_obj[map->get_obj(map->pos_add_spirally(pos, 5))] >=
            AISpaceSmallBuilding) {
      c->cursor_type = AIController::CursorFlag;
      return;
    }
    if (map->paths(pos) == 0) {
      c->cursor_type = AIController::CursorRemovableFlag;
      return;
    }

    Flag* flag = game->get_flag(map->get_obj_index(pos));
    Flag* other = nullptr;
    int paths = 0;
    for (Direction d : cycle_directions_ccw(DirectionUp)) {
      if (!flag->has_path(d)) continue;
      if (flag->is_water_path(d)) {
        /* Water path */
        c->cursor_type = AIController::CursorFlag;
        return;
      }
      paths += 1;
      if (other == nullptr) {
        other = flag->get_other_end_flag(d);
      } else if (other == flag->get_other_end_flag(d)) {
        c->cursor_type = AIController::CursorFlag;
        return;
      }
    }
    c->cursor_type = (paths == 2) ? AIController::CursorRemovableFlag
                                  : AIController::CursorFlag;
    return;
  } else if (sp >= AISpaceSmallBuilding) {
    /* Original bug: object 127 is taken for a building. */
    if (sp == AISpaceCastle || sp == AISpaceInvalid) return;
    Building* b = game->get_building(map->get_obj_index(pos));
    if (b->is_burning()) return;
    c->cursor_type = AIController::CursorBuilding;
    /* What could be built here instead (replace building). */
    cursor_possible_building(pos, own, c);
    return;
  }

  unsigned int paths = map->paths(pos);
  if (paths == 0) {
    cursor_clear(pos, own, c);
    return;
  }
  if (paths == BIT(DirectionDownRight) || paths == BIT(DirectionUpLeft)) {
    return;
  }
  c->cursor_type = AIController::CursorPath;
  cursor_build_possibility(pos, own, c);
}

void
AIController::set_cursor_result(const Cursor* c) {
  map_cursor_type = c->cursor_type;
  panel_btn_type = c->possibility;
  no_flag = c->no_flag;
  if (c->military_known) {
    no_military = c->no_military;
  }
}

void
AIController::determine_map_cursor_type() {
  Cursor c;
  get_map_cursor(map->pos(cursor_col, cursor_row), &c);
  set_cursor_result(&c);
}

void
AIController::get_map_cursor_type_at(MapPos pos, int own) {
  Cursor c;
  cursor_reset(&c);
  cursor_clear(pos, own, &c);
  set_cursor_result(&c);
}

/* ---- Site scan and start ---- */

void
AIController::scan_sites() {
  int n = (map->get_region_count() * 8);
  int own = player.has_castle() ? player_owner() : -1;

  for (int i = 0; i < n; i++) {
    unsigned int r = static_cast<unsigned int>(game->random_int()) *
                     AIController::score_scale;
    r |= game->random_int();
    MapPos pos =
        map->pos((r >> 2) & map->get_col_mask(),
                 (r >> (map->get_row_shift() + 3)) & map->get_row_mask());

    int owner = owner_at(pos);
    if (owner == own) {
      if (ai_space_from_obj[map->get_obj(pos)] != 0 || map->paths(pos) != 0)
        continue;

      get_map_cursor_type_at(pos, own);
      if (map_cursor_type < AIController::CursorClearByFlag) continue;
      if (panel_btn_type == AIController::BuildNone) continue;

      cursor_col = map->pos_col(pos);
      cursor_row = map->pos_row(pos);
      std::set<AIController::SiteCategory> categories =
          site_categories[panel_btn_type - 1];
      if (no_military) {
        categories.erase(AIController::SiteHut);
        categories.erase(AIController::SiteTower);
        categories.erase(AIController::SiteFortress);
      }
      if (no_flag) categories.erase(AIController::SiteFlag);
      scan_points_of_interest();
      rate_building_site(categories);
      return;
    }

    if (owner < 0) continue;
    if (!is_building_obj(map->get_obj(pos))) continue;

    Building* b = game->get_building(map->get_obj_index(pos));
    Building::Type t = b->get_type();
    if (!b->is_done() ||
        (t != Building::TypeHut && t != Building::TypeTower &&
         t != Building::TypeFortress && t != Building::TypeCastle)) {
      continue;
    }
    if (b->get_threat_level() != 3 || !b->is_active()) continue;

    bool near_own = false;
    for (int j = 7; j < 7 + 258; j++) {
      if (owner_at(map->pos_add_spirally(b->get_position(), j)) ==
          player_owner()) {
        near_own = true;
        break;
      }
    }
    if (!near_own) continue;

    panel_btn_type = AIController::BuildNone;
    cursor_col = map->pos_col(pos);
    cursor_row = map->pos_row(pos);
    scan_points_of_interest();
    rate_attack_target();
    return;
  }
}

void
AIController::wait() {
  scan_sites();
  counter = (counter - 1);
  if (counter == 0) {
    phase = AIController::PhaseRun;
    counter = AIController::scheduler_period - 1;
    build_threshold = 0;
  }
}

/* Best stored site of a category: highest value (first one wins),
   nullptr if all are 0. */
AILocation*
AIController::best_location(int category) {
  AILocation* best = nullptr;
  unsigned int value = 0;
  for (int i = 0; i < AIController::locations_per_category; i++) {
    AILocation* loc = &locations[category][i];
    if ((loc->value) > value) {
      value = (loc->value);
      best = loc;
    }
  }
  return best;
}

void
AIController::place_castle() {
  scan_sites();

  unsigned int tick = (game->get_tick());
  if (tick < 2000) return;
  if (tick < 10000) {
    unsigned int r = game->random_int();
    if (tick < 6000) {
      if (r % 64) return;
    } else if (tick < 9000) {
      if (r % 32) return;
    } else {
      if (r % 16) return;
    }
  }

  while (true) {
    AILocation* loc = best_location(Building::TypeCastle);
    if (loc == nullptr) return;

    tried_location = loc;
    loc->value = 0;
    cursor_col = loc->col;
    cursor_row = loc->row;
    determine_map_cursor_type();
    if (panel_btn_type != AIController::BuildCastle) continue;

    scan_points_of_interest();
    unsigned int rating = (rate_site_castle());
    if (rating < (tried_location->value)) {
      /* Never taken: the value was just cleared. */
      bool better = false;
      for (int i = 0; i < AIController::locations_per_category; i++) {
        AILocation* l = &locations[Building::TypeCastle][i];
        if (rating < (l->value)) {
          better = true;
          break;
        }
      }
      if (better) {
        tried_location->value = rating;
        continue;
      }
    }

    phase = AIController::PhaseWait;
    counter = 24;
    actions.build_castle(map->pos(cursor_col, cursor_row));
    return;
  }
}

void
AIController::update_build_damping(unsigned int elapsed) {
  /* Shift of the elapsed ticks per building type 1..25
     (-1 = doubled). */
  static const int shift[25] = {3, 2, 4, 3, 1, 1, 1, 1, 2, 3, -1, 2, 2,
                                2, 2, 2, 2, 2, 3, 2, 2, 2, 2, -1, 2};

  build_threshold = AIController::subtract_score(build_threshold, elapsed);

  if (player.get_building_score() != 0) {
    unsigned int div = player.get_building_score();
    unsigned int land = static_cast<unsigned int>(player.get_land_area()) << 7;

    if (div != 0 && land / div <= AIController::max_score) {
      unsigned int q = land / div;
      if (q < 1024) {
        unsigned int v = ((1023 - q) << 6);
        if (v >= (build_threshold)) {
          build_threshold = v;
        }
      }
    }
  }

  for (int i = 0; i < 25; i++) {
    unsigned int inc = shift[i] < 0 ? (elapsed << 1) : (elapsed) >> shift[i];
    build_damp[i] = AIController::add_score(build_damp[i], inc);
  }
}

/* ---- Settings (slot 0) ---- */

void
AIController::adjust_flags() {
  /* Send the strongest spare_knights to fight, by chance. */
  actions.set_send_strongest(game->random_int() < strongest_chance);

  if (knight_cycle_delay == 0 && player.get_knight_cycle_counter() == 0) {
    unsigned int k0 = (player.get_serf_count(Serf::TypeKnight0));
    unsigned int k1 = (player.get_serf_count(Serf::TypeKnight1));
    unsigned int k2 = (player.get_serf_count(Serf::TypeKnight2));
    unsigned int v, value, demand, factor;

    /* Knights 2..4 idle in inventories. */
    v = (idle_serfs[Serf::TypeKnight4]) << 1;
    if (v <= AIController::max_score) v += (idle_serfs[Serf::TypeKnight3]);
    if (v <= AIController::max_score) v <<= 1;
    if (v <= AIController::max_score) v += (idle_serfs[Serf::TypeKnight2]);
    value = v > AIController::max_score ? AIController::max_score : v;

    /* Knights 0..2 outside the inventories. */
    v = (k0 - (idle_serfs[Serf::TypeKnight0])) << 1;
    if (v <= AIController::max_score) v += k1;
    if (v <= AIController::max_score) {
      v = ((v - (idle_serfs[Serf::TypeKnight1])) << 1) + k2;
      if (v <= AIController::max_score)
        v = (v - (idle_serfs[Serf::TypeKnight2]));
    }
    demand = v > AIController::max_score ? AIController::max_score : v;

    /* Capacity of the military buildings. */
    v = (player.get_completed_building_count(Building::TypeFortress)) << 1;
    if (v <= AIController::max_score) {
      v += (player.get_completed_building_count(Building::TypeTower));
    }
    if (v <= AIController::max_score) v <<= 1;
    if (v <= AIController::max_score) {
      v += (player.get_completed_building_count(Building::TypeHut));
    }
    if (v <= AIController::max_score) v <<= 1;
    factor = v > AIController::max_score ? AIController::max_score : v;

    if (factor < demand && factor < value) {
      /* Start cycling the spare_knights. */
      actions.cycle_knights(1200);
      knight_cycle_delay = 15000;
    }
  }

  unsigned int generic = 0, armed = 0;
  for (const Inventory* inv : game->get_inventories()) {
    if (static_cast<int>(inv->get_owner()) != player.get_index()) continue;
    size_t n = inv->free_serf_count();
    generic += n;
    if (n >= (inv->get_count_of(Resource::TypeSword))) {
      n = (inv->get_count_of(Resource::TypeSword));
    }
    if (n >= (inv->get_count_of(Resource::TypeShield))) {
      n = (inv->get_count_of(Resource::TypeShield));
    }
    armed += n;
  }
  if (armed != 0 && generic >= 10) {
    generic = (generic - armed);
    if (generic >= 10) {
      actions.promote_serfs_to_knights(armed);
    } else {
      generic = 10 - generic;
      if (armed > generic) {
        actions.promote_serfs_to_knights(armed - generic);
      }
    }
  }

  unsigned int count[3][4] = {{0}};
  for (const Building* b : game->get_buildings()) {
    if (b->get_owner() != player.get_index()) continue;

    if (!b->is_done()) continue;
    int k;
    switch (b->get_type()) {
      case Building::TypeHut:
        k = 0;
        break;
      case Building::TypeTower:
        k = 1;
        break;
      case Building::TypeFortress:
        k = 2;
        break;
      default:
        continue;
    }
    count[k][b->get_threat_level()] = (count[k][b->get_threat_level()] + 1);
  }

  /* Knights wanted in the castle. */
  unsigned int spare_knights = (player.get_serf_count(Serf::TypeKnight0) +
                                player.get_serf_count(Serf::TypeKnight1) +
                                player.get_serf_count(Serf::TypeKnight2) +
                                player.get_serf_count(Serf::TypeKnight3) +
                                player.get_serf_count(Serf::TypeKnight4));
  knights = spare_knights;
  unsigned int wanted = (spare_knights >> 2) + 3;
  if (wanted >= 30) {
    wanted = (wanted >> 1) + 15;
    if (wanted >= 50) wanted = (wanted >> 1) + 25;
  }
  if (wanted >= 100) wanted = 99;
  actions.set_castle_knights_wanted(wanted);
  spare_knights = AIController::subtract_score(spare_knights, wanted);
  spare_knights -= spare_knights >> 3;

  /* Highest occupation row the remaining spare_knights can fill. */
  int level = 0;
  for (int r = 0; r < 16; r++) {
    unsigned int need = 0;
    for (int k = 0; k < 4; k++) {
      int threat = 3 - k;
      int v = occupation_rows[r][k];
      need += knights_per_level[0][v] * count[0][threat];
      need += knights_per_level[1][v] * count[1][threat];
      need += knights_per_level[2][v] * count[2][threat];
      need = (need);
    }
    if (spare_knights >= need) {
      level = 16 - r;
      break;
    }
  }
  occupation_level = level;
  if ((max_occupation) < static_cast<unsigned int>(level)) {
    level = (max_occupation);
  }

  const unsigned int* row = occupation_rows[16 - level];
  for (int i = 3; i >= 0; i--) {
    int v = row[3 - i];
    int max = v;
    int min = v + i - 4;
    if (min < 0) min = 0;
    if (i == 3 && max == 3) min = 1;
    actions.set_knight_occupation(i, min, max);
  }
}

unsigned int
AIController::tool_value(unsigned int base, int shift, unsigned int stock) {
  if ((stock) == 0) return 16;
  return AIController::subtract_score((base >> shift) + 1, stock);
}

void
AIController::adjust_priorities() {
  static const int tool_shift[9] = {2, 0, 2, 3, 2, 2, 3, 1, 3};
  unsigned int value, demand, factor, count, weight;

  value = player.get_land_area() >= 4096 ? 4095 : (player.get_land_area());
  if (value < 1024) value = 1024;
  value >>= 8;

  factor = 0;
  for (int i = 0; i < 9; i++) {
    unsigned int v =
        tool_value(value, tool_shift[i], resources[Resource::TypeShovel + i]);
    if (i == 0 || v > factor) factor = v;
    actions.set_tool_priority(i, (v * 4095));
  }

  demand = (factor * 4095);
  actions.set_priority(PlayerActions::PlanksToolmaker, demand);
  actions.set_priority(PlayerActions::SteelToolmaker, demand);
  demand = (AIController::max_score - demand);
  count = AIController::add_score(demand, 4000);

  factor = AIController::max_score;
  switch (player.get_max_knight_occupation(3)) {
    case 4:
      value = 0;
      break;
    case 3:
      value = 30000;
      factor = 30000;
      break;
    case 2:
      value = 50000;
      factor = 20000;
      break;
    case 1:
      value = 60000;
      factor = 10000;
      break;
    default:
      value = AIController::max_score;
      factor = 5000;
      break;
  }
  if (demand >= value) value = demand;
  actions.set_priority(PlayerActions::SteelWeaponsmith, value);
  if (count >= factor) factor = count;
  if ((resources[Resource::TypeSteel]) >= 10) factor = AIController::max_score;
  actions.set_priority(PlayerActions::CoalGoldsmelter, factor);
  weight = factor;
  actions.set_priority(PlayerActions::CoalWeaponsmith, 45000);

  value = (resources[Resource::TypeSteel]);
  if (value >= 128) value = 127;
  actions.set_priority(PlayerActions::CoalSteelsmelter,
                       (((127 - value) << 8) + 32768));

  value = AIController::add_score(
      AIController::add_score(resources[Resource::TypeFish],
                              resources[Resource::TypeMeat]),
      resources[Resource::TypeBread]);
  if (value >= 128) value = 127;
  value = (value << 9);
  if (value < 32768) {
    actions.set_priority(PlayerActions::WheatMill, AIController::max_score);
    actions.set_priority(PlayerActions::WheatPigfarm, (value + 32768));
  } else {
    actions.set_priority(PlayerActions::WheatPigfarm, AIController::max_score);
    actions.set_priority(PlayerActions::WheatMill,
                         ((AIController::max_score - value) + 32768));
  }

  demand = AIController::max_score;
  factor =
      (AIController::subtract_score(8, resources[Resource::TypeBoat]) << 11);
  value = (player.get_planks_toolmaker());
  if (value >= 49152) {
    factor = 0;
    demand = (AIController::max_score - ((value - 49152) << 1));
  }
  actions.set_priority(PlayerActions::PlanksConstruction, demand);
  actions.set_priority(PlayerActions::PlanksBoatbuilder, factor);

  /* Food for the mines: iron ore vs. gold ore (coal read but
     overwritten in the original). */
  demand = (resources[Resource::TypeIronOre]);
  value = demand >> 2;
  demand = ((demand << 1) - value);
  demand = AIController::add_score(demand, resources[Resource::TypeGoldOre]);
  factor = (resources[Resource::TypeSteel]);
  factor = (factor - (factor >> 2));
  demand = (demand + factor);
  if (demand >= value) {
    demand -= value;
    if (demand >= 220) demand = 219;
    demand = (AIController::max_score - (demand << 8));
    value = AIController::max_score;
  } else {
    value -= demand;
    if (value >= 220) value = 219;
    value = (AIController::max_score - (value << 8));
    demand = AIController::max_score;
  }

  factor = (resources[Resource::TypeStone]);
  if (factor >= 24) factor = 23;
  factor = (AIController::max_score - (factor << 11));
  actions.set_priority(PlayerActions::FoodStonemine, factor);
  if (factor >= 45000) {
    value >>= 1;
    demand >>= 1;
    if (factor >= 60000) {
      value >>= 1;
      demand >>= 1;
    }
  }
  actions.set_priority(PlayerActions::FoodCoalmine, value);
  actions.set_priority(PlayerActions::FoodIronmine, demand);
  actions.set_priority(PlayerActions::FoodGoldmine,
                       weight < demand ? weight : demand);
}

void
AIController::update_settings() {
  adjust_flags();
  adjust_priorities();
}

/* ---- Statistics (slots 1, 5, 9, 13) ---- */

unsigned int
AIController::building_stock_fill(const Building* b, int i) {
  return (b->get_requested_in_stock(i) + 2 * b->get_res_count_in_stock(i));
}

void
AIController::update_building_stats() {
  /* Fill slot per building type: stock 0 and stock 1
     (-1 none), capacity of stock 1 for the military buildings. */
  static const struct {
    int slot0, slot1, cap1;
  } bld_slots[24] = {
      {-1, -1, 0},  /* NONE */
      {-1, -1, 0},  /* FISHER */
      {-1, -1, 0},  /* LUMBERJACK */
      {0, -1, 0},   /* BOATBUILDER */
      {-1, -1, 0},  /* STONECUTTER */
      {1, -1, 0},   /* STONEMINE */
      {2, -1, 0},   /* COALMINE */
      {3, -1, 0},   /* IRONMINE */
      {4, -1, 0},   /* GOLDMINE */
      {-1, -1, 0},  /* FORESTER */
      {-1, -1, 0},  /* STOCK */
      {-1, 5, 4},   /* HUT */
      {-1, -1, 0},  /* FARM */
      {7, -1, 0},   /* BUTCHER */
      {6, -1, 0},   /* PIGFARM */
      {8, -1, 0},   /* MILL */
      {9, -1, 0},   /* BAKER */
      {-1, 10, 16}, /* SAWMILL */
      {15, 16, 16}, /* STEELSMELTER */
      {11, 12, 16}, /* TOOLMAKER */
      {14, 13, 16}, /* WEAPONSMITH */
      {-1, 5, 8},   /* TOWER */
      {-1, 5, 16},  /* FORTRESS */
      {17, 18, 16}  /* GOLDSMELTER */
  };
  unsigned int fill[21] = {0}, cap[21] = {0};

  for (const Building* b : game->get_buildings()) {
    if (b->get_owner() != player.get_index()) continue;

    if (!b->is_done()) {
      /* Construction material: planks, stone. */
      fill[19] = (fill[19] + building_stock_fill(b, 0));
      cap[19] = (cap[19] + ((2 * b->get_maximum_in_stock(0))));
      fill[20] = (fill[20] + building_stock_fill(b, 1));
      cap[20] = (cap[20] + ((2 * b->get_maximum_in_stock(1))));
      continue;
    }

    int t = b->get_type();
    if (t >= 24) continue;
    if (bld_slots[t].slot0 >= 0) {
      int s = bld_slots[t].slot0;
      fill[s] = (fill[s] + building_stock_fill(b, 0));
      cap[s] = (cap[s] + 16);
    }
    if (bld_slots[t].slot1 >= 0) {
      int s = bld_slots[t].slot1;
      fill[s] = (fill[s] + building_stock_fill(b, 1));
      cap[s] = (cap[s] + bld_slots[t].cap1);
    }
  }

  for (int s = 0; s < 21; s++) {
    unsigned int v;
    if (fill[s] == cap[s]) {
      v = AIController::max_score;
    } else if (cap[s] == 0 || fill[s] > cap[s]) {
      /* Original bug: divu.w traps on 0 and on overflow
         (fill > capacity) leaves 0. Taken as full here. */
      v = AIController::max_score;
    } else {
      v = (static_cast<unsigned int>(fill[s]) * AIController::score_scale) /
          cap[s];
    }
    stock_fill[s] = v;
  }

  /* Serfs idle in inventories by type. */
  for (int t = 0; t < 27; t++) idle_serfs[t] = 0;
  for (const Serf* serf : game->get_serfs()) {
    if (serf->get_state() != Serf::StateIdleInStock) continue;
    if (serf->get_owner() != player.get_index()) continue;
    idle_serfs[serf->get_type()] = (idle_serfs[serf->get_type()] + 1);
  }

  /* Resources in all inventories, plus the emergency reserve. */
  for (int r = 0; r < 26; r++) resources[r] = 0;
  /* Original bug: the original adds these to build_want[7] and
     build_want[9] (A1 already past the cleared array). */
  resources[Resource::TypePlank] =
      (resources[Resource::TypePlank] + (player.get_extra_planks()));
  resources[Resource::TypeStone] =
      (resources[Resource::TypeStone] + (player.get_extra_stone()));
  for (const Inventory* inv : game->get_inventories()) {
    if (static_cast<int>(inv->get_owner()) != player.get_index()) continue;
    for (int r = 25; r >= 0; r--) {
      resources[r] = AIController::add_score(
          resources[r], inv->get_count_of(static_cast<Resource::Type>(r)));
    }
  }
}

/* ---- Building ---- */

int
AIController::check_construction_limit() {
  unsigned int transporters = (idle_serfs[Serf::TypeTransporter]);
  unsigned int generic = (idle_serfs[Serf::TypeGeneric]);

  if ((idle_serfs[Serf::TypeBuilder]) != 0) {
    if ((transporters + generic) < 2) return -1;
  } else {
    if ((resources[Resource::TypeHammer]) == 0) return -1;
    if (generic == 0) return -1;
    if ((generic + transporters) < 3) return -1;
  }

  unsigned int incomplete = 0;
  for (int t = Building::TypeFisher; t <= Building::TypeGoldSmelter; t++) {
    incomplete = (incomplete + player.get_incomplete_building_count(t));
  }

  unsigned int limit =
      (((player.get_completed_building_count(Building::TypeStock)) + 3) << 2);
  unsigned int v = ((resources[Resource::TypePlank]) >> 2) + 6;
  if (v < limit) limit = v;
  v = ((resources[Resource::TypeStone]) >> 1) + 8;
  if (v < limit) limit = v;

  return limit < incomplete ? -1 : 0;
}

/* Road builder parameters set before Road::build_road. */
void
AIController::road_params(int max_cost, int max_step_cost, int next_step_cost,
                          int count, int result) {
  road_max_cost = max_cost;
  road_max_step_cost = max_step_cost;
  road_next_step_cost = next_step_cost;
  road_count = count;
  road_result = result;
}

/* Move the AI cursor by (dc, dr) with wrap-around. */
void
AIController::move_cursor(int dc, int dr) {
  cursor_col = (cursor_col + dc) & map->get_col_mask();
  cursor_row = (cursor_row + dr) & map->get_row_mask();
}

void
AIController::build_building() {
  int mode = 2;
  std::set<AIController::BuildPossibility> allowed = {AIController::BuildSmall,
                                                      AIController::BuildLarge};
  int type = build_building_type;

  static const std::set<int> large_buildings = {
      AIController::SiteStock,        AIController::SiteFarm,
      AIController::SiteButcher,      AIController::SitePigFarm,
      AIController::SiteBaker,        AIController::SiteSawmill,
      AIController::SiteSteelSmelter, AIController::SiteToolMaker,
      AIController::SiteWeaponSmith,  AIController::SiteTower,
      AIController::SiteFortress,     AIController::SiteGoldSmelter,
      AIController::SiteCastle,       AIController::SiteGeologist};
  if (large_buildings.count(type)) {
    if (type >= 24) {
      if (type == 25) {
        build_building_type = 0;
        mode = -1;
        allowed = {AIController::BuildFlag};
      } else if (player.has_castle()) {
        build_building_type = 25;
        mode = 0;
        allowed = {AIController::BuildMine};
      } else {
        mode = 3;
        allowed = {AIController::BuildLarge};
      }
    } else {
      mode = 3;
      allowed = {AIController::BuildLarge};
    }
  } else if (type >= 5 && type < 9) {
    allowed = {AIController::BuildMine};
  }

  unsigned int rating;
  while (true) {
    int category = build_building_type;
    AILocation* loc = best_location(category);
    if (loc == nullptr) return;

    tried_location = loc;
    loc->value = 0;
    cursor_col = loc->col;
    cursor_row = loc->row;
    determine_map_cursor_type();
    if (map_cursor_type < AIController::CursorClearByFlag) continue;
    if (!allowed.count(panel_btn_type)) continue;
    if (no_military &&
        (category == Building::TypeHut || category == Building::TypeTower ||
         category == Building::TypeFortress)) {
      continue;
    }

    scan_points_of_interest();
    rating = (rate_site_dispatch());
    if (rating < (tried_location->value)) {
      /* Never taken: the value was just cleared. */
      bool better = false;
      for (int i = 0; i < AIController::locations_per_category; i++) {
        if (rating < (locations[category][i].value)) {
          better = true;
          break;
        }
      }
      if (better) {
        tried_location->value = rating;
        continue;
      }
    }
    break;
  }

  if (rating == 0) return;

  if (mode < 0) {
    /* Flag only */
    actions.build_flag(map->pos(cursor_col, cursor_row));
    if (rating < 38000) {
      pull_roads_through_flag();
      water_roads = true;
      road_params(0, 0, 0, 0, -1);
    } else {
      water_roads = false;
      road_params(0, 0, 0, 6, -1);
    }
    build_road();
    return;
  }

  road_params(0, 0, 12, road_count, -1);
  if (map_cursor_type != AIController::CursorClear) {
    bool flag_with_paths = true;
    if (map_cursor_type == AIController::CursorClearByFlag) {
      MapPos fp = map->pos((cursor_col + 1) & map->get_col_mask(),
                           (cursor_row + 1) & map->get_row_mask());
      flag_with_paths = map->paths(fp) != 0;
    }
    if (flag_with_paths) {
      road_result = 0;
      road_max_cost = 30;
      road_max_step_cost = 12;
    }
  }

  if (mode == 0) {
    /* Geologist: flag at the building flag position. */
    move_cursor(1, 1);
    if (map_cursor_type >= AIController::CursorClearByPath) {
      if (map_cursor_type == AIController::CursorClearByPath) {
        /* build_flag splits the path. */
        map_cursor_type = AIController::CursorPath;
      }
      actions.build_flag(map->pos(cursor_col, cursor_row));
      if (pull_roads_through_flag() >= 0) {
        road_max_cost = 50;
        road_max_step_cost = 8;
        road_result = 0;
      }
      road_count = 0;
      if (road_max_step_cost != 0) {
        road_max_step_cost = 8;
      } else {
        road_next_step_cost = 8;
      }
      water_roads = false;
      if (build_road() < 0) {
        /* build_flag may have refused. */
        MapPos fpos = map->pos(cursor_col, cursor_row);
        if (map->get_obj(fpos) == Map::ObjectFlag &&
            !game->get_flag(map->get_obj_index(fpos))->has_building()) {
          actions.demolish_flag(fpos);
        }
        return;
      }
    }
    MapPos pos = map->pos(cursor_col, cursor_row);
    if (map->has_flag(pos)) {
      actions.send_geologist(map->get_obj_index(pos));
    }
    return;
  }

  /* Building: raise the threshold for the next one. */
  unsigned int land =
      player.get_land_area() >= 4096 ? 4095 : (player.get_land_area());
  build_threshold =
      AIController::add_score(build_threshold, (12288 - 2 * land));

  actions.build_building(map->pos(cursor_col, cursor_row),
                         static_cast<Building::Type>(build_building_type));
  move_cursor(1, 1);
  if (pull_roads_through_flag() >= 0) {
    road_max_cost = 70;
    road_max_step_cost = 12;
    road_result = 0;
  }
  road_count = 0;
  water_roads = false;
  if (build_road() < 0) {
    MapPos pos = map->pos((cursor_col - 1) & map->get_col_mask(),
                          (cursor_row - 1) & map->get_row_mask());
    /* build_building may have refused. */
    if (is_building_obj(map->get_obj(pos))) {
      actions.demolish_building(pos);
    }
  }
}

void
AIController::want_and_build() {
  if (check_construction_limit() < 0) {
    /* Original bug: the stale want of type 25 (a flag) is tested here. */
    build_want[24] = 0;
    want_flag();
    if (build_want[24] != 0) {
      build_building_type = 25;
      build_building();
      return;
    }
    want_castle();
    if ((build_want[23]) < 10000) {
      scan_sites();
      return;
    }
    build_building_type = 24;
    build_building();
    return;
  }

  for (int i = 0; i < 25; i++) build_want[i] = 0;

  if (player.is_emergency_active()) {
    if (!player.is_emergency_lumberjack_ready() &&
        (player.get_lumberjack_index()) == 0) {
      want_lumberjack();
    }
    if (!player.is_emergency_sawmill_ready() &&
        (player.get_sawmill_index()) == 0) {
      want_sawmill();
    }
    if (!player.is_emergency_stone_ready() &&
        (player.get_stonecutter_index()) == 0) {
      want_stonecutter();
    }
  } else {
    want_flag();
    want_castle();
    want_fisher();
    want_lumberjack();
    want_boatbuilder();
    want_stonecutter();
    want_stonemine();
    want_goldmine();
    want_coalmine();
    want_ironmine();
    want_forester();
    want_hut();
    want_farm();
    want_pigfarm();
    want_mill();
    if ((idle_serfs[Serf::TypeDigger]) == 0 &&
        (resources[Resource::TypeShovel]) == 0) {
      /* No leveling possible. */
      build_want[Building::TypeFarm - 1] = 0;
      build_want[Building::TypePigFarm - 1] = 0;
    } else {
      want_stock();
      want_butcher();
      want_baker();
      want_sawmill();
      want_steelsmelter();
      want_toolmaker();
      want_weaponsmith();
      want_tower();
      want_fortress();
      want_goldsmelter();
    }
  }

  unsigned int best = 0;
  int type = -1;
  for (int t = 1; t <= 25; t++) {
    if ((build_want[t - 1]) > best) {
      best = (build_want[t - 1]);
      type = t;
    }
  }
  if (type < 0) return;
  if (best < (build_threshold)) return;

  build_building_type = type;
  build_damp[type - 1] = (build_damp[type - 1]) >> 1;
  build_building();
}

void
AIController::find_flag_connection_at(MapPos pos, int* budget) {
  cursor_col = map->pos_col(pos);
  cursor_row = map->pos_row(pos);
  int r = find_flag_connection();
  if (r == 0) {
    *budget = 0;
  } else if (r < 0) {
    *budget = (*budget - 600);
  }
}

int
AIController::half_distance(int v) {
  return v < 0 ? -((1 - v) / 2) : v / 2;
}

void
AIController::connect_roads() {
  int budget = 1000;
  int cols = map->get_cols();
  int rows = map->get_rows();

  for (int e = 0; e < 8; e++) {
    AIPosition& pending = conquered_flags[e];
    int* pcol = &pending.col;
    int* prow = &pending.row;
    if (*pcol < 0) break;

    int ecol = *pcol & map->get_col_mask();
    int erow = *prow & map->get_row_mask();
    MapPos epos = map->pos(ecol, erow);

    /* Nearest own flag on the rings 1..16. */
    MapPos pos = epos;
    int ring = -1;
    for (int r = 0; r < 16 && ring < 0; r++) {
      pos = map->move_down_right(pos);
      for (int d = DirectionUp; d >= DirectionRight && ring < 0; d--) {
        for (int s = 0; s <= r; s++) {
          pos = map->move(pos, static_cast<Direction>(d));
          if (map->has_flag(pos) && owner_at(pos) == player_owner()) {
            ring = r;
            break;
          }
        }
      }
    }

    if (ring < 0) {
      budget = (budget - 50);
    } else if (ring < 8) {
      cursor_col = ecol;
      cursor_row = erow;
      road_params(0, 0, 12, 0, -1);
      water_roads = false;
      build_road();
      budget = -1;
    } else {
      /* Flag halfway to the found flag. */
      int dc = (map->pos_col(pos) - ecol) & map->get_col_mask();
      if (dc >= cols / 2) dc -= cols;
      int dr = (map->pos_row(pos) - erow) & map->get_row_mask();
      if (dr >= rows / 2) dr -= rows;
      MapPos mid = map->pos((ecol + half_distance(dc)) & map->get_col_mask(),
                            (erow + half_distance(dr)) & map->get_row_mask());

      bool built = false;
      for (int i = 0; i < 37; i++) {
        MapPos p = map->pos_add_spirally(mid, i);
        cursor_col = map->pos_col(p);
        cursor_row = map->pos_row(p);
        determine_map_cursor_type();
        if (map_cursor_type < AIController::CursorPath ||
            panel_btn_type < AIController::BuildFlag || no_flag) {
          continue;
        }

        actions.build_flag(p);
        cursor_col = ecol;
        cursor_row = erow;
        road_params(0, 0, 12, 0, -1);
        water_roads = false;
        build_road();
        if (map->has_flag(p)) {
          int dummy = budget;
          find_flag_connection_at(p, &dummy);
        }
        budget = -1;
        built = true;
        break;
      }
      if (!built) budget = (budget - 50);
    }

    *pcol = -1;
    *prow = -1;
  }

  if (budget < 0) return;

  if ((idle_serfs[Serf::TypeTransporter] + idle_serfs[Serf::TypeGeneric]) < 2) {
    scan_sites();
    return;
  }

  MapPos pos = static_cast<MapPos>(flag_scan_pos) & (map->get_size() - 1);
  do {
    if (map->has_flag(pos) && owner_at(pos) == player_owner()) {
      find_flag_connection_at(pos, &budget);
    }
    pos = (pos + 1) & (map->get_size() - 1);
    budget = (budget - 1);
  } while (budget >= 0);
  flag_scan_pos = pos;
}

/* ---- Phase machine ---- */

void
AIController::step() {
  if (game->is_paused()) return;

  switch (phase) {
    case AIController::PhasePlaceCastle:
      place_castle();
      return;
    case AIController::PhaseWait:
      wait();
      return;
    case AIController::PhaseRun:
      break;
    default:
      return;
  }

  counter = (counter + 1) % AIController::scheduler_period;
  if (counter % 8) {
    scan_sites();
    return;
  }

  switch (counter / 8) {
    case 0:
      update_settings();
      break;
    case 1:
    case 5:
    case 9:
    case 13:
      update_building_stats();
      break;
    case 2:
    case 6:
    case 10:
    case 11:
    case 14:
      want_and_build();
      break;
    case 3:
      manage_buildings();
      break;
    case 4:
    case 12:
      attack();
      break;
    case 7:
    case 15:
      connect_roads();
      break;
    case 8:
      validate_locations();
      break;
  }
}
