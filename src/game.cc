/*
 * game.cc - Gameplay related functions
 *
 * Copyright (C) 2013-2017  Jon Lund Steffensen <jonlst@gmail.com>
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

/* The following are functions that concern the gameplay as
   a whole. Functions that only act on a specific game object should
   go in the respective source file. */

#include "src/game.h"

#include <utility>
#include <string>
#include <algorithm>
#include <map>
#include <memory>
#include <sstream>
#include <vector>

#include "src/savegame.h"
#include "src/ai.h"
#include "src/ai-controller.h"
#include "src/human-controller.h"
#include "src/debug.h"
#include "src/log.h"
#include "src/misc.h"
#include "src/mission.h"
#include "src/inventory.h"
#include "src/map.h"
#include "src/map-generator.h"
#include "src/map-geometry.h"

#define GROUND_ANALYSIS_RADIUS  25

Game::Game()
  : map_gold_morale_factor(0)
  , game_speed_save(0)
  , last_tick(0)
  , field_340(0)
  , field_342(0)
  , field_344(0)
  , tutorial_level(0)
  , mission_level(0)
  , map_preserve_bugs(0)
  , land_leader(-1)
  , military_leader(-1)
  , winning_player(-1)
  , game_end_pending(false)
  , ai_damping_ticks(0) {
  players = Players(this);
  flags = Flags(this);
  inventories = Inventories(this);
  buildings = Buildings(this);
  serfs = Serfs(this);

  /* Create NULL-serf */
  serfs.allocate();

  /* Create NULL-building (index 0 is undefined) */
  buildings.allocate();

  /* Create NULL-flag (index 0 is undefined) */
  flags.allocate();

  /* Initialize global lookup tables */
  game_speed = DEFAULT_GAME_SPEED;

  update_map_last_tick = 0;
  update_map_counter = 0;
  update_map_16_loop = 0;
  update_map_initial_pos = 0;
  next_index = 0;

  std::fill(std::begin(player_history_index),
            std::end(player_history_index), 0);
  std::fill(std::begin(player_history_counter),
            std::end(player_history_counter), 0);
  resource_history_index = 0;

  tick = 0;
  const_tick = 0;
  tick_diff = 0;

  max_next_index = 0;
  game_type = GameTypeOnePlayer;
  flag_search_counter = 0;
  game_stats_counter = 0;
  history_counter = 0;

  knight_morale_counter = 0;
  inventory_schedule_counter = 0;

  gold_total = 0;
}

Game::~Game() {
  controllers.clear();
  serfs.clear();
  inventories.clear();
  buildings.clear();
  flags.clear();
  players.clear();
}

/* Clear the serf request bit of all flags and buildings.
   This allows the flag or building to try and request a
   serf again. */
void
Game::clear_serf_request_failure() {
  for (Building *building : buildings) {
    building->clear_serf_request_failure();
  }

  for (Flag *flag : flags) {
    flag->serf_request_clear();
  }
}

void
Game::update_knight_morale() {
  for (Player *player : players) {
    player->update_knight_morale();
    get_controller(player->get_index())->after_morale_update();
  }
}

typedef struct UpdateInventoriesData {
  Resource::Type resource;
  int *max_prio;
  Flag **flags;
} UpdateInventoriesData;

bool
Game::update_inventories_cb(Flag *flag, void *d) {
  UpdateInventoriesData *data = reinterpret_cast<UpdateInventoriesData*>(d);
  int inv = flag->get_search_dir();
  if (data->max_prio[inv] < 255 && flag->has_building()) {
    Building *building = flag->get_building();

    int bld_prio = building->get_max_priority_for_resource(data->resource, 16);
    if (bld_prio > data->max_prio[inv]) {
      data->max_prio[inv] = bld_prio;
      data->flags[inv] = flag;
    }
  }

  return false;
}

/* Update inventories as part of the game progression. Moves the appropriate
   resources that are needed outside of the inventory into the out queue. */
void
Game::update_inventories() {
  const Resource::Type arr_1[] = {
    Resource::TypePlank,
    Resource::TypeStone,
    Resource::TypeSteel,
    Resource::TypeCoal,
    Resource::TypeLumber,
    Resource::TypeIronOre,
    Resource::GroupFood,
    Resource::TypePig,
    Resource::TypeFlour,
    Resource::TypeWheat,
    Resource::TypeGoldBar,
    Resource::TypeGoldOre,
    Resource::TypeNone,
  };

  const Resource::Type arr_2[] = {
    Resource::TypeStone,
    Resource::TypeIronOre,
    Resource::TypeGoldOre,
    Resource::TypeCoal,
    Resource::TypeSteel,
    Resource::TypeGoldBar,
    Resource::GroupFood,
    Resource::TypePig,
    Resource::TypeFlour,
    Resource::TypeWheat,
    Resource::TypeLumber,
    Resource::TypePlank,
    Resource::TypeNone,
  };

  const Resource::Type arr_3[] = {
    Resource::GroupFood,
    Resource::TypeWheat,
    Resource::TypePig,
    Resource::TypeFlour,
    Resource::TypeGoldBar,
    Resource::TypeStone,
    Resource::TypePlank,
    Resource::TypeSteel,
    Resource::TypeCoal,
    Resource::TypeLumber,
    Resource::TypeGoldOre,
    Resource::TypeIronOre,
    Resource::TypeNone,
  };

  /* AI: TODO */

  const Resource::Type *arr = NULL;
  switch (random_int() & 7) {
    case 0: arr = arr_2; break;
    case 1: arr = arr_3; break;
    default: arr = arr_1; break;
  }

  while (arr[0] != Resource::TypeNone) {
    for (Player *player : players) {
      Inventory *invs[256];
      int n = 0;
      for (Inventory *inventory : inventories) {
        if (inventory->get_owner() == player->get_index() &&
            !inventory->is_queue_full()) {
          Inventory::Mode res_dir = inventory->get_res_mode();
          if (res_dir == Inventory::ModeIn || res_dir == Inventory::ModeStop) {
            if (arr[0] == Resource::GroupFood) {
              if (inventory->has_food()) {
                invs[n++] = inventory;
                if (n == 256) break;
              }
            } else if (inventory->get_count_of(arr[0]) != 0) {
              invs[n++] = inventory;
              if (n == 256) break;
            }
          } else { /* Out mode */
            int prio = 0;
            Resource::Type type = Resource::TypeNone;
            for (int i = 0; i < 26; i++) {
              if (inventory->get_count_of((Resource::Type)i) != 0 &&
                  player->get_inventory_prio(i) >= prio) {
                prio = player->get_inventory_prio(i);
                type = (Resource::Type)i;
              }
            }

            if (type != Resource::TypeNone) {
              inventory->add_to_queue(type, 0);
            }
          }
        }
      }

      if (n == 0) continue;

      FlagSearch search(this);

      int max_prio[256];
      Flag *flags_[256];

      for (int i = 0; i < n; i++) {
        max_prio[i] = 0;
        flags_[i] = NULL;
        Flag *flag = flags[invs[i]->get_flag_index()];
        flag->set_search_dir((Direction)i);
        search.add_source(flag);
      }

      UpdateInventoriesData data;
      data.resource = arr[0];
      data.max_prio = max_prio;
      data.flags = flags_;
      search.execute(update_inventories_cb, false, true, &data);

      for (int i = 0; i < n; i++) {
        if (max_prio[i] > 0) {
          Log::Verbose["game"] << " dest for inventory " << i << "found";
          Resource::Type res = (Resource::Type)arr[0];

          Building *dest_bld = flags_[i]->get_building();
          if (!dest_bld->add_requested_resource(res, false)) {
            throw ExceptionFreeserf("Failed to request resource.");
          }

          /* Put resource in out queue */
          Inventory *src_inv = invs[i];
          src_inv->add_to_queue(res, dest_bld->get_flag_index());
        }
      }
    }
    arr += 1;
  }
}

/* Update flags as part of the game progression. */
void
Game::update_flags() {
  for (Flag *flag : flags) {
    flag->update();
  }
}

typedef struct SendSerfToFlagData {
  Inventory *inventory;
  Building *building;
  int serf_type;
  int dest_index;
  Resource::Type res1;
  Resource::Type res2;
} SendSerfToFlagData;

bool
Game::send_serf_to_flag_search_cb(Flag *flag, void *d) {
  if (!flag->has_inventory()) {
    return false;
  }

  SendSerfToFlagData *data = reinterpret_cast<SendSerfToFlagData*>(d);

  /* Inventory reached */
  Building *building = flag->get_building();
  Inventory *inv = building->get_inventory();

  int type = data->serf_type;
  if (type < 0) {
    int knight_type = -1;
    for (int i = 4; i >= -type-1; i--) {
      if (inv->have_serf((Serf::Type)(Serf::TypeKnight0+i))) {
        knight_type = i;
        break;
      }
    }

    if (knight_type >= 0) {
      /* Knight of appropriate type was found. */
      Serf *serf =
              inv->call_out_serf((Serf::Type)(Serf::TypeKnight0+knight_type));

      data->building->knight_request_granted();

      serf->go_out_from_inventory(inv->get_index(),
                                  data->building->get_flag_index(), -1);

      return true;
    } else if (type == -1) {
      /* See if a knight can be created here. */
      if (inv->have_serf(Serf::TypeGeneric) &&
          inv->get_count_of(Resource::TypeSword) > 0 &&
          inv->get_count_of(Resource::TypeShield) > 0) {
        data->inventory = inv;
        return true;
      }
    }
  } else {
    if (inv->have_serf((Serf::Type)type)) {
      if (type != Serf::TypeGeneric || inv->free_serf_count() > 4) {
        Serf *serf = inv->call_out_serf((Serf::Type)type);

        int mode = 0;

        if (type == Serf::TypeGeneric) {
          mode = -2;
        } else if (type == Serf::TypeGeologist) {
          mode = 6;
        } else {
          Building *dest_bld =
                    flag->get_game()->flags[data->dest_index]->get_building();
          dest_bld->serf_request_granted();
          mode = -1;
        }

        serf->go_out_from_inventory(inv->get_index(), data->dest_index, mode);

        return true;
      }
    } else {
      if (data->inventory == NULL &&
          inv->have_serf(Serf::TypeGeneric) &&
          (data->res1 == -1 || inv->get_count_of(data->res1) > 0) &&
          (data->res2 == -1 || inv->get_count_of(data->res2) > 0)) {
        data->inventory = inv;
        /* player_t *player = globals->player[SERF_PLAYER(serf)]; */
        /* game.field_340 = player->cont_search_after_non_optimal_find; */
        return true;
      }
    }
  }

  return false;
}

/* Dispatch serf from (nearest?) inventory to flag. */
bool
Game::send_serf_to_flag(Flag *dest, Serf::Type type, Resource::Type res1,
                        Resource::Type res2) {
  Building *building = NULL;
  if (dest->has_building()) {
    building = dest->get_building();
  }

  /* If type is negative, building is non-NULL. */
  if ((type < 0) && (building != NULL)) {
    Player *player = players[building->get_owner()];
    type = player->get_cycling_serf_type(type);
  }

  SendSerfToFlagData data;
  data.inventory = NULL;
  data.building = building;
  data.serf_type = type;
  data.dest_index = dest->get_index();
  data.res1 = res1;
  data.res2 = res2;

  bool r = FlagSearch::single(dest, send_serf_to_flag_search_cb, true, false,
                              &data);
  if (!r) {
    return false;
  } else if (data.inventory != NULL) {
    Inventory *inventory = data.inventory;
    Serf *serf = inventory->call_out_serf(Serf::TypeGeneric);

    if ((type < 0) && (building != NULL)) {
      /* Knight */
      building->knight_request_granted();

      serf->set_type(Serf::TypeKnight0);
      serf->go_out_from_inventory(inventory->get_index(),
                                  building->get_flag_index(), -1);

      inventory->pop_resource(Resource::TypeSword);
      inventory->pop_resource(Resource::TypeShield);
    } else {
      serf->set_type((Serf::Type)type);

      int mode = 0;

      if (type == Serf::TypeGeologist) {
        mode = 6;
      } else {
        if (building == NULL) {
          return false;
        }
        building->serf_request_granted();
        mode = -1;
      }

      serf->go_out_from_inventory(inventory->get_index(), dest->get_index(),
                                  mode);

      if (res1 != Resource::TypeNone) inventory->pop_resource(res1);
      if (res2 != Resource::TypeNone) inventory->pop_resource(res2);
    }

    return true;
  }

  return true;
}

/* Dispatch geologist to flag. */
bool
Game::send_geologist(Flag *dest) {
  return send_serf_to_flag(dest, Serf::TypeGeologist, Resource::TypeHammer,
                           Resource::TypeNone);
}

/* Update buildings as part of the game progression. */
void
Game::update_buildings() {
  Buildings blds(buildings);
  Buildings::Iterator i = blds.begin();
  while (i != blds.end()) {
    Building *building = *i;
    ++i;
    if (building->update(tick) == Building::UpdateResult::ConstructionReady) {
      get_controller(building->get_owner())->update_construction(*building);
      building->update_construction_requests();
    }
  }
}

/* Update serfs as part of the game progression. */
void
Game::update_serfs() {
  /* Updating a serf can delete other serfs (e.g. a lost fight) or create
     new ones, which invalidates iterators of the collection. Go through
     the indexes taken before and skip serfs deleted in the meantime. */
  std::vector<unsigned int> indexes;
  for (Serf *serf : serfs) {
    indexes.push_back(serf->get_index());
  }

  for (unsigned int index : indexes) {
    Serf *serf = serfs[index];
    if (serf != nullptr && serf->get_index() != 0) {
      serf->update();
    }
  }
}

/* Update historical player statistics for one measure. */
void
Game::record_player_history(int max_level, int aspect,
                            const int history_index[],
                            const Values &values) {
  unsigned int total = 0;
  for (auto value : values) {
    total += value.second;
  }
  total = std::max(1u, total);

  for (int i = 0; i < max_level+1; i++) {
    int mode = (aspect << 2) | i;
    int index = history_index[i];
    for (auto value : values) {
      uint64_t val = value.second;
      players[value.first]->set_player_stat_history(mode, index,
                                           static_cast<int>((100*val)/total));
    }
  }
}

void
Game::set_game_type(int type, int level) {
  game_type = type;
  tutorial_level = (type == GameTypeTutorial) ? level : 0;
  mission_level = (type == GameTypeMission) ? level : 0;
}

/* Calculate whether one player has enough advantage to be
   considered a clear winner regarding one aspect: more than 74 percent,
   counted as (100 * value - 1) / total with the total scaled down to at
   most 0xfffe (Amiga record_player_history @0x895e).
   Return -1 if there is no clear winner. */
int
Game::calculate_clear_winner(const Values &values) {
  Values scaled = values;
  uint64_t total = 0;
  for (auto value : scaled) {
    total += value.second;
  }
  while (total > 0xfffe) {
    total >>= 1;
    for (auto &value : scaled) {
      value.second >>= 1;
    }
  }
  total = std::max<uint64_t>(1, total);

  for (auto value : scaled) {
    uint64_t val = 100 * static_cast<uint64_t>(value.second);
    if (val != 0) val -= 1;
    if (val / total > 74) return value.first;
  }

  return -1;
}

/* Sum of a resource's production history (Amiga history_sum_120). */
static unsigned int
history_sum(Player *player, Resource::Type resource) {
  int *history = player->get_resource_count_history(resource);
  unsigned int sum = 0;
  for (int i = 0; i < 120; i++) {
    sum += history[i];
  }
  return sum;
}

/* The human player completes a tutorial with its goal (Amiga
   update_game_stats @0x86ac). */
void
Game::update_tutorial() {
  Player *player = get_player(0);
  if (winning_player >= 0 || player == nullptr) {
    return;
  }

  bool completed = false;
  switch (tutorial_level) {
    case 1:  // Military buildings
      completed =
        player->get_completed_building_count(Building::TypeHut) != 0 &&
        player->get_completed_building_count(Building::TypeTower) != 0 &&
        player->get_completed_building_count(Building::TypeFortress) != 0;
      break;
    case 2:  // Stone and planks
      completed = history_sum(player, Resource::TypeStone) >= 5 &&
                  history_sum(player, Resource::TypePlank) >= 5;
      break;
    case 3:  // Food
      completed = history_sum(player, Resource::TypeFish) >= 5 &&
                  history_sum(player, Resource::TypeMeat) >= 5 &&
                  history_sum(player, Resource::TypeBread) >= 5;
      break;
    case 4:  // Steel and gold
      completed = history_sum(player, Resource::TypeSteel) >= 5 &&
                  history_sum(player, Resource::TypeGoldBar) >= 5;
      break;
    case 5: {  // Weapons and tools
      unsigned int weapons = history_sum(player, Resource::TypeSword) +
                             history_sum(player, Resource::TypeShield);
      unsigned int tools = 0;
      for (int r = Resource::TypeShovel; r <= Resource::TypePincer; r++) {
        tools += history_sum(player, (Resource::Type)r);
      }
      completed = weapons >= 10 && tools >= 10;
      break;
    }
    default: {  // Conquer the enemy's land
      Player *enemy = get_player(1);
      completed = (enemy == nullptr) || (enemy->get_land_area() == 0);
      break;
    }
  }

  if (completed) {
    winning_player = 0;
    game_end_pending = true;
  }
}

/* A player leading both in land and in military wins once the players
   have 50 building points in total. In a mission, the human player can
   still win after a computer player has (Amiga update_game_stats
   @0x87fc). */
void
Game::update_winner() {
  int building_total = 0;
  for (Player *player : players) {
    building_total += player->get_building_score();
  }
  if (building_total < 50) {
    return;
  }

  /* The leader of both the land and the military. */
  int leader = -1;
  if (land_leader >= 0 && land_leader == military_leader &&
      players[land_leader] != nullptr) {
    leader = land_leader;
  }

  if (winning_player < 0) {
    if (leader >= 0) {
      winning_player = leader;
      game_end_pending = true;
    }
  } else if (winning_player > 0 && game_type == GameTypeMission &&
             leader == 0) {
    winning_player = 0;
    game_end_pending = true;
  }
}

/* The leaders of a save, a bit for each player. */
void
Game::set_score_leader_bits(int bits) {
  land_leader = -1;
  military_leader = -1;
  for (int i = 0; i < 4; i++) {
    if (BIT_TEST(bits, i) && land_leader < 0) land_leader = i;
    if (BIT_TEST(bits, i + 4) && military_leader < 0) military_leader = i;
  }
}

/* Update statistics of the game. */
void
Game::update_game_stats() {
  if (static_cast<int>(game_stats_counter) > tick_diff) {
    game_stats_counter -= tick_diff;
  } else {
    game_stats_counter += 1500 - tick_diff;

    land_leader = -1;
    military_leader = -1;

    int update_level = 0;

    /* Update first level index */
    player_history_index[0] = player_history_index[0]+1 < 112 ?
                              player_history_index[0]+1 : 0;

    player_history_counter[0] -= 1;
    if (player_history_counter[0] < 0) {
      update_level = 1;
      player_history_counter[0] = 3;

      /* Update second level index */
      player_history_index[1] = player_history_index[1]+1 < 112 ?
                                player_history_index[1]+1 : 0;

      player_history_counter[1] -= 1;
      if (player_history_counter[1] < 0) {
        update_level = 2;
        player_history_counter[1] = 4;

        /* Update third level index */
        player_history_index[2] = player_history_index[2]+1 < 112 ?
                                  player_history_index[2]+1 : 0;

        player_history_counter[2] -= 1;
        if (player_history_counter[2] < 0) {
          update_level = 3;

          player_history_counter[2] = 4;

          /* Update fourth level index */
          player_history_index[3] = player_history_index[3]+1 < 112 ?
                                    player_history_index[3]+1 : 0;
        }
      }
    }

    std::map<unsigned int, unsigned int> values;

    /* Store land area stats in history. */
    for (Player *player : players) {
      values[player->get_index()] = player->get_land_area();
    }
    record_player_history(update_level, 1, player_history_index, values);
    land_leader = calculate_clear_winner(values);

    /* Store building stats in history. */
    for (Player *player : players) {
      values[player->get_index()] = player->get_building_score();
    }
    record_player_history(update_level, 2, player_history_index, values);

    /* Store military stats in history. */
    for (Player *player : players) {
      values[player->get_index()] = player->get_military_score();
    }
    record_player_history(update_level, 3, player_history_index, values);
    military_leader = calculate_clear_winner(values);

    /* Store condensed score of all aspects in history. */
    for (Player *player : players) {
      values[player->get_index()] = player->get_score();
    }
    record_player_history(update_level, 0, player_history_index, values);

    if (game_type == GameTypeTutorial) {
      update_tutorial();
    } else {
      update_winner();
    }
  }

  if (static_cast<int>(history_counter) > tick_diff) {
    history_counter -= tick_diff;
  } else {
    history_counter += 6000 - tick_diff;

    int index = resource_history_index;

    for (int res = 0; res < 26; res++) {
      for (Player *player : players) {
        player->update_stats(res);
      }
    }

    resource_history_index = index+1 < 120 ? index+1 : 0;
  }
}

/* Update game state after tick increment. */
void
Game::update() {
  /* Increment tick counters */
  const_tick += 1;

  /* Update tick counters based on game speed */
  last_tick = tick;
  tick += game_speed;
  tick_diff = tick - last_tick;
  ai_damping_ticks += tick_diff;

  clear_serf_request_failure();
  map->update(tick, &init_map_rnd);

  /* Update players */
  for (Player *player : players) {
    player->update();
    get_controller(player->get_index())->after_player_update();
  }

  /* Scheduler of the original (Amiga update_scheduled @0xa864): next_index
     cycles through the slots once per update. Slots 0..31 run the AI site
     scan early in the game, slot 32 the AI build damping and the
     emergency programs unless the game is paused, slots 33..48 the AI
     players' updates. */
  next_index += 1;
  if (next_index >= max_next_index) next_index = 0;
  if (next_index < 32) {
    if (game_speed != 0 && flags.get_max_index() < 50) {
      Player *player = get_player(next_index & 3);
      if (player != nullptr && player->is_in_game()) {
        get_controller(player->get_index())->scan_sites();
      }
    }
  } else if (next_index == 32) {
    if (game_speed != 0) {
      unsigned int elapsed = ai_damping_ticks;
      ai_damping_ticks = 0;
      for (Player *player : players) {
        get_controller(player->get_index())->update_build_damping(elapsed);
      }
      for (Player *player : players) {
        player->update_emergency_program();
      }
    }
  } else {
    /* A slot of a player that is not an AI player, or that loses the
       intelligence roll, passes on to the next slot. */
    while (true) {
      Player *player = get_player((next_index - 33) & 3);
      if (player != nullptr && player->is_in_game() &&
          get_controller(player->get_index())->take_turn()) {
        break;
      }

      next_index += 1;
      if (next_index >= max_next_index) {
        next_index = 0;
        break;
      }
    }
  }

  /* Update knight morale */
  knight_morale_counter -= tick_diff;
  if (knight_morale_counter < 0) {
    update_knight_morale();
    knight_morale_counter += 256;
  }

  /* Schedule resources to go out of inventories */
  inventory_schedule_counter -= tick_diff;
  if (inventory_schedule_counter < 0) {
    update_inventories();
    inventory_schedule_counter += 64;
  }

  update_flags();
  update_buildings();
  update_serfs();
  update_game_stats();
}

/* Pause or unpause the game. */
void
Game::pause() {
  if (game_speed != 0) {
    game_speed_save = game_speed;
    game_speed = 0;
  } else {
    game_speed = game_speed_save;
  }

  Log::Info["game"] << "Game speed: " << game_speed;
}

void
Game::speed_increase() {
  if (game_speed < 40) {
    game_speed += 1;
    Log::Info["game"] << "Game speed: " << game_speed;
  }
}

void
Game::speed_decrease() {
  if (game_speed >= 1) {
    game_speed -= 1;
    Log::Info["game"] << "Game speed: " << game_speed;
  }
}

void
Game::speed_reset() {
  game_speed = DEFAULT_GAME_SPEED;
  Log::Info["game"] << "Game speed: " << game_speed;
}

/* Generate an estimate of the amount of resources in the ground at map pos.*/
void
Game::get_resource_estimate(MapPos pos, int weight, int estimates[5]) {
  if ((map->get_obj(pos) == Map::ObjectNone ||
       map->get_obj(pos) >= Map::ObjectTree0) &&
       map->get_res_type(pos) != Map::MineralsNone) {
    int value = weight * map->get_res_amount(pos);
    estimates[map->get_res_type(pos)] += value;
  }
}

/* Prepare a ground analysis at position. */
void
Game::prepare_ground_analysis(MapPos pos, int estimates[5]) {
  for (int i = 0; i < 5; i++) estimates[i] = 0;

  /* Sample the cursor position with maximum weighting. */
  get_resource_estimate(pos, GROUND_ANALYSIS_RADIUS, estimates);

  /* Move outward in a spiral around the initial pos.
     The weighting of the samples attenuates linearly
     with the distance to the center. */
  for (int i = 0; i < GROUND_ANALYSIS_RADIUS-1; i++) {
    pos = map->move_right(pos);

    for (Direction d : cycle_directions_cw(DirectionDown)) {
      for (int j = 0; j < i+1; j++) {
        get_resource_estimate(pos, GROUND_ANALYSIS_RADIUS-i, estimates);
        pos = map->move(pos, d);
      }
    }
  }

  /* Process the samples. */
  for (int i = 0; i < 5; i++) {
    estimates[i] >>= 4;
    estimates[i] = std::min(estimates[i], 999);
  }
}

bool
Game::road_segment_in_water(MapPos pos, Direction dir) const {
  if (dir > DirectionDown) {
    pos = map->move(pos, dir);
    dir = reverse_direction(dir);
  }

  bool water = false;

  switch (dir) {
    case DirectionRight:
      if (map->type_down(pos) <= Map::TerrainWater3 &&
          map->type_up(map->move_up(pos)) <= Map::TerrainWater3) {
        water = true;
      }
      break;
    case DirectionDownRight:
      if (map->type_up(pos) <= Map::TerrainWater3 &&
          map->type_down(pos) <= Map::TerrainWater3) {
        water = true;
      }
      break;
    case DirectionDown:
      if (map->type_up(pos) <= Map::TerrainWater3 &&
          map->type_down(map->move_left(pos)) <= Map::TerrainWater3) {
        water = true;
      }
      break;
    default:
      NOT_REACHED();
      break;
  }

  return water;
}

/* Test whether a given road can be constructed by player. The final
   destination will be returned in dest, and water will be set if the
   resulting path is a water path.
   This will return success even if the destination does _not_ contain
   a flag, and therefore partial paths can be validated with this function. */
int
Game::can_build_road(const Road &road, const Player *player, MapPos *dest,
                     bool *water) const {
  /* Follow along path to other flag. Test along the way
     whether the path is on ground or in water. */
  MapPos pos = road.get_source();
  int test = 0;

  if (!map->has_owner(pos) || map->get_owner(pos) != player->get_index() ||
      !map->has_flag(pos)) {
    return 0;
  }

  Road::Dirs dirs = road.get_dirs();
  Road::Dirs::const_iterator it = dirs.begin();
  for (; it != dirs.end(); ++it) {
    if (!map->is_road_segment_valid(pos, *it)) {
      return -1;
    }

    if (map->road_segment_in_water(pos, *it)) {
      test |= BIT(1);
    } else {
      test |= BIT(0);
    }

    pos = map->move(pos, *it);

    /* Check that owner is correct, and that only the destination has a flag. */
    if (!map->has_owner(pos) || map->get_owner(pos) != player->get_index() ||
        (map->has_flag(pos) && it != --dirs.end())) {
      return 0;
    }
  }

  MapPos d = pos;
  if (dest != NULL) *dest = d;

  /* Bit 0 indicates a ground path, bit 1 indicates
     water path. Abort if path went through both
     ground and water. */
  bool w = false;
  if (BIT_TEST(test, 1)) {
    w = true;
    if (BIT_TEST(test, 0)) return 0;
  }
  if (water != NULL) *water = w;

  return 1;
}

/* Construct a road spefified by a source and a list of directions. */
bool
Game::build_road(const Road &road, const Player *player) {
  if (road.get_length() == 0) return false;

  MapPos dest = 0;
  bool water_path = false;
  if (!can_build_road(road, player, &dest, &water_path)) {
    return false;
  }
  if (!map->has_flag(dest)) return false;

  Road::Dirs dirs = road.get_dirs();
  Direction out_dir = dirs.front();
  Direction in_dir = reverse_direction(dirs.back());

  /* Actually place road segments */
  if (!map->place_road_segments(road)) return false;

  /* Connect flags */
  Flag *src_flag = get_flag_at_pos(road.get_source());
  Flag *dest_flag = get_flag_at_pos(dest);

  src_flag->link_with_flag(dest_flag, water_path, road.get_length(),
                           in_dir, out_dir);

  return true;
}

void
Game::flag_reset_transport(Flag *flag) {
  /* Clear destination for any serf with resources for this flag. */
  for (Serf *serf : serfs) {
    serf->reset_transport(flag);
  }

  /* Flag. */
  for (Flag *other_flag : flags) {
    flag->reset_transport(other_flag);
  }

  /* Inventories. */
  for (Inventory *inventory : inventories) {
    inventory->reset_queue_for_dest(flag);
  }
}

void
Game::building_remove_player_refs(Building *building) {
  for (PlayerController* observer : input_observers) {
    observer->object_removed(building->get_index(), true);
  }
}

bool
Game::path_serf_idle_to_wait_state(MapPos pos) {
  /* Look through serf array for the corresponding serf. */
  for (Serf *serf : serfs) {
    if (serf->idle_to_wait_state(pos)) {
      return true;
    }
  }

  return false;
}

void
Game::remove_road_forwards(MapPos pos, Direction dir) {
  Direction in_dir = DirectionNone;

  while (true) {
    if (map->get_idle_serf(pos)) {
      path_serf_idle_to_wait_state(pos);
    }

    /* Only serfs moving along the removed road become lost: on the road
       walking or transporting serfs, at the flags only those heading onto
       the removed road (and a delivering serf at the far flag). Other
       serfs, e.g. a lumberjack passing by, are not affected. */
    if (map->has_serf(pos)) {
      Serf *serf = get_serf_at_pos(pos);
      bool walking = (serf->get_state() == Serf::StateWalking ||
                      serf->get_state() == Serf::StateTransporting);
      if (!map->has_flag(pos)) {
        if (walking) {
          serf->set_lost_state();
        }
      } else if (walking || (in_dir != DirectionNone &&
                             serf->get_state() == Serf::StateDelivering)) {
        /* Direction of the removed road at this flag. */
        Direction road_dir = (in_dir == DirectionNone) ?
                             dir : reverse_direction(in_dir);
        int d = serf->get_walking_dir();
        if (d < 0) d += 6;
        if (d == road_dir) {
          serf->set_lost_state();
        }
      }
    }

    if (map->has_flag(pos)) {
      Flag *flag = flags[map->get_obj_index(pos)];
      flag->del_path(reverse_direction(in_dir));
      break;
    }

    in_dir = dir;
    dir = map->remove_road_segment(&pos, dir);
  }
}

bool
Game::demolish_road_(MapPos pos) {
  /* TODO necessary?
  game.player[0]->knight_level_reduced = true;
  game.player[1]->knight_level_reduced = true;
  */

  if (!map->remove_road_backrefs(pos)) {
    /* TODO */
    return false;
  }

  /* Find directions of path segments to be split. */
  Direction path_1_dir = DirectionNone;
  for (Direction d : cycle_directions_cw()) {
    if (map->has_path(pos, d)) {
      path_1_dir = d;
      break;
    }
  }

  Direction path_2_dir = DirectionNone;
  for (int d = path_1_dir+1; d <= DirectionUp; d++) {
    if (map->has_path(pos, (Direction)d)) {
      path_2_dir = (Direction)d;
      break;
    }
  }

  /* If last segment direction is UP LEFT it could
     be to a building and the real path is at UP. */
  if (path_2_dir == DirectionUpLeft && map->has_path(pos, DirectionUp)) {
    path_2_dir = DirectionUp;
  }

  remove_road_forwards(pos, path_1_dir);
  remove_road_forwards(pos, path_2_dir);

  return true;
}

/* Demolish road at position. */
bool
Game::demolish_road(MapPos pos, Player *player) {
  if (!can_demolish_road(pos, player)) return false;

  return demolish_road_(pos);
}

/* For each corner of a flag (between the directions d and d + 1, where
   the flag has no paths): the neighbour and the direction of the path
   segment there that passes the corner. */
static const Direction corner_neighbour[] = {
  DirectionRight, DirectionDown, DirectionLeft,
  DirectionLeft, DirectionUp, DirectionRight
};
static const Direction corner_path[] = {
  DirectionDown, DirectionRight, DirectionDownRight,
  DirectionUp, DirectionLeft, DirectionUpLeft
};

/* A road may be pulled through a flag only when both of its endpoints
   belong to the flag's owner. Land ownership alone is insufficient after
   a military building has been captured. Trace without fill_path_serf_info,
   which wakes idle transporters and changes their state. */
bool
Game::can_pull_road_corner(MapPos pos, Direction dir) const {
  Direction next = turn_direction(dir, 1);
  if (map->has_path(pos, dir) || map->has_path(pos, next)) return false;

  MapPos road_pos = map->move(pos, corner_neighbour[dir]);
  Direction road_dir = corner_path[dir];
  if (!map->has_path(road_pos, road_dir)) return false;

  unsigned int owner = flags[map->get_obj_index(pos)]->get_owner();
  for (size_t steps = 0; steps < map->geom().tile_count(); steps++) {
    if (map->has_flag(road_pos)) {
      const Flag *end = flags[map->get_obj_index(road_pos)];
      const Flag *other = end->has_path(road_dir) ?
                          end->get_other_end_flag(road_dir) : nullptr;
      return end->get_owner() == owner && other != nullptr &&
             other->get_owner() == owner;
    }

    road_pos = map->move(road_pos, road_dir);
    Direction incoming = reverse_direction(road_dir);
    if (map->has_flag(road_pos)) {
      road_dir = incoming;
      continue;
    }

    // Non-flag road tiles must have exactly one continuation.
    road_dir = DirectionNone;
    for (Direction candidate : cycle_directions_cw()) {
      if (candidate == incoming || !map->has_path(road_pos, candidate)) {
        continue;
      }
      if (road_dir != DirectionNone) return false;
      road_dir = candidate;
    }
    if (road_dir == DirectionNone) return false;
  }
  return false;
}

/* Whether an owned road passes the flag at pos around a corner, so that
   the road merge button can be offered for it. */
bool
Game::flag_has_road_corner(MapPos pos) const {
  if (!map->has_flag(pos)) return false;
  for (Direction dir : cycle_directions_cw()) {
    if (can_pull_road_corner(pos, dir)) return true;
  }
  return false;
}

/* Lead friendly roads passing around a corner through the player's flag;
   roads that then start and end at this flag are removed. */
bool
Game::pull_roads_through_flag(MapPos pos, Player *player) {
  if (!map->has_flag(pos) || player == nullptr) return false;
  Flag *flag = flags[map->get_obj_index(pos)];
  if (flag->get_owner() != player->get_index()) return false;

  bool rerouted = false;
  for (Direction dir : cycle_directions_cw()) {
    if (can_pull_road_corner(pos, dir)) {
      reroute_path_corner(pos, dir);
      rerouted = true;
    }
  }
  if (!rerouted) return false;

  for (Direction dir : cycle_directions_ccw()) {
    if (flag->has_path(dir) && flag->get_other_end_flag(dir) == flag) {
      demolish_road(map->move(pos, dir), player);
    }
  }
  return true;
}

/* A road passes the flag at pos between its neighbours in direction dir
   and dir + 1. Lead it through the flag and split it there. */
void
Game::reroute_path_corner(MapPos pos, Direction dir) {
  Direction dir_1 = dir;
  Direction dir_2 = turn_direction(dir, 1);

  map->add_path(pos, dir_1);
  map->add_path(pos, dir_2);

  /* First neighbour: its segment turns from dir + 2 to dir + 3. */
  MapPos pos_1 = map->move(pos, dir_1);
  Direction old_dir = turn_direction(dir_1, 2);
  Direction new_dir = turn_direction(old_dir, 1);
  map->del_path(pos_1, old_dir);
  map->add_path(pos_1, new_dir);
  if (map->has_serf(pos_1)) {
    get_serf_at_pos(pos_1)->path_rerouted(old_dir, new_dir);
  }

  /* Second neighbour: its segment turns from dir + 5 to dir + 4. */
  MapPos pos_2 = map->move(pos, dir_2);
  old_dir = turn_direction(dir_2, 4);
  new_dir = turn_direction(old_dir, -1);
  map->del_path(pos_2, old_dir);
  map->add_path(pos_2, new_dir);
  if (map->has_serf(pos_2)) {
    get_serf_at_pos(pos_2)->path_rerouted(old_dir, new_dir);
  }

  split_path_at_flag(pos, dir_1, dir_2);
}

/* Build flag on existing path. Path must be split in two segments. */
void
Game::build_flag_split_path(MapPos pos) {
  /* Find directions of path segments to be split. */
  Direction path_1_dir = DirectionNone;
  const auto cycle = cycle_directions_cw();
  auto it = cycle.begin();
  for (; it != cycle.end(); ++it) {
    if (map->has_path(pos, *it)) {
      path_1_dir = *it;
      break;
    }
  }

  Direction path_2_dir = DirectionNone;
  ++it;
  for (; it != cycle.end(); ++it) {
    if (map->has_path(pos, *it)) {
      path_2_dir = *it;
      break;
    }
  }

  /* If last segment direction is UP LEFT it could
     be to a building and the real path is at UP. */
  if (path_2_dir == DirectionUpLeft && map->has_path(pos, DirectionUp)) {
    path_2_dir = DirectionUp;
  }

  split_path_at_flag(pos, path_1_dir, path_2_dir);
}

/* Split the path through the flag at pos into the two paths that leave
   the flag in path_1_dir and path_2_dir. */
void
Game::split_path_at_flag(MapPos pos, Direction path_1_dir,
                         Direction path_2_dir) {
  SerfPathInfo path_1_data;
  SerfPathInfo path_2_data;

  Flag::fill_path_serf_info(this, pos, path_1_dir, &path_1_data);
  Flag::fill_path_serf_info(this, pos, path_2_dir, &path_2_data);

  Flag *flag_2 = flags[path_2_data.flag_index];
  Direction dir_2 = path_2_data.flag_dir;

  int select = -1;
  if (flag_2->serf_requested(dir_2)) {
    for (Serf *serf : serfs) {
      if (serf->path_splited(path_1_data.flag_index, path_1_data.flag_dir,
                             path_2_data.flag_index, path_2_data.flag_dir,
                             &select)) {
        break;
      }
    }

    SerfPathInfo *path_data = &path_1_data;
    if (select == 0) path_data = &path_2_data;

    Flag *selected_flag = flags[path_data->flag_index];
    selected_flag->cancel_serf_request(path_data->flag_dir);
  }

  Flag *flag = flags[map->get_obj_index(pos)];

  flag->restore_path_serf_info(path_1_dir, &path_1_data);
  flag->restore_path_serf_info(path_2_dir, &path_2_data);
}

/* Whether a road being built may step from pos in dir onto an existing
   road by placing a flag there, which splits that road (special click of
   the original game): the tile has paths but no flag, and a flag can be
   built on it. */
bool
Game::can_join_road(MapPos pos, Direction dir, const Player *player) const {
  MapPos other_pos = map->move(pos, dir);
  if (map->paths(other_pos) == 0 || map->has_flag(other_pos)) {
    return false;
  }
  if (!map->is_road_segment_valid(pos, dir, true)) {
    return false;
  }
  return can_build_flag(other_pos, player);
}

/* Check whether player can build flag at pos. */
bool
Game::can_build_flag(MapPos pos, const Player *player) const {
  /* Check owner of land */
  if (!map->has_owner(pos) || map->get_owner(pos) != player->get_index()) {
    return false;
  }

  /* Check that land is clear */
  if (Map::map_space_from_obj[map->get_obj(pos)] != Map::SpaceOpen) {
    return false;
  }

  /* Check whether cursor is in water */
  if (map->type_up(pos) <= Map::TerrainWater3 &&
      map->type_down(pos) <= Map::TerrainWater3 &&
      map->type_down(map->move_left(pos)) <= Map::TerrainWater3 &&
      map->type_up(map->move_up_left(pos)) <= Map::TerrainWater3 &&
      map->type_down(map->move_up_left(pos)) <= Map::TerrainWater3 &&
      map->type_up(map->move_up(pos)) <= Map::TerrainWater3) {
    return false;
  }

  /* Check that no flags are nearby */
  for (Direction d : cycle_directions_cw()) {
    if (map->get_obj(map->move(pos, d)) == Map::ObjectFlag) {
      return false;
    }
  }

  return true;
}

/* Build flag at pos. */
bool
Game::build_flag(MapPos pos, Player *player) {
  if (!can_build_flag(pos, player)) {
    return false;
  }

  return place_flag(pos, player);
}

/* Build a flag without checking the site. */
bool
Game::place_flag(MapPos pos, Player *player) {
  Flag *flag = flags.allocate();
  if (flag == NULL) return false;

  flag->set_owner(player->get_index());
  flag->set_position(pos);
  map->set_object(pos, Map::ObjectFlag, flag->get_index());

  if (map->paths(pos) != 0) {
    build_flag_split_path(pos);
  }

  return true;
}

/* Check whether military buildings are allowed at pos. */
bool
Game::can_build_military(MapPos pos, bool ignore_pos) const {
  /* Check that no military buildings are nearby (ignore_pos: other than
     the one at pos, which is replaced). */
  for (int i = ignore_pos ? 1 : 0; i < 1+6+12; i++) {
    MapPos p = map->pos_add_spirally(pos, i);
    if (map->get_obj(p) >= Map::ObjectSmallBuilding &&
        map->get_obj(p) <= Map::ObjectCastle) {
      const Building *bld = buildings[map->get_obj_index(p)];
      if (bld->is_military()) {
        return false;
      }
    }
  }

  return true;
}

/* Return the height that is needed before a large building can be built.
   Returns negative if the needed height cannot be reached. */
int
Game::get_leveling_height(MapPos pos) const {
  /* Find min and max height */
  int h_min = 31;
  int h_max = 0;
  for (int i = 0; i < 12; i++) {
    MapPos p = map->pos_add_spirally(pos, 7+i);
    int h = map->get_height(p);
    if (h_min > h) h_min = h;
    if (h_max < h) h_max = h;
  }

  /* Adjust for height of adjacent unleveled buildings */
  for (int i = 0; i < 18; i++) {
    MapPos p = map->pos_add_spirally(pos, 19+i);
    if (map->get_obj(p) == Map::ObjectLargeBuilding) {
      const Building *bld = buildings[map->get_obj_index(p)];
      if (bld->is_leveling()) { /* Leveling in progress */
        int h = bld->get_level();
        if (h_min > h) h_min = h;
        if (h_max < h) h_max = h;
      }
    }
  }

  /* Return if height difference is too big */
  if (h_max - h_min >= 9) return -1;

  /* Calculate "mean" height. Height of center is added twice. */
  int h_mean = map->get_height(pos);
  for (int i = 0; i < 7; i++) {
    MapPos p = map->pos_add_spirally(pos, i);
    h_mean += map->get_height(p);
  }
  h_mean >>= 3;

  /* Calcualte height after leveling */
  int h_new_min = std::max((h_max > 4) ? (h_max - 4) : 1, 1);
  int h_new_max = h_min + 4;
  int h_new = clamp(h_new_min, h_mean, h_new_max);

  return h_new;
}

bool
Game::map_types_within(MapPos pos, Map::Terrain low, Map::Terrain high) const {
  if ((map->type_up(pos) >= low &&
       map->type_up(pos) <= high) &&
      (map->type_down(pos) >= low &&
       map->type_down(pos) <= high) &&
      (map->type_down(map->move_left(pos)) >= low &&
       map->type_down(map->move_left(pos)) <= high) &&
      (map->type_up(map->move_up_left(pos)) >= low &&
       map->type_up(map->move_up_left(pos)) <= high) &&
      (map->type_down(map->move_up_left(pos)) >= low &&
       map->type_down(map->move_up_left(pos)) <= high) &&
      (map->type_up(map->move_up(pos)) >= low &&
       map->type_up(map->move_up(pos)) <= high)) {
    return true;
  }

  return false;
}

/* Checks whether a small building is possible at position.*/
bool
Game::can_build_small(MapPos pos) const {
  return map_types_within(pos, Map::TerrainGrass0, Map::TerrainGrass3);
}

/* Checks whether a mine is possible at position. */
bool
Game::can_build_mine(MapPos pos) const {
  bool can_build = false;

  Map::Terrain types[] = {
    map->type_down(pos),
    map->type_up(pos),
    map->type_down(map->move_left(pos)),
    map->type_up(map->move_up_left(pos)),
    map->type_down(map->move_up_left(pos)),
    map->type_up(map->move_up(pos))
  };

  for (int i = 0; i < 6; i++) {
    if (types[i] >= Map::TerrainTundra0 && types[i] <= Map::TerrainSnow0) {
      can_build = true;
    } else if (!(types[i] >= Map::TerrainGrass0 &&
                 types[i] <= Map::TerrainGrass3)) {
      return false;
    }
  }

  return can_build;
}

/* Checks whether a large building is possible at position. */
bool
Game::can_build_large(MapPos pos) const {
  /* Check that surroundings are passable by serfs. */
  for (int i = 0; i < 6; i++) {
    MapPos p = map->pos_add_spirally(pos, 1+i);
    Map::Space s = Map::map_space_from_obj[map->get_obj(p)];
    if (s >= Map::SpaceSemipassable) return false;
  }

  /* Check that buildings in the second shell aren't large or castle. */
  for (int i = 0; i < 12; i++) {
    MapPos p = map->pos_add_spirally(pos, 7+i);
    if (map->get_obj(p) >= Map::ObjectLargeBuilding &&
        map->get_obj(p) <= Map::ObjectCastle) {
      return false;
    }
  }

  /* Check if center hexagon is not type grass. */
  if (map->type_up(pos) != Map::TerrainGrass1 ||
      map->type_down(pos) != Map::TerrainGrass1 ||
      map->type_down(map->move_left(pos)) != Map::TerrainGrass1 ||
      map->type_up(map->move_up_left(pos)) != Map::TerrainGrass1 ||
      map->type_down(map->move_up_left(pos)) != Map::TerrainGrass1 ||
      map->type_up(map->move_up(pos)) != Map::TerrainGrass1) {
    return false;
  }

  /* Check that leveling is possible */
  int r = get_leveling_height(pos);
  if (r < 0) return false;

  return true;
}

/* Checks whether a castle can be built by player at position. */
bool
Game::can_build_castle(MapPos pos, const Player *player) const {
  if (player->has_castle()) return false;

  /* Check owner of land around position */
  for (int i = 0; i < 7; i++) {
    MapPos p = map->pos_add_spirally(pos, i);
    if (map->has_owner(p)) return false;
  }

  /* Check that land is clear at position */
  if (Map::map_space_from_obj[map->get_obj(pos)] != Map::SpaceOpen ||
      map->paths(pos) != 0) {
    return false;
  }

  MapPos flag_pos = map->move_down_right(pos);

  /* Check that land is clear at position */
  if (Map::map_space_from_obj[map->get_obj(flag_pos)] != Map::SpaceOpen ||
      map->paths(flag_pos) != 0) {
    return false;
  }

  if (!can_build_large(pos)) return false;

  return true;
}

/* Check whether player is allowed to build anything
   at position. To determine if the initial castle can
   be built use can_build_castle() instead.

   TODO Existing buildings at position should be
   disregarded so this can be used to determine what
   can be built after the existing building has been
   demolished. */
bool
Game::can_player_build(MapPos pos, const Player *player) const {
  if (!player->has_castle()) return false;

  /* Check owner of land around position */
  for (int i = 0; i < 7; i++) {
    MapPos p = map->pos_add_spirally(pos, i);
    if (!map->has_owner(p) || map->get_owner(p) != player->get_index()) {
      return false;
    }
  }

  /* Check whether cursor is in water */
  if (map->type_up(pos) <= Map::TerrainWater3 &&
      map->type_down(pos) <= Map::TerrainWater3 &&
      map->type_down(map->move_left(pos)) <= Map::TerrainWater3 &&
      map->type_up(map->move_up_left(pos)) <= Map::TerrainWater3 &&
      map->type_down(map->move_up_left(pos)) <= Map::TerrainWater3 &&
      map->type_up(map->move_up(pos)) <= Map::TerrainWater3) {
    return false;
  }

  /* Check that no paths are blocking. */
  if (map->paths(pos) != 0) return false;

  return true;
}

/* Checks whether a building of the specified type is possible at
   position. */
bool
Game::can_build_building(MapPos pos, Building::Type type,
                         const Player *player) const {
  if (!can_player_build(pos, player)) return false;

  /* Check that space is clear */
  if (Map::map_space_from_obj[map->get_obj(pos)] != Map::SpaceOpen) {
    return false;
  }

  /* Check that building flag is possible if it
     doesn't already exist. */
  MapPos flag_pos = map->move_down_right(pos);
  if (!map->has_flag(flag_pos) && !can_build_flag(flag_pos, player)) {
    return false;
  }

  /* Check if building size is possible. */
  switch (type) {
    case Building::TypeFisher:
    case Building::TypeLumberjack:
    case Building::TypeBoatbuilder:
    case Building::TypeStonecutter:
    case Building::TypeForester:
    case Building::TypeHut:
    case Building::TypeMill:
      if (!can_build_small(pos)) return false;
      break;
    case Building::TypeStoneMine:
    case Building::TypeCoalMine:
    case Building::TypeIronMine:
    case Building::TypeGoldMine:
      if (!can_build_mine(pos)) return false;
      break;
    case Building::TypeStock:
    case Building::TypeFarm:
    case Building::TypeButcher:
    case Building::TypePigFarm:
    case Building::TypeBaker:
    case Building::TypeSawmill:
    case Building::TypeSteelSmelter:
    case Building::TypeToolMaker:
    case Building::TypeWeaponSmith:
    case Building::TypeTower:
    case Building::TypeFortress:
    case Building::TypeGoldSmelter:
      if (!can_build_large(pos)) return false;
      break;
    default:
      NOT_REACHED();
      break;
  }

  /* Check if military building is possible */
  if ((type == Building::TypeHut ||
       type == Building::TypeTower ||
       type == Building::TypeFortress) &&
      !can_build_military(pos)) {
    return false;
  }

  return true;
}

/* Build building at position. */
bool
Game::build_building(MapPos pos, Building::Type type, Player *player) {
  if (!can_build_building(pos, type, player)) {
    return false;
  }

  if (type == Building::TypeStock) {
    /* TODO Check that more stocks are allowed to be built */
  }

  return place_building(pos, type, player) != nullptr;
}

/* Build a building and its flag without checking the site, as the
   original's game_build_building, which relies on the map cursor type. */
Building *
Game::place_building(MapPos pos, Building::Type type, Player *player) {
  Building *bld = buildings.allocate();
  if (bld == NULL) {
    return nullptr;
  }

  Flag *flag = get_flag_at_pos(map->move_down_right(pos));
  if (flag == NULL) {
    if (!place_flag(map->move_down_right(pos), player)) {
      buildings.erase(bld->get_index());
      return nullptr;
    }
    flag = get_flag_at_pos(map->move_down_right(pos));
  }
  unsigned int flg_index = flag->get_index();

  bld->set_level(get_leveling_height(pos));
  bld->set_position(pos);
  Map::Object map_obj = bld->start_building(type);
  player->building_founded(bld);
  player->designate_emergency_building(bld);

  bool split_path = false;
  if (map->get_obj(map->move_down_right(pos)) != Map::ObjectFlag) {
    flag->set_owner(player->get_index());
    split_path = (map->paths(map->move_down_right(pos)) != 0);
  } else {
    flg_index = map->get_obj_index(map->move_down_right(pos));
    flag = flags[flg_index];
  }

  flag->set_position(map->move_down_right(pos));

  bld->link_flag(flg_index);
  flag->link_building(bld);

  flag->clear_flags();

  map->clear_idle_serf(pos);

  map->set_object(pos, map_obj, bld->get_index());
  map->add_path(pos, DirectionDownRight);

  if (map->get_obj(map->move_down_right(pos)) != Map::ObjectFlag) {
    map->set_object(map->move_down_right(pos), Map::ObjectFlag, flg_index);
    map->add_path(map->move_down_right(pos), DirectionUpLeft);
  }

  if (split_path) build_flag_split_path(map->move_down_right(pos));

  return bld;
}

/* Build castle at position. */
bool
Game::build_castle(MapPos pos, Player *player) {
  if (!can_build_castle(pos, player)) {
    return false;
  }

  Inventory *inventory = inventories.allocate();
  if (inventory == NULL) {
    return false;
  }

  Building *castle = buildings.allocate();
  if (castle == NULL) {
    inventories.erase(inventory->get_index());
    return false;
  }

  Flag *flag = flags.allocate();
  if (flag == NULL) {
    buildings.erase(castle->get_index());
    inventories.erase(inventory->get_index());
    return false;
  }

  castle->set_inventory(inventory);

  inventory->set_building_index(castle->get_index());
  inventory->set_flag_index(flag->get_index());
  inventory->set_owner(player->get_index());
  inventory->apply_supplies_preset(player->get_initial_supplies());

  /* Supplies of the tutorials (Amiga game_build_castle @0x15574). */
  if (game_type == GameTypeTutorial) {
    switch (tutorial_level) {
      case 2:
        inventory->set_count_of(Resource::TypeLumber, 0);
        break;
      case 3:
        inventory->set_count_of(Resource::TypePig, 0);
        inventory->set_count_of(Resource::TypeWheat, 0);
        inventory->set_count_of(Resource::TypeFlour, 0);
        break;
      case 4:
        inventory->set_count_of(Resource::TypeIronOre, 0);
        inventory->set_count_of(Resource::TypeCoal, 0);
        inventory->set_count_of(Resource::TypeGoldOre, 0);
        break;
      case 5:
        inventory->set_count_of(Resource::TypeSteel, 200);
        inventory->set_count_of(Resource::TypeCoal, 200);
        break;
      case 6:
        inventory->set_count_of(Resource::TypeGoldBar, 30);
        break;
      default:
        break;
    }
  }

  /* Reserve of the emergency program: 7 planks and 2 stones are kept back
     from the castle (Amiga game_build_castle @0x155de). */
  unsigned int planks = std::min(7u,
                                 inventory->get_count_of(Resource::TypePlank));
  unsigned int stone = std::min(2u,
                                inventory->get_count_of(Resource::TypeStone));
  inventory->set_count_of(Resource::TypePlank,
                          inventory->get_count_of(Resource::TypePlank) -
                          planks);
  inventory->set_count_of(Resource::TypeStone,
                          inventory->get_count_of(Resource::TypeStone) -
                          stone);
  player->start_emergency_program(planks, stone);

  add_gold_total(static_cast<int>(
    inventory->get_count_of(Resource::TypeGoldBar)));
  add_gold_total(static_cast<int>(
    inventory->get_count_of(Resource::TypeGoldOre)));

  castle->set_position(pos);
  flag->set_position(map->move_down_right(pos));
  castle->set_owner(player->get_index());
  castle->start_building(Building::TypeCastle);

  flag->set_owner(player->get_index());
  flag->set_accepts_serfs(true);
  flag->set_has_inventory();
  flag->set_accepts_resources(true);
  castle->link_flag(flag->get_index());
  flag->link_building(castle);

  map->set_object(pos, Map::ObjectCastle, castle->get_index());
  map->add_path(pos, DirectionDownRight);

  map->set_object(map->move_down_right(pos), Map::ObjectFlag,
                  flag->get_index());
  map->add_path(map->move_down_right(pos), DirectionUpLeft);

  /* Level land in hexagon below castle */
  int h = get_leveling_height(pos);
  map->set_height(pos, h);
  for (Direction d : cycle_directions_cw()) {
    map->set_height(map->move(pos, d), h);
  }

  update_land_ownership(pos);

  player->building_founded(castle);

  castle->update_military_flag_state();

  return true;
}

void
Game::flag_remove_player_refs(Flag *flag) {
  for (PlayerController* observer : input_observers) {
    observer->object_removed(flag->get_index(), false);
  }
}

/* Check whether road can be demolished. */
bool
Game::can_demolish_road(MapPos pos, const Player *player) const {
  if (!map->has_owner(pos) || map->get_owner(pos) != player->get_index()) {
    return false;
  }

  if (map->paths(pos) == 0 ||
      map->has_flag(pos) ||
      map->has_building(pos)) {
    return false;
  }

  return true;
}

/* Check whether flag can be demolished. */
bool
Game::can_demolish_flag(MapPos pos, const Player *player) const {
  if (map->get_obj(pos) != Map::ObjectFlag) return false;

  const Flag *flag = flags[map->get_obj_index(pos)];

  if (flag->has_building()) {
    return false;
  }

  if (map->paths(pos) == 0) return true;

  if (flag->get_owner() != player->get_index()) return false;

  return flag->can_demolish();
}

bool
Game::demolish_flag_(MapPos pos) {
  /* Handle any serf at pos. */
  if (map->has_serf(pos)) {
    Serf *serf = get_serf_at_pos(pos);
    serf->flag_deleted(pos);
  }

  Flag *flag = flags[map->get_obj_index(pos)];
  if (flag->has_building()) {
    throw ExceptionFreeserf("Failed to demolish flag with building.");
  }

  flag_remove_player_refs(flag);

  /* Handle connected flag. */
  flag->merge_paths(pos);

  /* Update serfs with reference to this flag. */
  for (Serf *serf : serfs) {
    serf->path_merged(flag);
  }

  map->set_object(pos, Map::ObjectNone, 0);

  /* Remove resources from flag. */
  flag->remove_all_resources();

  flags.erase(flag->get_index());

  return true;
}

/* Demolish flag at pos. */
bool
Game::demolish_flag(MapPos pos, Player *player) {
  if (!can_demolish_flag(pos, player)) return false;

  return demolish_flag_(pos);
}

bool
Game::demolish_building_(MapPos pos) {
  Building *building = buildings[map->get_obj_index(pos)];
  if (building->burnup()) {
    building_remove_player_refs(building);

    /* Remove path to building. */
    map->del_path(pos, Direction::DirectionDownRight);
    map->del_path(map->move_down_right(pos), Direction::DirectionUpLeft);

    /* Disconnect flag. */
    unsigned int flag_index = building->get_flag_index();
    if (flag_index > 0) {
      Flag *flag = flags[flag_index];
      flag->unlink_building();
      building->unlink_flag();
      flag_reset_transport(flag);
    }

    return true;
  }

  return false;
}

/* Demolish building at pos. */
bool
Game::demolish_building(MapPos pos, Player *player) {
  Building *building = buildings[map->get_obj_index(pos)];

  if (building->get_owner() != player->get_index()) return false;
  if (building->is_burning()) return false;

  return demolish_building_(pos);
}

/* Map pos is lost to the owner, demolish everything. */
void
Game::surrender_land(MapPos pos) {
  /* Remove building. */
  if (map->get_obj(pos) >= Map::ObjectSmallBuilding &&
      map->get_obj(pos) <= Map::ObjectCastle) {
    demolish_building_(pos);
  }

  if (!map->has_flag(pos) && map->paths(pos) != 0) {
    demolish_road_(pos);
  }

  int remove_roads = map->has_flag(pos);

  /* Remove roads and building around pos. */
  for (Direction d : cycle_directions_cw()) {
    MapPos p = map->move(pos, d);

    if (map->get_obj(p) >= Map::ObjectSmallBuilding &&
        map->get_obj(p) <= Map::ObjectCastle) {
      demolish_building_(p);
    }

    if (remove_roads &&
        (map->paths(p) & BIT(reverse_direction(d)))) {
      demolish_road_(p);
    }
  }

  /* Remove flag. */
  if (map->get_obj(pos) == Map::ObjectFlag) {
    demolish_flag_(pos);
  }
}

/* Initialize land ownership for whole map. */
void
Game::init_land_ownership() {
  for (Building *building : buildings) {
    if (building->is_military()) {
      update_land_ownership(building->get_position());
    }
  }
}

/* Update land ownership around map position. */
void
Game::update_land_ownership(MapPos init_pos) {
  /* Currently the below algorithm will only work when
     both influence_radius and calculate_radius are 8. */
  const int influence_radius = 8;
  const int influence_diameter = 1 + 2*influence_radius;

  int calculate_radius = influence_radius;
  int calculate_diameter = 1 + 2*calculate_radius;

  size_t temp_arr_size = calculate_diameter * calculate_diameter *
                         players.size();
  std::unique_ptr<int[]> temp_arr =
    std::unique_ptr<int[]>(new int[temp_arr_size]());

  const int military_influence[] = {
    0, 1, 2, 4, 7, 12, 18, 29, -1, -1,  /* hut */
    0, 3, 5, 8, 11, 15, 22, 30, -1, -1,  /* tower */
    0, 6, 10, 14, 19, 23, 27, 31, -1, -1  /* fortress */
  };

  const int map_closeness[] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0,
    1, 2, 2, 2, 2, 2, 2, 2, 2, 1, 0, 0, 0, 0, 0, 0, 0,
    1, 2, 3, 3, 3, 3, 3, 3, 3, 2, 1, 0, 0, 0, 0, 0, 0,
    1, 2, 3, 4, 4, 4, 4, 4, 4, 3, 2, 1, 0, 0, 0, 0, 0,
    1, 2, 3, 4, 5, 5, 5, 5, 5, 4, 3, 2, 1, 0, 0, 0, 0,
    1, 2, 3, 4, 5, 6, 6, 6, 6, 5, 4, 3, 2, 1, 0, 0, 0,
    1, 2, 3, 4, 5, 6, 7, 7, 7, 6, 5, 4, 3, 2, 1, 0, 0,
    1, 2, 3, 4, 5, 6, 7, 8, 8, 7, 6, 5, 4, 3, 2, 1, 0,
    1, 2, 3, 4, 5, 6, 7, 8, 9, 8, 7, 6, 5, 4, 3, 2, 1,
    0, 1, 2, 3, 4, 5, 6, 7, 8, 8, 7, 6, 5, 4, 3, 2, 1,
    0, 0, 1, 2, 3, 4, 5, 6, 7, 7, 7, 6, 5, 4, 3, 2, 1,
    0, 0, 0, 1, 2, 3, 4, 5, 6, 6, 6, 6, 5, 4, 3, 2, 1,
    0, 0, 0, 0, 1, 2, 3, 4, 5, 5, 5, 5, 5, 4, 3, 2, 1,
    0, 0, 0, 0, 0, 1, 2, 3, 4, 4, 4, 4, 4, 4, 3, 2, 1,
    0, 0, 0, 0, 0, 0, 1, 2, 3, 3, 3, 3, 3, 3, 3, 2, 1,
    0, 0, 0, 0, 0, 0, 0, 1, 2, 2, 2, 2, 2, 2, 2, 2, 1,
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1
  };

  /* Find influence from buildings in 33*33 square
     around the center. */
  for (int i = -(influence_radius+calculate_radius);
       i <= influence_radius+calculate_radius; i++) {
    for (int j = -(influence_radius+calculate_radius);
         j <= influence_radius+calculate_radius; j++) {
      MapPos pos = map->pos_add(init_pos, j, i);

      if (map->get_obj(pos) >= Map::ObjectSmallBuilding &&
          map->get_obj(pos) <= Map::ObjectCastle &&
          map->has_path(pos,
                   DirectionDownRight)) {  // TODO(_): Why wouldn't this be set?
        Building *building = get_building_at_pos(pos);
        int mil_type = -1;

        if (building->get_type() == Building::TypeCastle) {
          /* Castle has military influence even when not done. */
          mil_type = 2;
        } else if (building->is_done() && building->is_active()) {
          switch (building->get_type()) {
            case Building::TypeHut: mil_type = 0; break;
            case Building::TypeTower: mil_type = 1; break;
            case Building::TypeFortress: mil_type = 2; break;
            default: break;
          }
        }

        if (mil_type >= 0 && !building->is_burning()) {
          const int *influence = military_influence + 10*mil_type;
          const int *closeness = map_closeness +
                                 influence_diameter*std::max(-i, 0) +
                                 std::max(-j, 0);
          int *arr = temp_arr.get() +
            (building->get_owner() * calculate_diameter*calculate_diameter) +
            calculate_diameter * std::max(i, 0) + std::max(j, 0);

          for (int k = 0; k < influence_diameter - abs(i); k++) {
            for (int l = 0; l < influence_diameter - abs(j); l++) {
              int inf = influence[*closeness];
              if (inf < 0) {
                *arr = 128;
              } else if (*arr < 128) {
                *arr = std::min(*arr + inf, 127);
              }

              closeness += 1;
              arr += 1;
            }
            closeness += abs(j);
            arr += abs(j);
          }
        }
      }
    }
  }

  /* Update owner of 17*17 square. */
  for (int i = -calculate_radius; i <= calculate_radius; i++) {
    for (int j = -calculate_radius; j <= calculate_radius; j++) {
      int max_val = 0;
      int player_index = -1;
      for (Player *player : players) {
        const int *arr = temp_arr.get() +
          player->get_index()*calculate_diameter*calculate_diameter +
          calculate_diameter*(i+calculate_radius) + (j+calculate_radius);
        if (*arr > max_val) {
          max_val = *arr;
          player_index = player->get_index();
        }
      }

      MapPos pos = map->pos_add(init_pos, j, i);
      int old_player = -1;
      if (map->has_owner(pos)) old_player = map->get_owner(pos);

      if (old_player >= 0 && player_index != old_player) {
        players[old_player]->decrease_land_area();
        surrender_land(pos);
      }

      if (player_index >= 0) {
        if (player_index != old_player) {
          players[player_index]->increase_land_area();
          map->set_owner(pos, player_index);
        }
      } else {
        map->del_owner(pos);
      }
    }
  }

  /* Update military building flag state. */
  for (int i = -25; i <= 25; i++) {
    for (int j = -25; j <= 25; j++) {
      MapPos pos = map->pos_add(init_pos, i, j);

      if (map->get_obj(pos) >= Map::ObjectSmallBuilding &&
          map->get_obj(pos) <= Map::ObjectCastle &&
          map->has_path(pos, DirectionDownRight)) {
        Building *building = buildings[map->get_obj_index(pos)];
        if (building->is_done() && building->is_military()) {
          building->update_military_flag_state();
        }
      }
    }
  }
}

void
Game::demolish_flag_and_roads(MapPos pos) {
  if (map->has_flag(pos)) {
    /* Remove roads around pos. */
    for (Direction d : cycle_directions_cw()) {
      MapPos p = map->move(pos, d);

      if (map->paths(p) & BIT(reverse_direction(d))) {
        demolish_road_(p);
      }
    }

    if (map->get_obj(pos) == Map::ObjectFlag) {
      demolish_flag_(pos);
    }
  } else if (map->paths(pos) != 0) {
    demolish_road_(pos);
  }
}

/* The given building has been defeated and is being
   occupied by player. */
void
Game::occupy_enemy_building(Building *building, int player_num) {
  /* Take the building. */
  Player *player = players[player_num];

  player->building_captured(building);

  if (building->get_type() == Building::TypeCastle) {
    demolish_building_(building->get_position());
  } else {
    Flag *flag = flags[building->get_flag_index()];
    flag_reset_transport(flag);

    /* Demolish nearby buildings. */
    for (int i = 0; i < 12; i++) {
      MapPos pos = map->pos_add_spirally(building->get_position(), 7+i);
      if (map->get_obj(pos) >= Map::ObjectSmallBuilding &&
          map->get_obj(pos) <= Map::ObjectCastle) {
        demolish_building_(pos);
      }
    }

    /* Change owner of land and remove roads and flags
       except the flag associated with the building. */
    map->set_owner(building->get_position(), player_num);

    for (Direction d : cycle_directions_cw()) {
      MapPos pos = map->move(building->get_position(), d);
      map->set_owner(pos, player_num);
      if (pos != flag->get_position()) {
        demolish_flag_and_roads(pos);
      }
    }

    /* Change owner of flag. */
    flag->set_owner(player_num);

    /* Reset destination of stolen resources. */
    flag->reset_destination_of_stolen_resources();

    /* Remove paths from flag. */
    for (Direction d : cycle_directions_cw()) {
      if (flag->has_path(d)) {
        demolish_road_(map->move(flag->get_position(), d));
      }
    }

    update_land_ownership(building->get_position());

    get_controller(player->get_index())
        ->building_conquered(flag->get_position());
  }
}

/* mode: 0: IN, 1: STOP, 2: OUT */
void
Game::set_inventory_resource_mode(Inventory *inventory, int mode) {
  Flag *flag = flags[inventory->get_flag_index()];

  if (mode == 0) {
    inventory->set_res_mode(Inventory::ModeIn);
  } else if (mode == 1) {
    inventory->set_res_mode(Inventory::ModeStop);
  } else {
    inventory->set_res_mode(Inventory::ModeOut);
  }

  if (mode > 0) {
    flag->set_accepts_resources(false);

    /* Clear destination of serfs with resources destined
       for this inventory. */
    int dest = flag->get_index();
    for (Serf *serf : serfs) {
      serf->clear_destination2(dest);
    }
  } else {
    flag->set_accepts_resources(true);
  }
}

/* mode: 0: IN, 1: STOP, 2: OUT */
void
Game::set_inventory_serf_mode(Inventory *inventory, int mode) {
  Flag *flag = flags[inventory->get_flag_index()];

  if (mode == 0) {
    inventory->set_serf_mode(Inventory::ModeIn);
  } else if (mode == 1) {
    inventory->set_serf_mode(Inventory::ModeStop);
  } else {
    inventory->set_serf_mode(Inventory::ModeOut);
  }

  if (mode > 0) {
    flag->set_accepts_serfs(false);

    /* Clear destination of serfs destined for this inventory. */
    int dest = flag->get_index();
    for (Serf *serf : serfs) {
      serf->clear_destination(dest);
    }
  } else {
    flag->set_accepts_serfs(true);
  }
}

/* Create a player from the initial game setup, including its controller
   personality and the optional starting castle. */
unsigned int
Game::add_player(const PlayerInfo &info) {
  unsigned int index =
      add_player(info.get_intelligence(), info.get_supplies(),
                 info.get_reproduction(), info.get_face() < 12);
  Player *player = get_player(index);
  PlayerController *controller = get_controller(index);
  player->init_view(info.get_color(), info.get_face());
  controller->init_view(info.get_face());

  PlayerInfo::Pos castle_pos = info.get_castle_pos();
  if (castle_pos.col > -1 && castle_pos.row > -1) {
    MapPos pos = map->pos(castle_pos.col, castle_pos.row);
    controller->castle_given(pos);
    build_castle(pos, player);
  }
  return index;
}

// Add new player to the game. Returns the player number.
unsigned int
Game::add_player(unsigned int intelligence, unsigned int supplies,
                 unsigned int reproduction, bool computer) {
  /* Allocate the concrete player type. */
  Player *player = players.allocate();
  if (player == nullptr) {
    throw ExceptionFreeserf("Failed to create new player.");
  }

  create_controller(*player, computer);
  player->init(supplies, reproduction);
  get_controller(player->get_index())->init(intelligence);
  get_controller(player->get_index())
      ->init_view(get_controller(player->get_index())->default_face());

  /* Update map values dependent on player count */
  map_gold_morale_factor = 10 * 1024 * static_cast<int>(players.size());

  return player->get_index();
}

/* Tutorial 6: a passive enemy, player 1, with a finished hut, fortress,
   tower and hut manned by level 0 knights (Amiga game_init_start_castles
   @0x49ca). The original's enemy is not an added player, so the gold
   morale factor stays the one of a single player. */
void
Game::init_tutorial_enemy(const Player::Color &color) {
  Player *human = get_player(0);
  for (size_t i = 0; i < 4; i++) {
    human->set_knight_occupation(i, 0x40);
  }

  int gold_morale_factor = map_gold_morale_factor;
  Player *enemy = get_player(add_player(0, 0, 0));
  map_gold_morale_factor = gold_morale_factor;
  enemy->init_passive(color);

  const struct {
    unsigned int col, row;
    Building::Type type;
  } sites[] = {
    { 20, 26, Building::TypeHut },
    { 21, 33, Building::TypeFortress },
    { 25, 34, Building::TypeTower },
    { 30, 38, Building::TypeHut }
  };
  for (const auto &site : sites) {
    build_occupied_military(map->pos(site.col, site.row), site.type, enemy);
  }
}

/* A finished military building with its knights (Amiga
   tutorial_build_military_building @0x4b58). */
void
Game::build_occupied_military(MapPos pos, Building::Type type,
                              Player *player) {
  Building *building = place_building(pos, type, player);
  if (building == nullptr) {
    return;
  }

  while (!building->build_progress()) {}
  building->set_occupied();

  int knights = 12;
  if (type == Building::TypeHut) {
    knights = 3;
  } else if (type == Building::TypeTower) {
    knights = 6;
  }
  for (int i = 0; i < knights; i++) {
    Serf *knight = create_serf();
    if (knight == nullptr) {
      break;
    }
    knight->init_defending_knight(building);
    building->place_knight(knight->get_index());
  }

  update_land_ownership(pos);
}

bool
Game::init(unsigned int map_size, const Random &random) {
  init_map_rnd = random;

  map.reset(new Map(MapGeometry(map_size)));
  ClassicMissionMapGenerator generator(*map, init_map_rnd);
  generator.init();
  generator.generate();
  map->init_tiles(generator);
  gold_total = map->get_gold_deposit();

  /* Slots of the scheduler (Amiga game_init); 49 once an AI player is
     added. */
  max_next_index = 33;

  return true;
}

/* Cancel a resource being transported to destination. This
   ensures that the destination can request a new resource. */
void
Game::cancel_transported_resource(Resource::Type res, unsigned int dest) {
  if (dest == 0) {
    return;
  }

  /* The destination building may be gone already (demolished while the
     resource was on its way); then nothing is requested any more. */
  Flag *flag = flags[dest];
  if (!flag->has_building()) {
    return;
  }
  Building *building = flag->get_building();
  building->cancel_transported_resource(res);
}

/* Called when a resource is lost forever from the game. This will
   update any global state keeping track of that resource. */
void
Game::lose_resource(Resource::Type res) {
  if (res == Resource::TypeGoldOre || res == Resource::TypeGoldBar) {
    add_gold_total(-1);
  }
}

uint16_t
Game::random_int() {
  return rnd.random();
}

int
Game::next_search_id() {
  flag_search_counter += 1;

  /* If we're back at zero the counter has overflown,
   everything needs a reset to be safe. */
  if (flag_search_counter == 0) {
    flag_search_counter += 1;
    clear_search_id();
  }

  return flag_search_counter;
}

Serf *
Game::create_serf(int index) {
  if (index == -1) {
    return serfs.allocate();
  } else {
    return serfs.get_or_insert(index);
  }
}

void
Game::delete_serf(Serf *serf) {
  serfs.erase(serf->get_index());
}

Flag *
Game::create_flag(int index) {
  if (index == -1) {
    return flags.allocate();
  } else {
    return flags.get_or_insert(index);
  }
}

Inventory *
Game::create_inventory(int index) {
  if (index == -1) {
    return inventories.allocate();
  } else {
    return inventories.get_or_insert(index);
  }
}

void
Game::delete_inventory(Inventory *inventory) {
  inventories.erase(inventory->get_index());
}

Building *
Game::create_building(int index) {
  if (index == -1) {
    return buildings.allocate();
  } else {
    return buildings.get_or_insert(index);
  }
}

void
Game::delete_building(Building *building) {
  for (Player *player : players) {
    player->building_deleted(building->get_index());
  }
  map->set_object(building->get_position(), Map::ObjectNone, 0);
  buildings.erase(building->get_index());
}

/* A burned down building is removed; a building queued by replacing it
   is built on the site, if the site still allows it (as in the original
   game). */
void
Game::building_burned_down(Building *building) {
  MapPos pos = building->get_position();
  Building::Type type = building->get_queued_type();
  Player *player = get_player(building->get_owner());

  delete_building(building);

  if ((type != Building::TypeNone) && (player != nullptr)) {
    build_building(pos, type, player);
  }
}

/* Size class of the site of the player's own building at pos, as the
   build buttons offer it for replacing the building: 0 mine, 1 small,
   2 large, -1 none. The building on the site and its path to the flag
   are not in the way. */
int
Game::get_replace_site_class(MapPos pos, const Player *player) const {
  if (!player->has_castle()) return -1;
  if (map->get_obj(pos) != Map::ObjectSmallBuilding &&
      map->get_obj(pos) != Map::ObjectLargeBuilding) {
    return -1;
  }

  const Building *building = buildings[map->get_obj_index(pos)];
  if ((building == nullptr) || building->is_burning() ||
      building->get_owner() != player->get_index() ||
      building->get_type() == Building::TypeCastle) {
    return -1;
  }

  /* Own land around the site. */
  for (int i = 0; i < 7; i++) {
    MapPos p = map->pos_add_spirally(pos, i);
    if (!map->has_owner(p) || map->get_owner(p) != player->get_index()) {
      return -1;
    }
  }

  if (can_build_mine(pos)) return 0;
  if (can_build_large(pos)) return 2;
  if (can_build_small(pos)) return 1;
  return -1;
}

/* Replace the player's own building at pos (special click on a build
   button, as in the original game): it is demolished, and the new type
   is built on the site once it has burned down. A mine needs a mine
   site, other buildings a site of at least their size. */
bool
Game::replace_building(MapPos pos, Building::Type type, Player *player) {
  int site = get_replace_site_class(pos, player);
  if (site < 0) return false;

  int need = 1;
  switch (type) {
    case Building::TypeStoneMine:
    case Building::TypeCoalMine:
    case Building::TypeIronMine:
    case Building::TypeGoldMine:
      need = 0;
      break;
    case Building::TypeFisher:
    case Building::TypeLumberjack:
    case Building::TypeBoatbuilder:
    case Building::TypeStonecutter:
    case Building::TypeForester:
    case Building::TypeHut:
    case Building::TypeMill:
      need = 1;
      break;
    default:
      need = 2;
      break;
  }
  if ((need == 0) ? (site != 0) : (site == 0 || site < need)) {
    return false;
  }

  if ((type == Building::TypeHut || type == Building::TypeTower ||
       type == Building::TypeFortress) && !can_build_military(pos, true)) {
    return false;
  }

  Building *building = buildings[map->get_obj_index(pos)];
  if (!demolish_building(pos, player)) {
    return false;
  }

  building->set_queued_type(type);
  return true;
}

Game::ListSerfs
Game::get_player_serfs(Player *player) {
  ListSerfs player_serfs;

  for (Serf *serf : serfs) {
    if (serf->get_owner() == player->get_index()) {
      player_serfs.push_back(serf);
    }
  }

  return player_serfs;
}

Game::ListBuildings
Game::get_player_buildings(Player *player) {
  ListBuildings player_buildings;

  for (Building *building : buildings) {
    if (building->get_owner() == player->get_index()) {
      player_buildings.push_back(building);
    }
  }

  return player_buildings;
}

Game::ListInventories
Game::get_player_inventories(Player *player) {
  ListInventories player_inventories;

  for (Inventory *inventory : inventories) {
    if (inventory->get_owner() == player->get_index()) {
      player_inventories.push_back(inventory);
    }
  }

  return player_inventories;
}

Game::ListSerfs
Game::get_serfs_at_pos(MapPos pos) {
  ListSerfs result;

  for (Serf *serf : serfs) {
    if (serf->get_pos() == pos) {
      result.push_back(serf);
    }
  }

  return result;
}

Game::ListSerfs
Game::get_serfs_in_inventory(Inventory *inventory) {
  ListSerfs result;

  for (Serf *serf : serfs) {
    if (serf->get_state() == Serf::StateIdleInStock &&
        inventory->get_index() == serf->get_idle_in_stock_inv_index()) {
      result.push_back(serf);
    }
  }

  return result;
}

Game::ListSerfs
Game::get_serfs_related_to(unsigned int dest, Direction dir) {
  ListSerfs result;

  for (Serf *serf : serfs) {
    if (serf->is_related_to(dest, dir)) {
      result.push_back(serf);
    }
  }

  return result;
}

Player *
Game::get_next_player(const Player *player) {
  auto p = players.begin();
  while (*p != player) {
    ++p;
  }
  ++p;
  if (p == players.end()) {
    p = players.begin();
  }

  return (*p);
}

void
Game::building_captured(Building *building) {
  /* Save amount of land and buildings for each player */
  std::map<int, int> land_before;
  std::map<int, int> buildings_before;
  for (Player *player : players) {
    land_before[player->get_index()] = player->get_land_area();
    buildings_before[player->get_index()] = player->get_building_score();
  }

  /* Update land ownership */
  update_land_ownership(building->get_position());

  /* Create notfications for lost land and buildings */
  for (Player *player : players) {
    if (buildings_before[player->get_index()] > player->get_building_score()) {
      player->add_notification(Message::TypeLostBuildings,
                               building->get_position(),
                               building->get_owner());
    } else if (land_before[player->get_index()] > player->get_land_area()) {
      player->add_notification(Message::TypeLostLand,
                               building->get_position(),
                               building->get_owner());
    }
  }
}

void
Game::clear_search_id() {
  for (Flag *flag : flags) {
    flag->clear_search_id();
  }
}

SaveReaderBinary&
operator >> (SaveReaderBinary &reader, Game &game) {
  /* Load these first so map dimensions can be reconstructed.
   This is necessary to load map positions. */

  reader.skip(74);
  uint16_t v16;
  reader >> v16;  // 74
  game.game_type = v16;
  reader >> v16;  // 76
  reader >> v16;  // 78
  game.tick = v16;
  game.game_stats_counter = 0;
  game.history_counter = 0;

  reader.skip(4);

  uint16_t r1, r2, r3;
  reader >> r1;  // 84
  reader >> r2;  // 86
  reader >> r3;  // 88
  game.rnd = Random(r1, r2, r3);
  /* The save has no generator of the map apart: the game's, as for the
     older text saves (not the clock seeded one of the new game). */
  game.init_map_rnd = game.rnd;

  reader >> v16;  // 90
  int max_flag_index = v16;
  reader >> v16;  // 92
  int max_building_index = v16;
  reader >> v16;  // 94
  int max_serf_index = v16;

  reader >> v16;  // 96
  game.next_index = v16;
  reader >> v16;  // 98
  game.flag_search_counter = v16;

  reader.skip(4);

  for (int i = 0; i < 4; i++) {
    reader >> v16;  // 104 + i*2
    game.player_history_index[i] = v16;
  }

  for (int i = 0; i < 3; i++) {
    reader >> v16;  // 112 + i*2
    game.player_history_counter[i] = v16;
  }

  reader >> v16;  // 118
  game.resource_history_index = v16;

  reader.skip(2);
  reader >> v16;  // 122
  int tutorial_level = v16;
  reader >> v16;  // 124
  int mission_level = v16;
  game.set_game_type(game.game_type,
                     (game.game_type == Game::GameTypeTutorial) ?
                     tutorial_level : mission_level);

  reader.skip(48);

  reader >> v16;  // 174
  int max_inventory_index = v16;

  reader.skip(4);
  reader >> v16;  // 180
  game.max_next_index = v16;

  reader.skip(8);
  reader >> v16;  // 190
  int map_size = v16;

  // Avoid allocating a huge map if the input file is invalid
  if (map_size < 3 || map_size > 10) {
    throw ExceptionFreeserf("Invalid map size in file");
  }

  game.map.reset(new Map(MapGeometry(map_size)));

  reader.skip(8);
  reader >> v16;  // 200
  game.map_gold_morale_factor = v16;
  reader.skip(2);
  uint8_t v8;
  reader >> v8;  // 204
  game.set_score_leader_bits(v8);

  reader.skip(45);

  /* Load players state from save game. */
  for (int i = 0; i < 4; i++) {
    SaveReaderBinary player_reader = reader.extract(8628);
    player_reader.skip(130);
    player_reader >> v8;
    if (BIT_TEST(v8, 6)) {
      uint8_t build_bits;
      player_reader >> build_bits;  // 131: simulation and controller bits
      player_reader.reset();
      Player *player = game.players.get_or_insert(i);
      PlayerController &controller =
        game.create_controller(*player, BIT_TEST(v8, 7));
      player_reader >> *player;
      controller.read_legacy_build_bits(build_bits);
    }
  }

  /* Load map state from save game. */
  unsigned int tile_count = game.map->get_cols() * game.map->get_rows();
  SaveReaderBinary map_reader = reader.extract(8 * tile_count);
  map_reader >> *(game.map);

  game.load_serfs(&reader, max_serf_index);
  game.load_flags(&reader, max_flag_index);
  game.load_buildings(&reader, max_building_index);
  game.load_inventories(&reader, max_inventory_index);

  game.game_speed = 0;
  game.game_speed_save = DEFAULT_GAME_SPEED;

  game.init_land_ownership();

  game.gold_total = game.map->get_gold_deposit();

  return reader;
}

/* Load serf state from save game. */
bool
Game::load_serfs(SaveReaderBinary *reader, int max_serf_index) {
  /* Load serf bitmap. */
  int bitmap_size = 4*((max_serf_index + 31)/32);
  uint8_t *bitmap = reader->read(bitmap_size);
  if (bitmap == NULL) return false;

  /* Load serf data. */
  for (int i = 0; i < max_serf_index; i++) {
    SaveReaderBinary serf_reader = reader->extract(16);
    if (BIT_TEST(bitmap[(i)>>3], 7-((i)&7))) {
      Serf *serf = serfs.get_or_insert(i);
      serf_reader >> *serf;
    }
  }

  return true;
}

/* Load flags state from save game. */
bool
Game::load_flags(SaveReaderBinary *reader, int max_flag_index) {
  /* Load flag bitmap. */
  int bitmap_size = 4*((max_flag_index + 31)/32);
  uint8_t *bitmap = reader->read(bitmap_size);
  if (bitmap == NULL) return false;

  /* Load flag data. */
  for (int i = 0; i < max_flag_index; i++) {
    SaveReaderBinary flag_reader = reader->extract(70);
    if (BIT_TEST(bitmap[(i)>>3], 7-((i)&7))) {
      Flag *flag = flags.get_or_insert(i);
      flag_reader >> *flag;
    }
  }

  /* Set flag positions. */
  for (MapPos pos : map->geom()) {
    if (map->get_obj(pos) == Map::ObjectFlag) {
      Flag *flag = flags[map->get_obj_index(pos)];
      flag->set_position(pos);
    }
  }

  return true;
}

/* Load buildings state from save game. */
bool
Game::load_buildings(SaveReaderBinary *reader, int max_building_index) {
  /* Load building bitmap. */
  int bitmap_size = 4*((max_building_index + 31)/32);
  uint8_t *bitmap = reader->read(bitmap_size);
  if (bitmap == NULL) return false;

  /* Load building data. */
  for (int i = 0; i < max_building_index; i++) {
    SaveReaderBinary building_reader = reader->extract(18);
    if (BIT_TEST(bitmap[(i)>>3], 7-((i)&7))) {
      Building *building = buildings.get_or_insert(i);
      building_reader >> *building;
    }
  }

  return true;
}

void
Game::add_gold_total(int delta) {
  if (delta < 0) {
    if (static_cast<int>(gold_total) < -delta) {
      throw ExceptionFreeserf("Failed to decrease global gold counter.");
    }
  }
  gold_total += delta;
}

/* Load inventories state from save game. */
bool
Game::load_inventories(SaveReaderBinary *reader, int max_inventory_index) {
  /* Load inventory bitmap. */
  int bitmap_size = 4*((max_inventory_index + 31)/32);
  uint8_t *bitmap = reader->read(bitmap_size);
  if (bitmap == NULL) return false;

  /* Load inventory data. */
  for (int i = 0; i < max_inventory_index; i++) {
    SaveReaderBinary inventory_reader = reader->extract(120);
    if (BIT_TEST(bitmap[(i)>>3], 7-((i)&7))) {
      Inventory *inventory = inventories.get_or_insert(i);
      inventory_reader >> *inventory;
    }
  }

  return true;
}

Building *
Game::get_building_at_pos(MapPos pos) {
  Map::Object map_obj = map->get_obj(pos);
  if (map_obj >= Map::ObjectSmallBuilding && map_obj <= Map::ObjectCastle) {
    return buildings[map->get_obj_index(pos)];
  }
  return NULL;
}

Flag *
Game::get_flag_at_pos(MapPos pos) {
  if (map->get_obj(pos) != Map::ObjectFlag) {
    return NULL;
  }

  return flags[map->get_obj_index(pos)];
}

Serf *
Game::get_serf_at_pos(MapPos pos) {
  return serfs[map->get_serf_index(pos)];
}

SaveReaderText&
operator >> (SaveReaderText &reader, Game &game) {
  /* Load essential values for calculating map positions
   so that map positions can be loaded properly. */
  Readers sections = reader.get_sections("game");
  if (sections.size() == 0) {
    throw ExceptionFreeserf("Failed to find section \"game\"");
  }

  SaveReaderText *game_reader = sections.front();
  unsigned int size = 0;
  try {
    game_reader->value("map.size") >> size;
  } catch (...) {
    unsigned int col_size = 0;
    unsigned int row_size = 0;
    game_reader->value("map.col_size") >> col_size;
    game_reader->value("map.row_size") >> row_size;
    size = (col_size + row_size) - 9;
  }

  /* Initialize remaining map dimensions. */
  game.map.reset(new Map(MapGeometry(size)));
  for (SaveReaderText* subreader : reader.get_sections("map")) {
    *subreader >> *game.map;
  }

//  std::string version;
//  reader.value("version") >> version;
//  LOGV("savegame", "Loading save game from version %s.", version.c_str());

  game_reader->value("game_type") >> game.game_type;
  if (game_reader->has_value("mission_level")) {
    game_reader->value("tutorial_level") >> game.tutorial_level;
    game_reader->value("mission_level") >> game.mission_level;
    game_reader->value("winning_player") >> game.winning_player;
  } else {
    /* Older saves have no game type of their own. */
    game.set_game_type(Game::GameTypeOnePlayer, 0);
  }
  game_reader->value("tick") >> game.tick;
  game_reader->value("game_stats_counter") >> game.game_stats_counter;
  game_reader->value("history_counter") >> game.history_counter;
  std::string rnd_str;
  try {
    game_reader->value("random") >> rnd_str;
    game.rnd = Random(rnd_str);
  } catch (...) {
    game_reader->value("rnd") >> rnd_str;
    std::stringstream ss;
    ss << rnd_str;
    uint16_t r1, r2, r3;
    char c;
    ss >> r1 >> c >> r2 >> c >> r3;
    game.rnd = Random(r1, r2, r3);
  }
  game_reader->value("next_index") >> game.next_index;
  game_reader->value("flag_search_counter") >> game.flag_search_counter;
  for (int i = 0; i < 4; i++) {
    game_reader->value("player_history_index")[i] >>
                                                   game.player_history_index[i];
  }
  for (int i = 0; i < 3; i++) {
    game_reader->value("player_history_counter")[i] >>
                                                 game.player_history_counter[i];
  }
  game_reader->value("resource_history_index") >> game.resource_history_index;
  game_reader->value("max_next_index") >> game.max_next_index;
  /* Older saves did not use the scheduler slots. */
  if (game.max_next_index < 33) game.max_next_index = 33;
  game_reader->value("map.gold_morale_factor") >> game.map_gold_morale_factor;
  int leader_bits = 0;
  game_reader->value("player_score_leader") >> leader_bits;
  game.set_score_leader_bits(leader_bits);

  game_reader->value("gold_deposit") >> game.gold_total;
  if (game_reader->has_value("ai_ticks")) {
    game_reader->value("ai_ticks") >> game.ai_damping_ticks;
  }
  /* Older saves did not keep these: the generator of the map is the game's,
     the counters start again. */
  if (game_reader->has_value("map_random")) {
    std::string map_rnd_str;
    game_reader->value("map_random") >> map_rnd_str;
    game.init_map_rnd = Random(map_rnd_str);
  } else {
    game.init_map_rnd = game.rnd;
  }
  if (game_reader->has_value("knight_morale_counter")) {
    game_reader->value("knight_morale_counter") >> game.knight_morale_counter;
  }
  if (game_reader->has_value("inventory_schedule_counter")) {
    game_reader->value("inventory_schedule_counter") >>
      game.inventory_schedule_counter;
  }
  if (game_reader->has_value("game_end_pending")) {
    int pending = 0;
    game_reader->value("game_end_pending") >> pending;
    game.game_end_pending = (pending != 0);
  }

  Map::UpdateState update_state;
  int x, y;
  game_reader->value("update_state.remove_signs_counter") >>
    update_state.remove_signs_counter;
  game_reader->value("update_state.last_tick") >> update_state.last_tick;
  game_reader->value("update_state.counter") >> update_state.counter;
  game_reader->value("update_state.initial_pos")[0] >> x;
  game_reader->value("update_state.initial_pos")[1] >> y;
  update_state.initial_pos = game.map->pos(x, y);
  game.map->set_update_state(update_state);

  for (SaveReaderText* subreader : reader.get_sections("player")) {
    int flags = 0;
    subreader->value("flags") >> flags;
    Player *p = game.players.get_or_insert(subreader->get_number());
    PlayerController& controller =
        game.create_controller(*p, BIT_TEST(flags, 7));
    *subreader >> *p;
    /* Older saves kept no face (-1): choose one for the controller kind
       before initializing AI state from saves without the ai fields. */
    if (p->get_face() > 13) {
      p->init_view(p->get_color(), controller.default_face());
    }
    int build_bits = 0;
    subreader->value("build") >> build_bits;
    controller.read_legacy_build_bits(build_bits);
    controller.read_state(*subreader);
    /* Older saves did not use the AI slots. */
    if (game.is_computer(p->get_index()) && game.max_next_index < 49)
      game.max_next_index = 49;
  }

  for (SaveReaderText* subreader : reader.get_sections("flag")) {
    Flag *p = game.flags.get_or_insert(subreader->get_number());
    *subreader >> *p;
  }

  sections = reader.get_sections("building");
  for (SaveReaderText* subreader : reader.get_sections("building")) {
    Building *p = game.buildings.get_or_insert(subreader->get_number());
    *subreader >> *p;
  }

  for (SaveReaderText* subreader : reader.get_sections("inventory")) {
    Inventory *p = game.inventories.get_or_insert(subreader->get_number());
    *subreader >> *p;
  }

  for (SaveReaderText* subreader : reader.get_sections("serf")) {
    Serf *p = game.serfs.get_or_insert(subreader->get_number());
    *subreader >> *p;
  }

  /* Restore idle serf flag */
  for (Serf *serf : game.serfs) {
    if (serf->get_index() == 0) continue;

    if (serf->get_state() == Serf::StateIdleOnPath ||
        serf->get_state() == Serf::StateWaitIdleOnPath) {
      game.map->set_idle_serf(serf->get_pos());
    }
  }

  /* Restore building index */
  for (Building *building : game.buildings) {
    if (building->get_index() == 0) continue;

    if (game.map->get_obj(building->get_position()) <
          Map::ObjectSmallBuilding ||
        game.map->get_obj(building->get_position()) > Map::ObjectCastle) {
      std::ostringstream str;
      str << "Map data does not match building " << building->get_index() <<
        " position.";
      throw ExceptionFreeserf(str.str());
    }

    game.map->set_obj_index(building->get_position(), building->get_index());
  }

  /* Restore flag index */
  for (Flag *flag : game.flags) {
    if (flag->get_index() == 0) continue;

    if (game.map->get_obj(flag->get_position()) != Map::ObjectFlag) {
      std::ostringstream str;
      str << "Map data does not match flag " << flag->get_index() <<
        " position.";
      throw ExceptionFreeserf(str.str());
    }

    game.map->set_obj_index(flag->get_position(), flag->get_index());
  }

  game.game_speed = 0;
  game.game_speed_save = DEFAULT_GAME_SPEED;

  /* Older saves did not keep the castle of a player. */
  for (Building *building : game.buildings) {
    if (building->get_index() == 0 ||
        building->get_type() != Building::TypeCastle) {
      continue;
    }
    Player *player = game.players[building->get_owner()];
    if (player != nullptr) {
      player->restore_castle(building);
    }
  }

  /* The owners of the land are not saved: computed again from the military
     buildings. That would also update the threat levels of the military
     buildings, which the game updates only when the land near them
     changes: they stay as saved. */
  std::map<unsigned int, int> threat_levels;
  for (Building *building : game.buildings) {
    threat_levels[building->get_index()] = building->get_threat_level();
  }
  game.init_land_ownership();
  for (Building *building : game.buildings) {
    building->set_threat_level(threat_levels[building->get_index()]);
  }

  return reader;
}

SaveWriterText&
operator << (SaveWriterText &writer, Game &game) {
  writer.value("map.size") << game.map->get_size();
  writer.value("game_type") << game.game_type;
  writer.value("tutorial_level") << game.tutorial_level;
  writer.value("mission_level") << game.mission_level;
  writer.value("winning_player") << game.winning_player;
  writer.value("tick") << game.tick;
  writer.value("game_stats_counter") << game.game_stats_counter;
  writer.value("history_counter") << game.history_counter;
  writer.value("random") << (std::string)game.rnd;

  writer.value("next_index") << game.next_index;
  writer.value("flag_search_counter") << game.flag_search_counter;

  for (int i = 0; i < 4; i++) {
    writer.value("player_history_index") << game.player_history_index[i];
  }
  for (int i = 0; i < 3; i++) {
    writer.value("player_history_counter") << game.player_history_counter[i];
  }
  writer.value("resource_history_index") << game.resource_history_index;

  writer.value("max_next_index") << game.max_next_index;
  writer.value("ai_ticks") << game.ai_damping_ticks;
  writer.value("map_random") << (std::string)game.init_map_rnd;
  writer.value("knight_morale_counter") << game.knight_morale_counter;
  writer.value("inventory_schedule_counter") <<
    game.inventory_schedule_counter;
  writer.value("game_end_pending") << (game.game_end_pending ? 1 : 0);
  writer.value("map.gold_morale_factor") << game.map_gold_morale_factor;
  writer.value("player_score_leader") <<
    ((game.land_leader >= 0 ? BIT(game.land_leader) : 0) |
     (game.military_leader >= 0 ? BIT(game.military_leader + 4) : 0));

  writer.value("gold_deposit") << game.gold_total;

  const Map::UpdateState& update_state = game.map->get_update_state();
  writer.value("update_state.remove_signs_counter") <<
    update_state.remove_signs_counter;
  writer.value("update_state.last_tick") << update_state.last_tick;
  writer.value("update_state.counter") << update_state.counter;
  writer.value("update_state.initial_pos") << game.map->pos_col(
    update_state.initial_pos);
  writer.value("update_state.initial_pos") << game.map->pos_row(
    update_state.initial_pos);

  for (Player *player : game.players) {
    SaveWriterText &player_writer = writer.add_section("player",
                                                       player->get_index());
    player_writer << *player;
    /* Keep controller state in the legacy player section. Flags and build
       combine the player's simulation bits with the controller's bits. */
    PlayerController *controller = game.get_controller(player->get_index());
    SaveWriterTextValue flags;
    flags << (player->get_flags_bits() |
      (controller->type() == PlayerController::Computer ? BIT(7) : 0));
    player_writer.value("flags") = flags;
    SaveWriterTextValue build;
    build << (player->get_build_bits() | controller->legacy_build_bits());
    player_writer.value("build") = build;
    controller->write_state(player_writer);
  }

  for (Flag *flag : game.flags) {
    if (flag->get_index() == 0) continue;
    SaveWriterText &flag_writer = writer.add_section("flag", flag->get_index());
    flag_writer << *flag;
  }

  for (Building *building : game.buildings) {
    if (building->get_index() == 0) continue;
    SaveWriterText &building_writer = writer.add_section("building",
                                                         building->get_index());
    building_writer << *building;
  }

  for (Inventory *inventory : game.inventories) {
    SaveWriterText &inventory_writer = writer.add_section("inventory",
                                                        inventory->get_index());
    inventory_writer << *inventory;
  }

  for (Serf *serf : game.serfs) {
    if (serf->get_index() == 0) continue;
    SaveWriterText &serf_writer = writer.add_section("serf", serf->get_index());
    serf_writer << *serf;
  }

  writer << *game.map;

  return writer;
}

PlayerController*
Game::get_controller(unsigned int index) const {
  auto it = controllers.find(index);
  return it == controllers.end() ? nullptr : it->second.get();
}

PlayerController&
Game::create_controller(Player& player, bool computer) {
  std::unique_ptr<PlayerController> controller;
  if (computer) controller.reset(new AIController(this, player));
  else controller.reset(new HumanController(this, player));
  PlayerController* result = controller.get();
  controllers[player.get_index()] = std::move(controller);
  return *result;
}

bool
Game::is_computer(unsigned int index) const {
  PlayerController* controller = get_controller(index);
  return controller != nullptr &&
         controller->type() == PlayerController::Computer;
}

void
Game::add_input_observer(PlayerController* controller) {
  input_observers.push_back(controller);
}

void
Game::remove_input_observer(PlayerController* controller) {
  input_observers.remove(controller);
}
