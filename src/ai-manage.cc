/*
 * ai-manage.cc - Computer player: building management, location
 *                validation and attacks (ported from the Amiga original)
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

#include <algorithm>
#include <cstdint>

#include "src/ai-controller.h"
#include "src/ai-internal.h"
#include "src/resource.h"

bool
AIController::is_military_type(Building::Type type) {
  return type == Building::TypeHut || type == Building::TypeTower ||
         type == Building::TypeFortress || type == Building::TypeCastle;
}

/* The original's game.max_building_index: one past the highest allocated
   building index. The building collection does not keep it, so it is
   derived from the allocated buildings. */
unsigned int
AIController::max_building_index() {
  unsigned int max = 0;
  for (const Building* b : game->get_buildings()) {
    if (b == nullptr) continue;
    if (b->get_index() >= max) max = b->get_index() + 1;
  }
  return max;
}

void
AIController::demolish_building(MapPos pos) {
  actions.demolish_building(pos);
}

int
AIController::manage_fisher(Building* building, int budget) {
  for (int i = 1; i <= 64; i++) {
    MapPos pos = map->pos_add_spirally(building->get_position(), i);

    if ((map->type_up(pos) <= Map::TerrainWater3 ||
         map->type_down(pos) <= Map::TerrainWater3) &&
        ai_map_blocked(game, pos) && map->is_in_water(pos) &&
        map->get_res_fish(pos) != 0) {
      return budget - 10;
    }
  }

  demolish_building(building->get_position());
  return -1 - 10;
}

int
AIController::manage_lumberjack(Building* building, int budget) {
  for (int i = 1; i <= 128; i++) {
    MapPos pos = map->pos_add_spirally(building->get_position(), i);
    int obj = map->get_obj(pos);
    if (obj >= Map::ObjectTree0 && obj < Map::ObjectTree0 + 16) {
      return budget - 20;
    }
  }

  demolish_building(building->get_position());
  return -1 - 20;
}

int
AIController::manage_stonecutter(Building* building, int budget) {
  for (int i = 1; i <= 128; i++) {
    MapPos pos = map->pos_add_spirally(building->get_position(), i);
    int obj = map->get_obj(pos);
    if (obj >= Map::ObjectStone0 && obj < Map::ObjectStone0 + 8) {
      return budget - 20;
    }
  }

  demolish_building(building->get_position());
  return -1 - 20;
}

int
AIController::manage_mine(Building* building, int budget,
                          Map::Minerals deposit) {
  for (int i = 1; i <= 32; i++) {
    MapPos pos = map->pos_add_spirally(building->get_position(), i);
    if (map->get_res_type(pos) == deposit) return budget - 5;
  }

  demolish_building(building->get_position());
  return -1 - 5;
}

int
AIController::manage_forester(Building* building, int budget) {
  for (int i = 1; i <= 128; i++) {
    MapPos pos = map->pos_add_spirally(building->get_position(), i);

    if (map->paths(pos) == 0 && !ai_map_blocked(game, pos) &&
        map->get_obj(pos) == Map::ObjectNone &&
        map->type_up(pos) == Map::TerrainGrass1 &&
        map->type_down(pos) == Map::TerrainGrass1) {
      return budget - 20;
    }
  }

  demolish_building(building->get_position());
  return -1 - 20;
}

static const unsigned int stock_thresholds[4][4] = {{15000, 10000, 200, 100},
                                                    {4000, 3000, 200, 100},
                                                    {1000, 600, 200, 100},
                                                    {500, 0, 0, 0}};

bool
AIController::find_res_dest_cb(Flag* flag, void* data) {
  return flag->accepts_resources();
}

bool
AIController::find_serf_dest_cb(Flag* flag, void* data) {
  return flag->accepts_serfs();
}

int
AIController::find_other_resource_inventory(Flag* flag) {
  if (flag->accepts_resources()) return -1;
  return FlagSearch::single(flag, find_res_dest_cb, false, true, nullptr) ? 0
                                                                          : -1;
}

int
AIController::find_other_serf_inventory(Flag* flag) {
  if (flag->accepts_serfs()) return -1;
  return FlagSearch::single(flag, find_serf_dest_cb, true, false, nullptr) ? 0
                                                                           : -1;
}

int
AIController::manage_stock(Building* building, int budget) {
  if (!building->has_serf()) return budget;

  for (int i = 7; i < 7 + 258; i++) {
    MapPos pos = map->pos_add_spirally(building->get_position(), i);
    int obj = map->get_obj(pos);
    if (obj < Map::ObjectSmallBuilding || obj > Map::ObjectCastle) continue;

    Building* mil = game->get_building(map->get_obj_index(pos));
    if (mil->get_owner() != player.get_index() || !mil->is_active() ||
        !is_military_type(mil->get_type())) {
      continue;
    }

    const unsigned int* thr = stock_thresholds[mil->get_threat_level()];
    Flag* flag = game->get_flag(building->get_flag_index());
    Inventory* inv = building->get_inventory();
    ResourceMap r = inv->get_all_resources();

    unsigned int sum = r[Resource::TypeGoldBar];
    sum = AIController::add_score(sum, sum);
    sum = AIController::add_score(sum, r[Resource::TypeSword]);
    sum = AIController::add_score(sum, r[Resource::TypeShield]);
    sum = AIController::add_score(sum, r[Resource::TypeGoldOre]);
    sum = AIController::add_score(sum, sum);
    for (int res = Resource::TypeShovel; res <= Resource::TypePincer; res++) {
      sum = AIController::add_score(sum, r[static_cast<Resource::Type>(res)]);
    }
    sum = AIController::add_score(sum, sum);
    sum = AIController::add_score(sum, r[Resource::TypeIronOre]);
    sum = AIController::add_score(sum, r[Resource::TypeSteel]);
    sum = AIController::add_score(sum, r[Resource::TypeCoal]);
    sum = AIController::add_score(sum, sum);
    sum = AIController::add_score(sum, r[Resource::TypeBoat]);
    sum = AIController::add_score(sum, r[Resource::TypeStone]);
    sum = AIController::add_score(sum, sum);
    sum = AIController::add_score(sum, sum);

    /* Resource mode (res_dir bits 0-1; the original sets the
       bits directly, without the panel's delivery cancelling). */
    Inventory::Mode mode;
    if (sum >= thr[0]) {
      budget -= 100;
      if (find_other_resource_inventory(flag) < 0) {
        mode = Inventory::ModeIn;
      } else if (inv->get_res_mode() == Inventory::ModeOut) {
        mode = Inventory::ModeOut;
      } else if (evacuate_delay >= 10000) {
        mode = Inventory::ModeStop;
      } else {
        evacuate_delay += 9000;
        mode = Inventory::ModeOut;
      }
    } else if (sum >= thr[1]) {
      mode = Inventory::ModeStop;
    } else {
      mode = Inventory::ModeIn;
    }

    actions.set_inventory_resource_mode(inv->get_index(), mode,
                                        PlayerActions::PreserveDestinations);

    /* Serf mode (res_dir bits 2-3) from the generic serfs. */
    size_t serfs = inv->free_serf_count();
    if (serfs >= thr[2]) {
      budget -= 100;

      if (find_other_serf_inventory(flag) < 0) {
        mode = Inventory::ModeIn;
      } else if (inv->get_serf_mode() == Inventory::ModeOut) {
        mode = Inventory::ModeOut;
      } else if (evacuate_delay >= 10000) {
        /* Original bug: A4 = inventory, as above. */
        mode = Inventory::ModeStop;
      } else {
        evacuate_delay += 3000;
        mode = Inventory::ModeOut;
      }
    } else if (serfs >= thr[3]) {
      mode = Inventory::ModeStop;
    } else {
      mode = Inventory::ModeIn;
    }

    actions.set_inventory_serf_mode(inv->get_index(), mode,
                                    PlayerActions::PreserveDestinations);

    return budget - 10;
  }

  return budget - 10;
}

int
AIController::manage_farm(Building* building, int budget) {
  unsigned int food = resources[Resource::TypeFish];
  food = AIController::add_score(food, resources[Resource::TypePig]);
  food = AIController::add_score(food, resources[Resource::TypeMeat]);
  food = AIController::add_score(food, resources[Resource::TypeWheat]);
  food = AIController::add_score(food, resources[Resource::TypeFlour]);
  food = AIController::add_score(food, resources[Resource::TypeBread]);

  if (food < 500) return budget;

  unsigned int max_farms;
  if (food < 600) {
    max_farms = 8;
  } else if (food < 700) {
    max_farms = 7;
  } else if (food < 800) {
    max_farms = 6;
  } else if (food < 900) {
    max_farms = 5;
  } else if (food < 1000) {
    max_farms = 4;
  } else if (food < 1500) {
    max_farms = 3;
  } else if (food < 2000) {
    max_farms = 2;
  } else {
    max_farms = 1;
  }

  unsigned int farms = player.get_completed_building_count(Building::TypeFarm);
  if (max_farms < farms) demolish_building(building->get_position());

  return budget;
}

void
AIController::manage_buildings() {
  int budget = 500;
  unsigned int index = manage_index;
  /* The handlers only start burning buildings, which keeps them
     allocated, so the limit does not change during the walk. */
  unsigned int max_index = max_building_index();

  if (index > max_index) {
    /* The original checks the (unallocated) entry, then wraps. */
    manage_index = 0;
    return;
  }

  while (1) {
    if (index != 0 && (index != 0 && game->get_building(index) != nullptr)) {
      Building* building = game->get_building(index);
      if (!building->is_burning() && building->is_done() &&
          building->get_owner() == player.get_index()) {
        switch (building->get_type()) {
          case Building::TypeFisher:
            budget = manage_fisher(building, budget);
            break;
          case Building::TypeLumberjack:
            budget = manage_lumberjack(building, budget);
            break;
          case Building::TypeStonecutter:
            budget = manage_stonecutter(building, budget);
            break;
          case Building::TypeStoneMine:
            budget = manage_mine(building, budget, Map::MineralsStone);
            break;
          case Building::TypeCoalMine:
            budget = manage_mine(building, budget, Map::MineralsCoal);
            break;
          case Building::TypeIronMine:
            budget = manage_mine(building, budget, Map::MineralsIron);
            break;
          case Building::TypeGoldMine:
            budget = manage_mine(building, budget, Map::MineralsGold);
            break;
          case Building::TypeForester:
            budget = manage_forester(building, budget);
            break;
          case Building::TypeStock:
            budget = manage_stock(building, budget);
            break;
          case Building::TypeFarm:
            budget = manage_farm(building, budget);
            break;
          default:
            break;
        }
      }
    }

    index += 1;
    budget -= 1;
    if (budget < 0) break;
    if (index > max_index) {
      index = 0;
      break;
    }
  }

  manage_index = index;
}

/* Location lists of ai.locations, addressed as the original does: n
   consecutive entries starting at category first. */
AILocation*
AIController::location_entry(int first, int k) {
  int n = first * AIController::locations_per_category + k;
  return &locations[n / AIController::locations_per_category]
                   [n % AIController::locations_per_category];
}

void
AIController::validate_locations_small(int first, int count) {
  for (int k = 0; k < count; k++) {
    AILocation* loc = location_entry(first, k);
    if (loc->value == 0) continue;

    MapPos pos = map->pos(loc->col, loc->row);
    int ok = 0;
    if ((map->has_owner(pos) && map->get_owner(pos) == player.get_index()) &&
        ai_space_from_obj[map->get_obj(pos)] < 2) {
      pos = map->move_right(pos);
      if (ai_space_from_obj[map->get_obj(pos)] < 3) {
        pos = map->move_down(pos);
        if (ai_space_from_obj[map->get_obj(pos)] < 3) {
          pos = map->move_left(pos);
          if (ai_space_from_obj[map->get_obj(pos)] < 3) {
            pos = map->move_up_left(pos);
            if (ai_space_from_obj[map->get_obj(pos)] < 4) {
              pos = map->move_up(pos);
              if (ai_space_from_obj[map->get_obj(pos)] < 4) {
                pos = map->move_right(pos);
                if (ai_space_from_obj[map->get_obj(pos)] < 4) ok = 1;
              }
            }
          }
        }
      }
    }

    if (!ok) loc->value = 0;
  }
}

void
AIController::validate_locations_large(int first, int count) {
  /* Steps from the site and the space limit after each step. */
  static const struct {
    Direction dir;
    unsigned int limit;
  } steps[] = {
      {DirectionRight, 2},  {DirectionDown, 2},      {DirectionLeft, 2},
      {DirectionUpLeft, 2}, {DirectionUp, 2},        {DirectionRight, 2},
      {DirectionRight, 4},  {DirectionDownRight, 4}, {DirectionDown, 4},
      {DirectionDown, 4},   {DirectionLeft, 4},      {DirectionLeft, 4},
      {DirectionUpLeft, 4}, {DirectionUpLeft, 4},    {DirectionUp, 4},
      {DirectionUp, 4},     {DirectionRight, 4},     {DirectionRight, 4}};

  for (int k = 0; k < count; k++) {
    AILocation* loc = location_entry(first, k);
    if (loc->value == 0) continue;

    MapPos pos = map->pos(loc->col, loc->row);
    int ok =
        (map->has_owner(pos) && map->get_owner(pos) == player.get_index()) &&
        ai_space_from_obj[map->get_obj(pos)] < 2;
    for (unsigned int s = 0; ok && s < sizeof(steps) / sizeof(steps[0]); s++) {
      pos = map->move(pos, steps[s].dir);
      if (static_cast<unsigned int>(ai_space_from_obj[map->get_obj(pos)]) >=
          steps[s].limit)
        ok = 0;
    }

    if (!ok) loc->value = 0;
  }
}

void
AIController::validate_locations_end(int first, int count) {
  for (int k = 0; k < count; k++) {
    AILocation* loc = location_entry(first, k);
    if (loc->value == 0) continue;

    MapPos pos = map->pos(loc->col, loc->row);
    if (!map->has_owner(pos) ||
        map->get_owner(pos) == static_cast<unsigned int>(player.get_index()) ||
        ai_space_from_obj[map->get_obj(pos)] < 4) {
      loc->value = 0;
    }
  }
}

void
AIController::validate_locations() {
  validate_locations_small(1, 72);
  validate_locations_small(11, 8);
  validate_locations_small(15, 8);
  validate_locations_large(10, 8);
  validate_locations_large(12, 24);
  validate_locations_large(16, 64);
  validate_locations_end(26, 72);
}

int
AIController::calc_military_ratio() {
  uint64_t own = player.get_total_military_score() *
                 static_cast<uint64_t>(player.get_knight_morale() / 32) / 256;
  uint64_t other = 0;
  for (int i = 0; i < GAME_MAX_PLAYER_COUNT; i++) {
    Player* opponent = game->get_player(i);
    if (opponent != nullptr && opponent != &player) {
      other += opponent->get_total_military_score();
    }
  }
  if (own == 0 || other == 0) return 0;
  return std::min(own * AIController::score_scale / other,
                  static_cast<uint64_t>(AIController::max_score));
}

static const unsigned int attack_factor[17] = {
    500,  700,  1000,  1400,  1900,  2500,  3000,  3500, 4096,
    5000, 7000, 10000, 15000, 21000, 28000, 36000, 45000};

void
AIController::attack() {
  unsigned int ratio = military_ratio;

  if (ratio < 32768) {
    unsigned int value;
    if (ratio >= 8192) {
      value = (ratio - 8192) * 2 + 4096;
    } else {
      value = ratio >> 1;
    }

    /* Original reads past the table for occupation_level > 16. */
    int fi = occupation_level;
    if (fi > 16) fi = 16;
    unsigned int v = (value * attack_factor[fi]) >> 12;
    value = v >= AIController::score_scale ? AIController::max_score : v;

    /* Knights weighted by level (the first add wraps). */
    unsigned int k = (player.get_serf_count(Serf::TypeKnight4) +
                      player.get_serf_count(Serf::TypeKnight3));
    k = AIController::add_score(k, k);
    if (k != AIController::max_score)
      k = AIController::add_score(k, player.get_serf_count(Serf::TypeKnight2));
    if (k != AIController::max_score) k = AIController::add_score(k, k);
    if (k != AIController::max_score) k = AIController::add_score(k, k);
    if (k != AIController::max_score)
      k = AIController::add_score(k, player.get_serf_count(Serf::TypeKnight1));
    if (k < 256) value = ((value * k) >> 8);

    unsigned int intel =
        ((AIController::max_score - (intelligence)) >> 1) + 32768;
    uint64_t p = static_cast<uint64_t>(value) * intel * 2;
    unsigned int hi = std::min(p / AIController::score_scale,
                               static_cast<uint64_t>(AIController::max_score));
    unsigned int chance =
        ((hi * (attack_chance)) / AIController::score_scale) * 2;
    if (chance > AIController::max_score) chance = AIController::max_score;

    if (game->random_int() >= chance) {
      scan_sites();
      return;
    }
  }

  /* Best value of each attack category 26..34. */
  unsigned int w[9];
  for (int c = 0; c < 9; c++) {
    unsigned int best = 0;
    for (int i = 0; i < AIController::locations_per_category; i++) {
      unsigned int val = locations[26 + c][i].value;
      if (val > best) best = val;
    }
    w[c] = best;
  }

  /* Weight categories 31..34 by the resource totals
     (ai.resources). */
  unsigned int stone = resources[Resource::TypeStone];
  unsigned int ironore = resources[Resource::TypeIronOre];
  unsigned int coal = resources[Resource::TypeCoal];
  unsigned int goldore = resources[Resource::TypeGoldOre];
  unsigned int d;
  unsigned int v;

  d = AIController::add_score(coal >> 1, 100);
  d = d >= goldore ? d - goldore : 0;
  if (d >= 400) d = 400;
  d = ((d + 50) << 6);
  v = (d * w[5]) >> 12;
  w[5] = v >= AIController::score_scale ? AIController::max_score : v;

  d = AIController::add_score(coal, 100);
  d = d >= ironore ? d - ironore : 0;
  if (d >= 400) d = 400;
  d = (d << 6);
  v = (d * w[6]) >> 12;
  w[6] = v >= AIController::score_scale ? AIController::max_score : v;

  d = AIController::add_score(ironore, goldore);
  if (d != AIController::max_score) d = AIController::add_score(d, 50);
  d = d >= coal ? d - coal : 0;
  if (d >= 400) d = 400;
  d = (d << 5);
  v = (d * w[7]) >> 12;
  w[7] = v >= AIController::score_scale ? AIController::max_score : v;

  d = stone;
  if (d >= 300) d = 300;
  d = (d << 5);
  v = (d * w[8]) >> 12;
  w[8] = v >= AIController::score_scale ? AIController::max_score : v;

  /* Preferred categories (preferred attack targets) count four times. */
  for (int c = 0; c < 9; c++) {
    if (preferred_attack_categories.count(
            static_cast<AIController::SiteCategory>(
                AIController::SiteAttackSteelWeapons + c))) {
      unsigned int x = AIController::add_score(w[c], w[c]);
      if (x != AIController::max_score) x = AIController::add_score(x, x);
      w[c] = x;
    }
  }

  unsigned int r = game->random_int();
  int cat;
  if (r % 2 != 0) {
    /* Best category. */
    unsigned int best = 0;
    cat = 0;
    for (int c = 0; c < 9; c++) {
      if (w[c] > best) {
        best = w[c];
        cat = c;
      }
    }
    if (best == 0) {
      scan_sites();
      return;
    }
  } else {
    unsigned int sum;
    while (1) {
      sum = 0;
      int overflow = 0;
      for (int c = 0; c < 9; c++) {
        sum += w[c];
        if (sum > AIController::max_score) {
          overflow = 1;
          break;
        }
      }
      if (!overflow) break;
      for (int c = 0; c < 9; c++) w[c] >>= 1;
    }
    if (sum == 0) {
      scan_sites();
      return;
    }

    unsigned int pick = (sum * (r)) / AIController::score_scale;
    unsigned int acc = 0;
    cat = 0;
    for (int c = 0; c < 9; c++) {
      acc += w[c];
      if (pick < acc) break;
      cat += 1;
    }
  }
  build_building_type = cat + 26;

  /* Original: endless when the rating keeps refreshing a slot; the
     port bounds the number of retries. */
  for (int tries = 0; tries < 1000; tries++) {
    AILocation* list = locations[build_building_type];
    AILocation* best_loc = nullptr;
    unsigned int best = 0;
    for (int i = 0; i < AIController::locations_per_category; i++) {
      if (static_cast<unsigned int>(list[i].value) > best) {
        best = list[i].value;
        best_loc = &list[i];
      }
    }
    if (best == 0) return;

    tried_location = best_loc;
    best_loc->value = 0;
    cursor_col = best_loc->col;
    cursor_row = best_loc->row;

    MapPos pos = map->pos(cursor_col, cursor_row);
    if (!map->has_owner(pos) ||
        map->get_owner(pos) == static_cast<unsigned int>(player.get_index())) {
      continue;
    }
    int obj = map->get_obj(pos);
    if (obj < Map::ObjectSmallBuilding || obj > Map::ObjectCastle) continue;

    unsigned int target_id = map->get_obj_index(pos);
    actions.remember_attack_target(target_id);
    Building* target = game->get_building(target_id);

    if (!is_military_type(target->get_type())) continue;
    if (!target->is_active() || target->get_threat_level() != 3) {
      continue;
    }

    /* Own land must be near the target. */
    int near = 0;
    for (int i = 7; i < 7 + 258; i++) {
      MapPos p = map->pos_add_spirally(target->get_position(), i);
      if ((map->has_owner(p) && map->get_owner(p) == player.get_index())) {
        near = 1;
        break;
      }
    }
    if (!near) continue;

    panel_btn_type = AIController::BuildNone;
    scan_points_of_interest();
    unsigned int rating = rate_site_dispatch();

    if (rating < static_cast<unsigned int>(tried_location->value &
                                           AIController::max_score)) {
      int lower = 0;
      for (int i = 0; i < AIController::locations_per_category; i++) {
        if (rating < static_cast<unsigned int>(list[i].value)) {
          lower = 1;
          break;
        }
      }
      if (lower) {
        tried_location->value = rating;
        continue;
      }
    }

    AttackOptions attack = actions.query_attack(target_id);
    actions.remember_attack_preview(attack);

    /* Defenders of the target, weighted 1 << knight level. */
    target = game->get_building(target_id);
    unsigned int def = 0;
    int si = target->get_first_knight();
    while (si != 0) {
      Serf* serf = game->get_serf(si);
      def += 1 << (serf->get_type() - Serf::TypeKnight0);
      si = serf->get_next();
    }
    def %= AIController::score_scale;
    if (target->get_type() == Building::TypeCastle) {
      def = (def * 2);
    }

    /* Original bug: divu by knight_morale overflows (or traps
       on 0); the port saturates. */
    unsigned int morale = player.get_knight_morale();
    unsigned int q = morale ? (static_cast<unsigned int>(def) << 14) / morale
                            : AIController::max_score;
    if (q > AIController::max_score) q = AIController::max_score;
    unsigned int need = (q * (attack_strength)) / AIController::score_scale;
    if (need == 0) need = 1;

    unsigned int score =
        static_cast<unsigned int>(player.get_total_military_score()) << 4;
    unsigned int knights = 0;
    for (int i = 0; i < 5; i++) {
      knights += player.get_serf_count(Serf::TypeKnight0 + i);
    }
    knights %= AIController::score_scale;
    if (knights == 0) return;

    /* Original bug: these divu can overflow (and trap when the
       strength per knight is 0); the need is sign extended. The
       port uses unsigned values, saturates and does not attack
       on a zero divisor. */
    unsigned int per_knight = score / knights;
    if (per_knight > AIController::max_score)
      per_knight = AIController::max_score;
    if (per_knight == 0) return;
    unsigned int n = (static_cast<unsigned int>(need) << 4) / per_knight;
    if (n > AIController::max_score) n = AIController::max_score;
    n += 1;

    if (static_cast<unsigned int>(attack.total_knights) < n) {
      return;
    }
    if (attack.building_count == 0) return;
    actions.attack(target_id, n);
    return;
  }
}
