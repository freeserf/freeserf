/*
 * player-actions.cc - Shared commands for player control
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

#include "src/player-actions.h"

#include <algorithm>

#include "src/game.h"
#include "src/player.h"

bool
PlayerActions::build_flag(MapPos pos) {
  if (pos >= game->get_map()->geom().tile_count()) return false;
  Player* player = game->get_player(player_id);
  if (player == nullptr) return false;
  return game->build_flag(pos, player);
}

bool
PlayerActions::build_castle(MapPos pos) {
  if (pos >= game->get_map()->geom().tile_count()) return false;
  Player* player = game->get_player(player_id);
  if (player == nullptr) return false;
  return game->build_castle(pos, player);
}

bool
PlayerActions::demolish_flag(MapPos pos) {
  if (pos >= game->get_map()->geom().tile_count()) return false;
  Player* player = game->get_player(player_id);
  if (player == nullptr) return false;
  return game->demolish_flag(pos, player);
}

bool
PlayerActions::demolish_building(MapPos pos) {
  if (pos >= game->get_map()->geom().tile_count()) return false;
  Player* player = game->get_player(player_id);
  if (player == nullptr) return false;
  Building* building = game->get_building_at_pos(pos);
  if (building == nullptr) return false;
  return game->demolish_building(pos, player);
}

bool
PlayerActions::demolish_road(MapPos pos) {
  if (pos >= game->get_map()->geom().tile_count()) return false;
  Player* player = game->get_player(player_id);
  if (player == nullptr) return false;
  return game->demolish_road(pos, player);
}

bool
PlayerActions::pull_roads_through_flag(MapPos pos) {
  if (pos >= game->get_map()->geom().tile_count()) return false;
  Player* player = game->get_player(player_id);
  if (player == nullptr) return false;
  return game->pull_roads_through_flag(pos, player);
}

bool
PlayerActions::build_building(MapPos pos, Building::Type type) {
  if (pos >= game->get_map()->geom().tile_count()) return false;
  if (type < Building::TypeFisher || type > Building::TypeCastle) return false;
  Player* player = game->get_player(player_id);
  if (player == nullptr) return false;
  return game->build_building(pos, type, player);
}

bool
PlayerActions::replace_building(MapPos pos, Building::Type type) {
  if (pos >= game->get_map()->geom().tile_count()) return false;
  if (type < Building::TypeFisher || type > Building::TypeCastle) return false;
  Player* player = game->get_player(player_id);
  if (player == nullptr) return false;
  return game->replace_building(pos, type, player);
}

bool
PlayerActions::build_road(const Road& road) {
  Player* player = game->get_player(player_id);
  return player != nullptr && game->build_road(road, player);
}

bool
PlayerActions::send_geologist(unsigned int flag_id) {
  Flag* flag = game->get_flag(flag_id);
  return flag != nullptr && flag->get_owner() == player_id &&
         game->send_geologist(flag);
}

bool
PlayerActions::set_priority(Priority priority, int value) {
  if (value < 0 || value > 65535) return false;
  Player* player = game->get_player(player_id);
  if (player == nullptr) return false;
  switch (priority) {
    case FoodStonemine:
      player->set_food_stonemine(value);
      break;
    case FoodCoalmine:
      player->set_food_coalmine(value);
      break;
    case FoodIronmine:
      player->set_food_ironmine(value);
      break;
    case FoodGoldmine:
      player->set_food_goldmine(value);
      break;
    case PlanksConstruction:
      player->set_planks_construction(value);
      break;
    case PlanksBoatbuilder:
      player->set_planks_boatbuilder(value);
      break;
    case PlanksToolmaker:
      player->set_planks_toolmaker(value);
      break;
    case SteelToolmaker:
      player->set_steel_toolmaker(value);
      break;
    case SteelWeaponsmith:
      player->set_steel_weaponsmith(value);
      break;
    case CoalSteelsmelter:
      player->set_coal_steelsmelter(value);
      break;
    case CoalGoldsmelter:
      player->set_coal_goldsmelter(value);
      break;
    case CoalWeaponsmith:
      player->set_coal_weaponsmith(value);
      break;
    case WheatPigfarm:
      player->set_wheat_pigfarm(value);
      break;
    case WheatMill:
      player->set_wheat_mill(value);
      break;
    default:
      return false;
  }
  return true;
}

bool
PlayerActions::set_tool_priority(int tool, int value) {
  if (game->get_player(player_id) == nullptr) return false;
  if (tool < 0 || tool >= 9 || value < 0 || value > 65535) return false;
  game->get_player(player_id)->set_tool_prio(tool, value);
  return true;
}

bool
PlayerActions::set_knight_occupation(int threat, int minimum, int maximum) {
  if (game->get_player(player_id) == nullptr) return false;
  if (threat < 0 || threat >= 4 || minimum < 0 || maximum > 4 ||
      minimum > maximum)
    return false;
  game->get_player(player_id)->set_knight_occupation(threat, minimum, maximum);
  return true;
}

void
PlayerActions::change_knight_occupation(int threat, int maximum, int delta) {
  if (game->get_player(player_id) == nullptr) return;
  if (threat >= 0 && threat < 4)
    game->get_player(player_id)->change_knight_occupation(threat, maximum,
                                                          delta);
}

void
PlayerActions::set_send_strongest(bool strongest) {
  if (game->get_player(player_id) == nullptr) return;
  Player* player = game->get_player(player_id);
  if (strongest)
    player->set_send_strongest();
  else
    player->drop_send_strongest();
}

void
PlayerActions::cycle_knights(int duration) {
  if (game->get_player(player_id) == nullptr) return;
  game->get_player(player_id)->cycle_knights();
  game->get_player(player_id)->knight_cycle_counter = duration;
}

void
PlayerActions::set_castle_knights_wanted(int count) {
  if (game->get_player(player_id) == nullptr) return;
  game->get_player(player_id)->castle_knights_wanted =
      std::max(0, std::min(count, 99));
}

void
PlayerActions::change_castle_knights_wanted(int delta) {
  if (game->get_player(player_id) == nullptr) return;
  Player* player = game->get_player(player_id);
  if (delta > 0)
    player->increase_castle_knights_wanted();
  else
    player->decrease_castle_knights_wanted();
}

void
PlayerActions::set_serf_to_knight_rate(int rate) {
  if (game->get_player(player_id) == nullptr) return;
  if (rate >= 0 && rate <= 65535)
    game->get_player(player_id)->set_serf_to_knight_rate(rate);
}

void
PlayerActions::reset_priorities(PriorityGroup group) {
  if (game->get_player(player_id) == nullptr) return;
  Player* player = game->get_player(player_id);
  switch (group) {
    case FoodPriorities:
      player->reset_food_priority();
      break;
    case PlanksPriorities:
      player->reset_planks_priority();
      break;
    case SteelPriorities:
      player->reset_steel_priority();
      break;
    case CoalPriorities:
      player->reset_coal_priority();
      break;
    case WheatPriorities:
      player->reset_wheat_priority();
      break;
    case ToolPriorities:
      player->reset_tool_priority();
      break;
    case FlagPriorities:
      player->reset_flag_priority();
      break;
    case InventoryPriorities:
      player->reset_inventory_priority();
      break;
  }
}

void
PlayerActions::move_resource_priority(bool inventory, int resource, int rank) {
  if (game->get_player(player_id) == nullptr) return;
  if (resource < 0 || resource >= 26 || rank < 1 || rank > 26) return;
  Player* player = game->get_player(player_id);
  int* priorities =
      inventory ? player->get_inventory_prio() : player->get_flag_prio();
  int old = priorities[resource];
  int delta = rank > old ? -1 : 1;
  int low = rank > old ? old + 1 : rank;
  int high = rank > old ? rank : old - 1;
  for (int i = 0; i < 26; i++)
    if (priorities[i] >= low && priorities[i] <= high) priorities[i] += delta;
  priorities[resource] = rank;
}

bool
PlayerActions::set_inventory_resource_mode(unsigned int inventory_id,
                                           Inventory::Mode mode,
                                           TransportUpdate transport) {
  Inventory* inventory = game->get_inventory(inventory_id);
  if (inventory == nullptr || inventory->get_owner() != player_id) return false;
  if (mode != Inventory::ModeIn && mode != Inventory::ModeStop &&
      mode != Inventory::ModeOut)
    return false;
  if (transport == ResetDestinations) {
    game->set_inventory_resource_mode(inventory, mode == Inventory::ModeIn ? 0
                                                 : mode == Inventory::ModeStop
                                                     ? 1
                                                     : 2);
  } else {
    inventory->set_res_mode(mode);
    Flag* flag = game->get_flag(inventory->get_flag_index());
    flag->set_accepts_resources(mode == Inventory::ModeIn);
  }
  return true;
}

bool
PlayerActions::set_inventory_serf_mode(unsigned int inventory_id,
                                       Inventory::Mode mode,
                                       TransportUpdate transport) {
  Inventory* inventory = game->get_inventory(inventory_id);
  if (inventory == nullptr || inventory->get_owner() != player_id) return false;
  if (mode != Inventory::ModeIn && mode != Inventory::ModeStop &&
      mode != Inventory::ModeOut)
    return false;
  if (transport == ResetDestinations) {
    game->set_inventory_serf_mode(inventory, mode == Inventory::ModeIn     ? 0
                                             : mode == Inventory::ModeStop ? 1
                                                                           : 2);
  } else {
    inventory->set_serf_mode(mode);
    Flag* flag = game->get_flag(inventory->get_flag_index());
    flag->set_accepts_serfs(mode == Inventory::ModeIn);
  }
  return true;
}

AttackOptions
PlayerActions::query_attack(unsigned int target_id) const {
  if (game->get_player(player_id) == nullptr) return AttackOptions{};
  Building* target = game->get_building(target_id);
  if (target == nullptr || target->get_owner() == player_id)
    return AttackOptions{};
  return game->get_player(player_id)->query_attack(target->get_position());
}

void
PlayerActions::remember_attack_target(unsigned int target_id) {
  if (game->get_player(player_id) == nullptr) return;
  game->get_player(player_id)->building_attacked = target_id;
}

void
PlayerActions::remember_attack_preview(const AttackOptions& options) {
  if (game->get_player(player_id) == nullptr) return;
  Player* player = game->get_player(player_id);
  player->building_attacked = options.target;
  std::copy(std::begin(options.buildings), std::end(options.buildings),
            player->attacking_buildings);
  std::copy(std::begin(options.knights), std::end(options.knights),
            player->attacking_knights);
  player->attacking_building_count = options.building_count;
  player->total_attacking_knights = options.total_knights;
}

bool
PlayerActions::attack(unsigned int target_id, int knights) {
  Building* target = game->get_building(target_id);
  if (target == nullptr || target->get_owner() == player_id ||
      !target->is_done() || !target->is_military() || target->is_burning() ||
      !target->is_active() || target->get_threat_level() != 3 || knights <= 0)
    return false;
  AttackOptions options = query_attack(target_id);
  if (options.building_count == 0 || knights > options.total_knights)
    return false;
  remember_attack_preview(options);
  Player* player = game->get_player(player_id);
  player->knights_attacking = knights;
  player->start_attack();
  return true;
}

int
PlayerActions::promote_serfs_to_knights(int count) {
  return count > 0 && game->get_player(player_id) != nullptr
             ? game->get_player(player_id)->promote_serfs_to_knights(count)
             : 0;
}
