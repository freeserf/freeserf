/*
 * ai-controller.h - Computer-controlled player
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

#ifndef SRC_AI_CONTROLLER_H_
#define SRC_AI_CONTROLLER_H_

#include <set>
#include <vector>

#include "src/ai.h"
#include "src/building.h"
#include "src/player-controller.h"
#include "src/player.h"

class AIController : public PlayerController {
  friend class AIControllerTest;
  template <typename State, typename Visitor>
  friend void visit_ai_state(State& state, Visitor visit);

 public:
  typedef enum SiteCategory {
    SiteFlag,
    SiteFisher,
    SiteLumberjack,
    SiteBoatbuilder,
    SiteStonecutter,
    SiteStoneMine,
    SiteCoalMine,
    SiteIronMine,
    SiteGoldMine,
    SiteForester,
    SiteStock,
    SiteHut,
    SiteFarm,
    SiteButcher,
    SitePigFarm,
    SiteMill,
    SiteBaker,
    SiteSawmill,
    SiteSteelSmelter,
    SiteToolMaker,
    SiteWeaponSmith,
    SiteTower,
    SiteFortress,
    SiteGoldSmelter,
    SiteCastle,
    SiteGeologist,
    SiteAttackSteelWeapons,
    SiteAttackTools,
    SiteAttackGold,
    SiteAttackFood,
    SiteAttackWoodStone,
    SiteAttackGoldDeposit,
    SiteAttackIronDeposit,
    SiteAttackCoalDeposit,
    SiteAttackStoneDeposit,
    SiteCategoryCount
  } SiteCategory;

  typedef enum CursorType {
    CursorNone,
    CursorFlag,
    CursorRemovableFlag,
    CursorBuilding,
    CursorPath,
    CursorClearByFlag,
    CursorClearByPath,
    CursorClear
  } CursorType;

  typedef enum BuildPossibility {
    BuildNone,
    BuildFlag,
    BuildMine,
    BuildSmall,
    BuildLarge,
    BuildCastle
  } BuildPossibility;

  typedef enum Phase { PhasePlaceCastle, PhaseWait, PhaseRun, PhaseOff } Phase;

  static const int scheduler_period = 128;
  static const int locations_per_category = 8;
  static const int flag_build_type = 25;
  static const unsigned int score_scale = 65536;
  static const unsigned int max_score = score_scale - 1;
  static unsigned int add_score(unsigned int a, unsigned int b);
  static unsigned int subtract_score(unsigned int a, unsigned int b);
  static unsigned int scale_score(unsigned int score, unsigned int factor);

  /* Game hooks. */

  AIController(Game* game, Player& player);
  unsigned int
  default_face() const override {
    return 1 + player.get_index();
  }
  Type
  type() const override {
    return Computer;
  }
  void init(unsigned int intelligence) override;
  void init_view(unsigned int face) override;
  void after_player_update() override;
  void after_morale_update() override;
  int legacy_build_bits() const override;
  void read_legacy_build_bits(int bits) override;
  bool
  allow_military() const {
    return !no_military;
  }
  bool
  allow_flag() const {
    return !no_flag;
  }
  void read_state(SaveReaderText& reader) override;
  void write_state(SaveWriterText& writer) const override;

  bool take_turn() override;
  void step();
  void scan_sites() override;
  void update_build_damping(unsigned int elapsed) override;
  void building_conquered(MapPos flag_pos) override;
  void castle_given(MapPos pos) override;
  void update_construction(const Building& building) override;

 protected:
  PMap map;
  bool should_abandon_construction(const Building& building);

  /* ai_build_road: the flag the roads start at (the AI cursor). */
  int road_start_col{};
  int road_start_row{};

  int next_flag_target{};
  int next_path_target{};
  /* ai_build_road: the cost of the road being built (limits the
     next roads). */
  int road_cost{};
  /* The stored site being tried (its value is cleared meanwhile). */
  AILocation* tried_location{};
  int build_building_type{};

  bool no_military = false;
  bool no_flag = false;
  bool water_roads = false;

  typedef enum StockSlot {
    BoatbuilderPlank,
    StonemineFood,
    CoalmineFood,
    IronmineFood,
    GoldmineFood,
    ToolmakerPlank = 11
  } StockSlot;

  int cursor_col{};
  int cursor_row{};
  AIController::CursorType map_cursor_type{};
  AIController::BuildPossibility panel_btn_type{};
  /* The next building index manage_buildings looks at. */
  int manage_index{};
  /* ai_build_road: max. average cost per step (0: no limit). */
  int road_max_step_cost{};
  /* ai_build_road: 0 when a road was built (the callers set -1). */
  int road_result{};
  /* The next map position of the scan for unconnected flags. */
  int flag_scan_pos{};
  /* ai_build_road: > 0 roads until the limits become 70/10; -1/-2
     connecting a flag (ai_find_flag_connection). */
  int road_count{};
  /* ai_find_flag_connection: the flag search of its network. */
  int flag_search_id{};
  /* ai_build_road: road_max_step_cost after the first road if it was
     0. */
  int road_next_step_cost{};
  /* The highest occupation level the knights can fill (0..16). */
  int occupation_level{};
  int knights{};
  int military_ratio{};
  /* Ticks until the knights may be cycled again. */
  int knight_cycle_delay{};
  /* Ticks; inventories may send out resources and serfs while under
     10000. */
  int evacuate_delay{};
  AIController::Phase phase{};
  int counter{};
  int build_threshold{};
  /* ai_build_road: max. cost of a road (0: no limit). */
  int road_max_cost{};
  /* Conquered building flags awaiting a road; col < 0 means empty. */
  AIPosition conquered_flags[8]{};
  AIPoi poi[4]{};

  int stock_fill[21]{};
  /* Serfs idle in the inventories by serf type. */
  int idle_serfs[27]{};
  /* Resources in all inventories by resource type (saturated). */
  int resources[26]{};
  int build_want[25]{};
  int build_damp[25]{};
  AILocation locations[AIController::SiteCategoryCount]
                      [AIController::locations_per_category]{};

  int max_occupation{};
  int attack_strength{};
  int attack_chance{};
  std::set<AIController::SiteCategory> preferred_attack_categories;
  void read_attack_preferences(unsigned int saved);
  unsigned int write_attack_preferences() const;
  int strongest_chance{};
  int max_hut_want{};
  size_t intelligence{};
  void init_character(size_t face);

  void read_ai_values(const SaveReaderTextValue& value);
  void write_ai_values(SaveWriterTextValue& value) const;

  void determine_map_cursor_type();

  void build_building();
  int check_construction_limit();

  /* Result of the map cursor evaluation (determine_map_cursor_type). */
  typedef struct Cursor {
    AIController::CursorType cursor_type;
    AIController::BuildPossibility possibility;
    int no_flag;
    int no_military;
    int military_known;
  } Cursor;

  int owner_at(MapPos pos);
  int player_owner();

  int cursor_own();
  int cursor_triangle_class(unsigned int type);
  int cursor_military_near(MapPos pos);
  void cursor_possible_building(MapPos pos, int own, Cursor* c);
  void cursor_build_possibility(MapPos pos, int own, Cursor* c);
  void cursor_clear(MapPos pos, int own, Cursor* c);
  void cursor_reset(Cursor* c);
  void get_map_cursor(MapPos pos, Cursor* c);
  void set_cursor_result(const Cursor* c);
  void get_map_cursor_type_at(MapPos pos, int own);

  void wait();
  AILocation* best_location(int category);
  void place_castle();
  void adjust_flags();
  unsigned int tool_value(unsigned int base, int shift, unsigned int stock);
  void adjust_priorities();
  void update_settings();
  unsigned int building_stock_fill(const Building* b, int i);
  void update_building_stats();
  void road_params(int max_cost, int max_step_cost, int next_step_cost,
                   int count, int result);
  void move_cursor(int dc, int dr);
  void want_and_build();
  void find_flag_connection_at(MapPos pos, int* budget);
  int half_distance(int v);
  void connect_roads();
  void manage_buildings();
  void validate_locations();
  void attack();

  int calc_military_ratio();

  bool is_military_type(Building::Type type);
  unsigned int max_building_index();
  void demolish_building(MapPos pos);
  int manage_fisher(Building* building, int budget);
  int manage_lumberjack(Building* building, int budget);
  int manage_stonecutter(Building* building, int budget);
  int manage_mine(Building* building, int budget, Map::Minerals deposit);
  int manage_forester(Building* building, int budget);
  static bool find_res_dest_cb(Flag* flag, void* data);
  static bool find_serf_dest_cb(Flag* flag, void* data);
  int find_other_resource_inventory(Flag* flag);
  int find_other_serf_inventory(Flag* flag);
  int manage_stock(Building* building, int budget);
  int manage_farm(Building* building, int budget);
  AILocation* location_entry(int first, int k);
  void validate_locations_small(int first, int count);
  void validate_locations_large(int first, int count);
  void validate_locations_end(int first, int count);
  void scan_points_of_interest();

  void rate_building_site(
      const std::set<AIController::SiteCategory>& categories);

  void rate_attack_target();

  int rate_site_dispatch();

  int rate_site_castle();

  typedef unsigned int (AIController::*RateFn)();

  typedef struct Ring {
    MapPos pos;
    int side;
    int weight;
    int owner;
    AIPoi* poi;
  } Ring;

  typedef void (AIController::*RingTileFn)(Ring* r, MapPos pos);

  /* Number of location categories rated (0..34). */
  static const int category_count = 35;
  /* Evaluators by location category (the index of ai.locations[] and
     of the bits of rate_building_site's mask). */
  static const RateFn rate_by_category[category_count];

  unsigned int clamp_count(unsigned int value, unsigned int limit);
  unsigned int multiply_score(unsigned int score, unsigned int factor);
  unsigned int weighted_sum(AIPoi* const areas[4], int AIPoi::* field);
  unsigned int weighted_buildings(AIPoi* const areas[4], Building::Type type);
  unsigned int weighted_signs(AIPoi* const areas[4], int mineral);

  /* Attack target evaluators. */
  unsigned int attack_score_base();
  unsigned int rate_attack_steel_weapons();
  unsigned int rate_attack_tools();
  unsigned int rate_attack_gold();
  unsigned int rate_attack_food();
  unsigned int rate_attack_wood_stone();
  unsigned int rate_attack_gold_deposit();
  unsigned int rate_attack_iron_deposit();
  unsigned int rate_attack_coal_deposit();
  unsigned int rate_attack_stone_deposit();

  /* Location store. */
  void store_location(int category, unsigned int value);

  /* Common site factors. */
  unsigned int military_near(AIPoi* a2, AIPoi* a3);
  unsigned int economy_near(AIPoi* a1);
  unsigned int site_score_base_b(unsigned int best);
  unsigned int site_score_base_a(unsigned int best);
  unsigned int site_score_base_mine(unsigned int best);

  /* Building site evaluators. */
  unsigned int rate_site_flag();
  unsigned int rate_site_fisher();
  unsigned int rate_site_lumberjack();
  unsigned int rate_site_boatbuilder();
  unsigned int rate_site_stonecutter();
  unsigned int rate_site_mine(int mineral, Building::Type type);
  unsigned int rate_site_stonemine();
  unsigned int rate_site_coalmine();
  unsigned int rate_site_ironmine();
  unsigned int rate_site_goldmine();
  unsigned int rate_site_forester();
  unsigned int rate_site_stock();
  unsigned int rate_site_hut();
  unsigned int rate_site_farm();
  unsigned int rate_site_butcher();
  unsigned int rate_site_pigfarm();
  unsigned int rate_site_mill();
  unsigned int rate_site_baker();
  unsigned int rate_site_sawmill();
  unsigned int rate_site_steelsmelter();
  unsigned int rate_site_toolmaker();
  unsigned int rate_site_weaponsmith();
  unsigned int rate_site_tower();
  unsigned int rate_site_fortress();
  unsigned int rate_site_goldsmelter();
  unsigned int rate_site_geologist();

  unsigned int rate_castle();

  /* Area statistics. */
  void count_object(Ring* ring, MapPos pos, bool done_only);
  int water_vertex(MapPos pos);
  void ring_count_owner(Ring* r, MapPos pos);
  void ring_count_building(Ring* r, MapPos pos, int done_only);
  void ring_tile_deposits(Ring* r, MapPos pos);
  void ring_tile_full(Ring* r, MapPos pos);
  void ring_tile_no_grass(Ring* r, MapPos pos);
  void ring_tile_owner(Ring* r, MapPos pos);
  void ring_tile_objects(Ring* r, MapPos pos);
  void ring_tile_shore(Ring* r, MapPos pos);
  void poi_count_rings_generic(Ring* r, int rings, RingTileFn fn);
  void poi_check_shore(Ring* r, int rings);
  void poi_copy_to_slot(int slot);
  int build_road();

  int find_flag_connection();

  int pull_roads_through_flag();

  static const int kGridSize = 19;
  static const int kGridCells = kGridSize * kGridSize;
  static const int kGridCenter = kGridCells / 2;
  static const int kMaxTargets = 63;
  static const int kRoadQueueSize = kGridCells * 6;

  struct RoadCell {
    int cost = 0;
    int target = -1;
    bool passable = false;
  };

  struct RoadQueue {
    int cost;
    int index;
    std::vector<Direction> path;
  };

  RoadCell road_grid[kGridCells];
  MapPos grid_pos[kGridCells];
  int grid_best[kGridCells];
  std::vector<Direction> target_path[kMaxTargets + 1];
  int target_cost[kMaxTargets + 1];
  RoadQueue road_queue[2][kRoadQueueSize];

  void cursor_at(MapPos pos);
  int water_marker(MapPos pos);
  int tile_blocked(MapPos pos);
  int owned_by(MapPos pos);
  void road_tile_cost(int index, MapPos pos, int ring, int* found);
  int build_road_along_path(const std::vector<Direction>& path, int category);
  void want_flag();
  void want_fisher();
  void want_lumberjack();
  void want_boatbuilder();
  void want_stonecutter();
  void want_stonemine();
  void want_coalmine();
  void want_ironmine();
  void want_goldmine();
  void want_forester();
  void want_stock();
  void want_hut();
  void want_farm();
  void want_butcher();
  void want_pigfarm();
  void want_mill();
  void want_baker();
  void want_sawmill();
  void want_steelsmelter();
  void want_toolmaker();
  void want_weaponsmith();
  void want_tower();
  void want_fortress();
  void want_goldsmelter();
  void want_castle();

  unsigned int minimum(unsigned int a, unsigned int b);
  unsigned int want_curve(unsigned int have, unsigned int need, int shift,
                          int step, unsigned int base);
  unsigned int want_share(unsigned int want, unsigned int s1, unsigned int s2,
                          int* second);
  unsigned int stone_needed();
  unsigned int miners_available();
  unsigned int incomplete_mines();
  unsigned int knights_available();
  unsigned int incomplete_military();
  unsigned int want_scale(AILocation* loc);
  unsigned int want_scale_mine(AILocation* loc);
};

#endif  // SRC_AI_CONTROLLER_H_
