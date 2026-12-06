/*
 * player-actions.h - Shared commands for player control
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

#ifndef SRC_PLAYER_ACTIONS_H_
#define SRC_PLAYER_ACTIONS_H_

#include "src/building.h"
#include "src/inventory.h"
#include "src/map.h"
#include "src/player.h"

class Game;
class Player;
class Inventory;

class PlayerActions {
 public:
  PlayerActions(Game* game, unsigned int player_id)
      : game(game), player_id(player_id) {}

  enum Priority {
    FoodStonemine,
    FoodCoalmine,
    FoodIronmine,
    FoodGoldmine,
    PlanksConstruction,
    PlanksBoatbuilder,
    PlanksToolmaker,
    SteelToolmaker,
    SteelWeaponsmith,
    CoalSteelsmelter,
    CoalGoldsmelter,
    CoalWeaponsmith,
    WheatPigfarm,
    WheatMill,
  };

  enum PriorityGroup {
    FoodPriorities,
    PlanksPriorities,
    SteelPriorities,
    CoalPriorities,
    WheatPriorities,
    ToolPriorities,
    FlagPriorities,
    InventoryPriorities
  };

  enum TransportUpdate {
      ResetDestinations,
      PreserveDestinations
  };

  AttackOptions query_attack(unsigned int target_id) const;
  bool attack(unsigned int target_id, int knights);
  /* Synchronize legacy save fields at the original AI decision points.
     Commands always validate a fresh preview before execution. */
  void remember_attack_target(unsigned int target_id);
  void remember_attack_preview(const AttackOptions& options);
  int promote_serfs_to_knights(int count);
  bool build_flag(MapPos pos);
  bool build_building(MapPos pos, Building::Type type);
  bool build_castle(MapPos pos);
  bool replace_building(MapPos pos, Building::Type type);
  bool build_road(const Road& road);
  bool demolish_flag(MapPos pos);
  bool demolish_building(MapPos pos);
  bool demolish_road(MapPos pos);
  bool pull_roads_through_flag(MapPos pos);
  bool send_geologist(unsigned int flag_id);
  bool set_priority(Priority priority, int value);
  bool set_tool_priority(int tool, int value);
  bool set_knight_occupation(int threat, int minimum, int maximum);
  void change_knight_occupation(int threat, int maximum, int delta);
  void set_send_strongest(bool strongest);
  void cycle_knights(int duration = 2400);
  void set_castle_knights_wanted(int count);
  void change_castle_knights_wanted(int delta);
  void set_serf_to_knight_rate(int rate);
  void reset_priorities(PriorityGroup group);
  void move_resource_priority(bool inventory, int resource, int rank);
  bool set_inventory_resource_mode(
      unsigned int inventory_id, Inventory::Mode mode,
      TransportUpdate transport = ResetDestinations);
  bool set_inventory_serf_mode(unsigned int inventory_id, Inventory::Mode mode,
                               TransportUpdate transport = ResetDestinations);

  unsigned int
  get_player_id() const {
    return player_id;
  }

 protected:
  Game* game;
  unsigned int player_id;
};

#endif  // SRC_PLAYER_ACTIONS_H_
