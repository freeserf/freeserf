/*
 * game.h - Gameplay related functions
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

#ifndef SRC_GAME_H_
#define SRC_GAME_H_

#include <vector>
#include <map>
#include <string>
#include <list>
#include <memory>

#include "src/player.h"
#include "src/player-controller.h"
#include "src/flag.h"
#include "src/serf.h"
#include "src/inventory.h"
#include "src/map.h"
#include "src/random.h"
#include "src/objects.h"

#define DEFAULT_GAME_SPEED  2

#define GAME_MAX_PLAYER_COUNT  4

class PlayerInfo;
class SaveReaderBinary;
class SaveReaderText;
class SaveWriterText;

class Game {
  /* The consistency check after loading reads them too. */
  friend class IntegrityCheck;
 public:
  typedef std::list<Serf*> ListSerfs;
  typedef std::list<Building*> ListBuildings;
  typedef std::list<Inventory*> ListInventories;

 protected:
  typedef Collection<Flag, 5000> Flags;
  typedef Collection<Inventory, 100> Inventories;
  typedef Collection<Building, 1000> Buildings;
  typedef Collection<Serf, 5000> Serfs;
  typedef Collection<Player, 5> Players;

  PMap map;

  typedef std::map<unsigned int, unsigned int> Values;

 public:
  /* Game types of the original (Amiga game+0x352). */
  typedef enum GameType {
    GameTypeMission = 0,
    GameTypeTutorial = 1,
    GameTypeOnePlayer = 2,
    GameTypeTwoPlayers = 3,
    GameTypeDemo = 4,
  } GameType;

 protected:
  int map_gold_morale_factor;
  unsigned int gold_total;

  Players players;
  std::list<PlayerController*> input_observers;
  std::map<unsigned int, std::unique_ptr<PlayerController>> controllers;
  Flags flags;
  Inventories inventories;
  Buildings buildings;
  Serfs serfs;

  Random init_map_rnd;
  unsigned int game_speed_save;
  unsigned int game_speed;
  unsigned int tick;
  unsigned int last_tick;
  unsigned int const_tick;
  unsigned int game_stats_counter;
  unsigned int history_counter;
  Random rnd;
  uint16_t next_index;
  uint16_t flag_search_counter;

  uint16_t update_map_last_tick;
  int16_t update_map_counter;
  MapPos update_map_initial_pos;
  int tick_diff;
  uint16_t max_next_index;
  int16_t update_map_16_loop;
  int player_history_index[4];
  int player_history_counter[3];
  int resource_history_index;
  uint16_t field_340;
  uint16_t field_342;
  Inventory *field_344;
  int game_type;
  int tutorial_level;
  int mission_level;
  int map_preserve_bugs;
  /* The clear leaders of the land and of the military, -1 none (packed as
     "player_score_leader" in the saves: bits 0..3 and 4..7). */
  int land_leader;
  int military_leader;
  int winning_player;
  bool game_end_pending;

  /* Work fields of the computer players. */
  unsigned int ai_damping_ticks;

  int knight_morale_counter;
  int inventory_schedule_counter;

 public:
  Game();
  virtual ~Game();

  PMap get_map() { return map; }

  unsigned int get_tick() const { return tick; }
  bool is_paused() const { return game_speed == 0; }
  void set_max_next_index(unsigned int value) { max_next_index = value; }

  int get_game_type() const { return game_type; }
  int get_mission_level() const { return mission_level; }
  int get_tutorial_level() const { return tutorial_level; }
  void set_game_type(int type, int level);
  /* The winner once the game is decided, -1 before. */
  int get_winning_player() const { return winning_player; }
  bool is_game_end_pending() const { return game_end_pending; }
  void clear_game_end_pending() { game_end_pending = false; }
  unsigned int get_const_tick() const { return const_tick; }
  unsigned int get_gold_morale_factor() const { return map_gold_morale_factor; }
  unsigned int get_gold_total() const { return gold_total; }
  void add_gold_total(int delta);

  Building *get_building_at_pos(MapPos pos);
  Flag *get_flag_at_pos(MapPos pos);
  Serf *get_serf_at_pos(MapPos pos);

  /* External interface */
  unsigned int add_player(const PlayerInfo &info);
  unsigned int add_player(unsigned int intelligence, unsigned int supplies,
                          unsigned int reproduction, bool computer = false);
  bool init(unsigned int map_size, const Random &random);
  void init_tutorial_enemy(const Player::Color &color);

  void update();
  void pause();
  void speed_increase();
  void speed_decrease();
  void speed_reset();

  void prepare_ground_analysis(MapPos pos, int estimates[5]);
  bool send_geologist(Flag *dest);

  int get_leveling_height(MapPos pos) const;

  bool can_build_military(MapPos pos, bool ignore_pos = false) const;
  bool can_build_small(MapPos pos) const;
  bool can_build_mine(MapPos pos) const;
  bool can_build_large(MapPos pos) const;
  bool can_build_building(MapPos pos, Building::Type type,
                          const Player *player) const;
  bool can_build_castle(MapPos pos, const Player *player) const;
  bool can_build_flag(MapPos pos, const Player *player) const;
  bool can_join_road(MapPos pos, Direction dir, const Player *player) const;
  bool can_player_build(MapPos pos, const Player *player) const;

  int can_build_road(const Road &road, const Player *player,
                     MapPos *dest, bool *water) const;

  bool can_demolish_flag(MapPos pos, const Player *player) const;
  bool can_demolish_road(MapPos pos, const Player *player) const;

  bool build_road(const Road &road, const Player *player);

  bool build_flag(MapPos pos, Player *player);
  bool build_building(MapPos pos, Building::Type type, Player *player);
  bool build_castle(MapPos pos, Player *player);

  bool demolish_road(MapPos pos, Player *player);
  bool flag_has_road_corner(MapPos pos) const;
  bool pull_roads_through_flag(MapPos pos, Player *player);
  bool demolish_flag(MapPos pos, Player *player);
  bool demolish_building(MapPos pos, Player *player);
  int get_replace_site_class(MapPos pos, const Player *player) const;
  bool replace_building(MapPos pos, Building::Type type, Player *player);
  void building_burned_down(Building *building);

  void set_inventory_resource_mode(Inventory *inventory, int mode);
  void set_inventory_serf_mode(Inventory *inventory, int mode);


  /* Internal interface */
  void init_land_ownership();
  void update_land_ownership(MapPos pos);
  void occupy_enemy_building(Building *building, int player);

  void cancel_transported_resource(Resource::Type type, unsigned int dest);
  void lose_resource(Resource::Type type);

  uint16_t random_int();

  bool send_serf_to_flag(Flag *dest, Serf::Type type, Resource::Type res1,
                         Resource::Type res2);

  int get_player_history_index(size_t scale) const {
    return player_history_index[scale]; }
  int get_resource_history_index() const { return resource_history_index; }

  int next_search_id();

  Serf *create_serf(int index = -1);
  void delete_serf(Serf *serf);
  Flag *create_flag(int index = -1);
  Inventory *create_inventory(int index = -1);
  void delete_inventory(Inventory *inventory);
  Building *create_building(int index = -1);
  void delete_building(Building *building);

  Serf *get_serf(unsigned int index) { return serfs[index]; }
  Flag *get_flag(unsigned int index) { return flags[index]; }
  Inventory *get_inventory(unsigned int index) { return inventories[index]; }
  Building *get_building(unsigned int index) { return buildings[index]; }
  Player *get_player(unsigned int index) { return players[index]; }
  void add_input_observer(PlayerController* controller);
  void remove_input_observer(PlayerController* controller);
  PlayerController* get_controller(unsigned int index) const;
  PlayerController& create_controller(Player& player, bool computer);
  bool is_computer(unsigned int index) const;

  const Buildings& get_buildings() const { return buildings; }
  const Inventories& get_inventories() const { return inventories; }
  const Serfs& get_serfs() const { return serfs; }
  ListSerfs get_player_serfs(Player *player);
  ListBuildings get_player_buildings(Player *player);
  ListSerfs get_serfs_in_inventory(Inventory *inventory);
  ListSerfs get_serfs_related_to(unsigned int dest, Direction dir);
  ListInventories get_player_inventories(Player *player);

  ListSerfs get_serfs_at_pos(MapPos pos);

  Player *get_next_player(const Player *player);
  void building_captured(Building *building);
  void clear_search_id();

 protected:
  void clear_serf_request_failure();
  void update_knight_morale();
  static bool update_inventories_cb(Flag *flag, void *data);
  void update_inventories();
  void update_flags();
  static bool send_serf_to_flag_search_cb(Flag *flag, void *data);
  void update_buildings();
  void update_serfs();
  void record_player_history(int max_level, int aspect,
                             const int history_index[], const Values &values);
  int calculate_clear_winner(const Values &values);
  void update_winner();
  bool place_flag(MapPos pos, Player *player);
  Building *place_building(MapPos pos, Building::Type type, Player *player);
  void build_occupied_military(MapPos pos, Building::Type type,
                               Player *player);
  void update_tutorial();
  void update_game_stats();
  void set_score_leader_bits(int bits);
  void get_resource_estimate(MapPos pos, int weight, int estimates[5]);
  bool road_segment_in_water(MapPos pos, Direction dir) const;
  void flag_reset_transport(Flag *flag);
  void building_remove_player_refs(Building *building);
  bool path_serf_idle_to_wait_state(MapPos pos);
  void remove_road_forwards(MapPos pos, Direction dir);
  bool demolish_road_(MapPos pos);
  void build_flag_split_path(MapPos pos);
  void split_path_at_flag(MapPos pos, Direction path_1_dir,
                          Direction path_2_dir);
  bool can_pull_road_corner(MapPos pos, Direction dir) const;
  void reroute_path_corner(MapPos pos, Direction dir);
  bool map_types_within(MapPos pos, Map::Terrain low, Map::Terrain high) const;
  void flag_remove_player_refs(Flag *flag);
  bool demolish_flag_(MapPos pos);
  bool demolish_building_(MapPos pos);
  void surrender_land(MapPos pos);
  void demolish_flag_and_roads(MapPos pos);

 public:
  friend SaveReaderBinary&
    operator >> (SaveReaderBinary &reader, Game &game);
  friend SaveReaderText&
    operator >> (SaveReaderText &reader, Game &game);
  friend SaveWriterText&
    operator << (SaveWriterText &writer, Game &game);

 protected:
  bool load_serfs(SaveReaderBinary *reader, int max_serf_index);
  bool load_flags(SaveReaderBinary *reader, int max_flag_index);
  bool load_buildings(SaveReaderBinary *reader, int max_building_index);
  bool load_inventories(SaveReaderBinary *reader, int max_inventory_index);
};

typedef std::shared_ptr<Game> PGame;

#endif  // SRC_GAME_H_
