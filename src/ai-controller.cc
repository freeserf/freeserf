/*
 * player-ai.cc - Computer-controlled player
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

#include "src/ai-controller.h"

#include <set>

#include "src/game.h"
#include "src/misc.h"
#include "src/savegame.h"

/* The old shore scan shared its status with the road count. */
static int&
saved_roads(AIPoi& area) {
  return area.roads;
}

static int
saved_roads(const AIPoi& area) {
  if (area.shore == AIPoi::ShoreBlocked) return 100;
  if (area.shore == AIPoi::ShoreOpen) {
    return area.roads == 0 ? 65535 : area.roads - 1;
  }
  return area.roads;
}

/* Keep the established save order independent of object layout. */
template <typename State, typename Visitor>
void
visit_ai_state(State& state, Visitor visit) {
  visit(state.cursor_col);
  visit(state.cursor_row);
  visit(state.map_cursor_type);
  visit(state.panel_btn_type);
  visit(state.manage_index);
  visit(state.road_max_step_cost);
  visit(state.road_result);
  visit(state.flag_scan_pos);
  int reserved = 0;
  visit(reserved);
  visit(state.road_count);
  visit(state.flag_search_id);
  visit(state.road_next_step_cost);
  visit(state.occupation_level);
  visit(state.knights);
  visit(state.military_ratio);
  visit(state.knight_cycle_delay);
  visit(state.evacuate_delay);
  visit(state.phase);
  visit(state.counter);
  visit(state.build_threshold);
  visit(state.road_max_cost);
  for (auto& flag : state.conquered_flags) {
    visit(flag.col);
    visit(flag.row);
  }
  for (auto& area : state.poi) {
    visit(area.own_land);
    visit(area.free_land);
    visit(area.enemy_land);
    visit(area.grass);
    visit(area.mountain);
    visit(area.water);
    for (auto& count : area.buildings) visit(count);
    visit(area.trees);
    visit(area.meadow);
    visit(area.stones);
    for (auto& count : area.signs) visit(count);
    visit(saved_roads(area));
    for (auto& count : area.deposits) visit(count);
    visit(area.other_objects);
    visit(area.empty_signs);
  }
  for (auto& value : state.stock_fill) visit(value);
  for (auto& value : state.idle_serfs) visit(value);
  for (auto& value : state.resources) visit(value);
  for (auto& value : state.build_want) visit(value);
  for (auto& value : state.build_damp) visit(value);
  for (auto& category : state.locations) {
    for (auto& location : category) {
      visit(location.value);
      visit(location.col);
      visit(location.row);
    }
  }
}

class AIStateReader {
 private:
  const SaveReaderTextValue& value;
  size_t index = 0;

 public:
  explicit AIStateReader(const SaveReaderTextValue& value) : value(value) {}
  template <typename T>
  void
  operator()(T& field) {
    int saved;
    value[index++] >> saved;
    field = static_cast<T>(saved);
  }
};

class AIStateWriter {
 private:
  SaveWriterTextValue& value;

 public:
  explicit AIStateWriter(SaveWriterTextValue& value) : value(value) {}
  template <typename T>
  void
  operator()(const T& field) {
    value << static_cast<int>(field);
  }
};

void
AIController::read_ai_values(const SaveReaderTextValue& value) {
  for (auto& area : poi) area.shore = AIPoi::ShoreUnchecked;
  visit_ai_state(*this, AIStateReader(value));
  if (panel_btn_type == AIController::BuildFlag) {
    if (poi[0].roads == 65535) {
      poi[0].shore = AIPoi::ShoreOpen;
      poi[0].roads = 0;
    } else if (poi[0].roads == 100) {
      poi[0].shore = AIPoi::ShoreBlocked;
      poi[0].roads = 0;
    }
  }
  for (auto& flag : conquered_flags) {
    if (flag.col >= 32768) flag.col = -1;
    if (flag.row >= 32768) flag.row = -1;
  }
}

void
AIController::write_ai_values(SaveWriterTextValue& value) const {
  visit_ai_state(*this, AIStateWriter(value));
}

/* Only the save format represents attack preferences as a bit mask. */
void
AIController::read_attack_preferences(unsigned int saved) {
  preferred_attack_categories.clear();
  for (int category = AIController::SiteAttackSteelWeapons;
       category < AIController::SiteCategoryCount; category++) {
    if (saved % 2 != 0) {
      preferred_attack_categories.insert(
          static_cast<AIController::SiteCategory>(category));
    }
    saved /= 2;
  }
}

unsigned int
AIController::write_attack_preferences() const {
  unsigned int saved = 0;
  unsigned int weight = 1;
  for (int category = AIController::SiteAttackSteelWeapons;
       category < AIController::SiteCategoryCount; category++) {
    if (preferred_attack_categories.count(
            static_cast<AIController::SiteCategory>(category))) {
      saved += weight;
    }
    weight *= 2;
  }
  return saved;
}

void
AIController::init_character(size_t face_) {
  // Portraits and controller kind are independent; old setups use faces 1..11.
  if (face_ < 1 || face_ > 11) face_ = default_face();
  const int occupation[] = {13, 10, 16, 9, 10, 8, 6, 10, 12, 5, 8};
  const int strength[] = {10000, 13000, 16000, 16000, 18000, 20000,
                          19000, 18000, 30000, 23000, 26000};
  const int chance[] = {10000, 35000, 20000, 27000, 37000, 25000,
                        40000, 30000, 50000, 35000, 40000};
  const std::set<AIController::SiteCategory> preferences[] = {
      {},
      {AIController::SiteAttackGold, AIController::SiteAttackGoldDeposit},
      {},
      {AIController::SiteAttackSteelWeapons, AIController::SiteAttackTools,
       AIController::SiteAttackGold, AIController::SiteAttackFood,
       AIController::SiteAttackWoodStone},
      {AIController::SiteAttackFood},
      {AIController::SiteAttackGoldDeposit, AIController::SiteAttackIronDeposit,
       AIController::SiteAttackCoalDeposit,
       AIController::SiteAttackStoneDeposit},
      {AIController::SiteAttackSteelWeapons, AIController::SiteAttackTools},
      {AIController::SiteAttackWoodStone},
      {},
      {AIController::SiteAttackSteelWeapons,
       AIController::SiteAttackIronDeposit,
       AIController::SiteAttackCoalDeposit},
      {AIController::SiteAttackSteelWeapons, AIController::SiteAttackTools,
       AIController::SiteAttackGold, AIController::SiteAttackGoldDeposit},
  };
  const int strongest[] = {0,     30000, 5000,  40000, 50000, 20000,
                           45000, 35000, 65000, 25000, 30000};
  const int hut[] = {60000, 61000, 60000, 65400, 63000, 62000,
                     65000, 63000, 64000, 64000, 64000};

  max_occupation = occupation[face_ - 1];
  attack_strength = strength[face_ - 1];
  attack_chance = chance[face_ - 1];
  preferred_attack_categories = preferences[face_ - 1];
  strongest_chance = strongest[face_ - 1];
  max_hut_want = hut[face_ - 1];
}

AIController::AIController(Game* game, Player& player)
    : PlayerController(game, player), map(game->get_map()) {
  for (auto& damp : build_damp) damp = AIController::max_score;
  for (auto& flag : conquered_flags) {
    flag.col = -1;
    flag.row = -1;
  }
}

void
AIController::init(unsigned int level) {
  intelligence = 1300 * level + 13535;
}

void
AIController::init_view(unsigned int face) {
  game->set_max_next_index(49);
  init_character(face);
}

void
AIController::after_player_update() {
  if (!player.is_in_game()) return;
  if (evacuate_delay != 0) evacuate_delay--;
  if (knight_cycle_delay != 0) knight_cycle_delay--;
}

void
AIController::after_morale_update() {
  military_ratio = calc_military_ratio();
}

int
AIController::legacy_build_bits() const {
  return (no_military ? BIT(0) : 0) | (no_flag ? BIT(1) : 0) |
         (water_roads ? BIT(4) : 0);
}

void
AIController::read_legacy_build_bits(int bits) {
  no_military = BIT_TEST(bits, 0);
  no_flag = BIT_TEST(bits, 1);
  water_roads = BIT_TEST(bits, 4);
}

void
AIController::building_conquered(MapPos flag_pos) {
  for (auto& flag : conquered_flags) {
    if (flag.col < 0) {
      flag.col = map->pos_col(flag_pos);
      flag.row = map->pos_row(flag_pos);
      break;
    }
  }
}

void
AIController::castle_given(MapPos pos) {
  cursor_col = map->pos_col(pos);
  cursor_row = map->pos_row(pos);
  phase = AIController::PhaseWait;
  counter = 24;
}

void
AIController::read_state(SaveReaderText& reader) {
  /* Computer player state in the order used by earlier saves. */
  if (reader.has_value("ai")) {
    reader.value("ai_intelligence") >> intelligence;
    reader.value("ai_values")[0] >> max_occupation;
    reader.value("ai_values")[1] >> attack_strength;
    reader.value("ai_values")[2] >> attack_chance;
    unsigned int attack_preferences = 0;
    reader.value("ai_values")[3] >> attack_preferences;
    read_attack_preferences(attack_preferences);
    reader.value("ai_values")[4] >> strongest_chance;
    reader.value("ai_values")[5] >> max_hut_want;
    read_ai_values(reader.value("ai"));
  } else {
    /* Older saves have no computer player state: the AI starts with the
       values of its face and the highest intelligence, past the castle
       placement if the castle stands. */
    init_character(player.get_face());
    intelligence = (1300 * 40) + 13535;
    if (player.has_castle()) {
      phase = AIController::PhaseRun;
      counter = AIController::scheduler_period - 1;
    }
  }
}

void
AIController::write_state(SaveWriterText& writer) const {
  writer.value("ai_intelligence") << intelligence;
  writer.value("ai_values") << max_occupation;
  writer.value("ai_values") << attack_strength;
  writer.value("ai_values") << attack_chance;
  writer.value("ai_values") << write_attack_preferences();
  writer.value("ai_values") << strongest_chance;
  writer.value("ai_values") << max_hut_want;
  write_ai_values(writer.value("ai"));
}

unsigned int
AIController::add_score(unsigned int a, unsigned int b) {
  return a >= max_score || b >= max_score - a ? max_score : a + b;
}

unsigned int
AIController::subtract_score(unsigned int a, unsigned int b) {
  return a < b ? 0 : a - b;
}

unsigned int
AIController::scale_score(unsigned int score, unsigned int factor) {
  return score * factor / score_scale;
}

bool
AIController::take_turn() {
  if (game->random_int() >= intelligence) return false;
  step();
  return true;
}

void
AIController::update_construction(const Building& building) {
  if (should_abandon_construction(building)) {
    actions.demolish_building(building.get_position());
  }
}

bool
AIController::should_abandon_construction(const Building& building) {
  if (player.is_emergency_designated(building.get_index())) return false;
  int rolls =
      (player.is_out_of_planks() ? 1 : 0) + (player.is_out_of_stone() ? 1 : 0);
  unsigned int limit = (65535 - building.get_progress()) / 32;
  for (int i = 0; i < rolls; i++) {
    if (game->random_int() < limit) return true;
  }
  return false;
}
