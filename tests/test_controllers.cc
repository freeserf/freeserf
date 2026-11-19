/*
 * test_controllers.cc - Tests of player control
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

#include <gtest/gtest.h>

#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>
#include <typeinfo>
#include <vector>

#include "src/ai-controller.h"
#include "src/game.h"
#include "src/human-controller.h"
#include "src/mission.h"
#include "src/savegame.h"

static std::string
controller_save(Game* game) {
  std::ostringstream output;
  GameStore::get_instance().write(&output, game);
  return output.str();
}

TEST(Controllers, OnePlayerType) {
  PGame game = GameInfo::get_mission(9)->instantiate();
  ASSERT_NE(nullptr, game);
  for (unsigned int index : {0u, 1u}) {
    ASSERT_NE(nullptr, game->get_player(index));
    Player* player = game->get_player(index);
    EXPECT_TRUE(typeid(Player) == typeid(*player));
  }
  EXPECT_NE(nullptr, dynamic_cast<HumanController*>(game->get_controller(0)));
  EXPECT_NE(nullptr, dynamic_cast<AIController*>(game->get_controller(1)));
}

TEST(Controllers, HumanAndAIUseSameActions) {
  PGame game = GameInfo::get_mission(9)->instantiate();
  Player* player = game->get_player(1);
  PlayerController* original = game->get_controller(1);
  HumanController human(game.get(), *player);
  ASSERT_TRUE(
      original->get_actions().set_priority(PlayerActions::FoodCoalmine, 12345));
  EXPECT_EQ(12345, player->get_food_coalmine());
  ASSERT_TRUE(
      human.get_actions().set_priority(PlayerActions::FoodCoalmine, 23456));
  EXPECT_EQ(23456, player->get_food_coalmine());
  EXPECT_EQ(original, game->get_controller(1));
  EXPECT_TRUE(game->is_computer(1));
  EXPECT_FALSE(
      human.get_actions().set_priority(PlayerActions::FoodCoalmine, -1));
  EXPECT_EQ(23456, player->get_food_coalmine());
}

TEST(Controllers, InspectingAttackDoesNotChangeGame) {
  PGame game = GameInfo::get_mission(9)->instantiate();
  const Building* target = nullptr;
  for (const Building* building : game->get_buildings()) {
    if (building->get_owner() == 1 && building->is_military()) {
      target = building;
      break;
    }
  }
  ASSERT_NE(nullptr, target);
  std::string before = controller_save(game.get());
  AttackOptions options =
      game->get_player(0)->query_attack(target->get_position());
  EXPECT_EQ(target->get_index(), options.target);
  EXPECT_EQ(before, controller_save(game.get()));
  AttackOptions again =
      game->get_controller(0)->get_actions().query_attack(target->get_index());
  EXPECT_EQ(options.total_knights, again.total_knights);
  EXPECT_EQ(before, controller_save(game.get()));
}

TEST(Controllers, HumanSelectionDoesNotOverwriteAISelection) {
  PGame game = GameInfo::get_mission(9)->instantiate();
  Player* player = game->get_player(1);
  HumanController first(game.get(), *player);
  HumanController second(game.get(), *player);
  first.attack_selection.knights = 8;
  second.attack_selection.knights = 3;
  EXPECT_EQ(8, first.attack_selection.knights);
  EXPECT_EQ(3, second.attack_selection.knights);
  EXPECT_TRUE(game->is_computer(1));
}

TEST(Controllers, RejectForeignObjectsAndInvalidSettings) {
  PGame game = GameInfo::get_mission(9)->instantiate();
  PlayerActions& actions = game->get_controller(0)->get_actions();
  const Building* enemy = nullptr;
  for (const Building* building : game->get_buildings()) {
    if (building->get_owner() == 1 && building->has_inventory()) {
      enemy = building;
      break;
    }
  }
  ASSERT_NE(nullptr, enemy);
  EXPECT_FALSE(actions.demolish_building(enemy->get_position()));
  Inventory* inventory =
      game->get_building(enemy->get_index())->get_inventory();
  ASSERT_NE(nullptr, inventory);
  EXPECT_FALSE(actions.set_inventory_resource_mode(inventory->get_index(),
                                                   Inventory::ModeOut));
  EXPECT_FALSE(actions.set_inventory_serf_mode(inventory->get_index(),
                                               Inventory::ModeOut));
  EXPECT_FALSE(actions.send_geologist(enemy->get_flag_index()));
  EXPECT_FALSE(actions.set_tool_priority(9, 100));
  EXPECT_FALSE(actions.set_knight_occupation(4, 0, 4));
  EXPECT_FALSE(actions.attack(0, 1));
}

TEST(Controllers, LegacySaveContinuesIdentically) {
  std::ifstream input(std::string(FREESERF_TEST_DATA_DIR) +
                      "/legacy-controller.save");
  ASSERT_TRUE(input.good());
  Game game;
  ASSERT_TRUE(GameStore::get_instance().read(&input, &game));
  EXPECT_NE(nullptr, dynamic_cast<AIController*>(game.get_controller(1)));
  Player* computer = game.get_player(1);
  EXPECT_TRUE(typeid(Player) == typeid(*computer));
  if (game.is_paused()) game.pause();
  for (int step = 0; step < 20000; step++) game.update();
  uint64_t hash = UINT64_C(14695981039346656037);
  for (unsigned char value : controller_save(&game)) {
    hash = (hash ^ value) * UINT64_C(1099511628211);
  }
  EXPECT_EQ(UINT64_C(15679495222956493463), hash);
}

TEST(Controllers, ReplacedHumanControllerDoesNotLeaveObservers) {
  Game game;
  game.init(3, Random("8667715887436237"));
  unsigned int index = game.add_player(40, 30, 40);
  Player* player = game.get_player(index);
  for (int count = 0; count < 10; count++) {
    game.create_controller(*player, true);
    game.create_controller(*player, false);
  }
  EXPECT_NE(nullptr,
            dynamic_cast<HumanController*>(game.get_controller(index)));
}

TEST(Controllers, InvalidActorIsRejected) {
  PGame game = GameInfo::get_mission(9)->instantiate();
  PlayerActions actions(game.get(), 1000);
  EXPECT_FALSE(actions.build_flag(game->get_map()->pos(5, 5)));
  EXPECT_FALSE(actions.set_priority(PlayerActions::FoodCoalmine, 100));
  EXPECT_FALSE(actions.set_tool_priority(0, 100));
  EXPECT_FALSE(actions.set_knight_occupation(0, 0, 4));
  EXPECT_EQ(0, actions.query_attack(1).total_knights);
  EXPECT_EQ(0, actions.promote_serfs_to_knights(1));
  actions.cycle_knights();
}

TEST(Controllers, ControllerKindDoesNotDependOnPortrait) {
  Game game;
  game.init(3, Random("8667715887436237"));
  unsigned int human_id = game.add_player(40, 30, 40, false);
  unsigned int computer_id = game.add_player(40, 30, 40, true);
  game.get_player(human_id)->init_view(Player::Color{0, 0, 0}, 1);
  game.get_player(computer_id)->init_view(Player::Color{0, 0, 0}, 12);
  EXPECT_FALSE(game.is_computer(human_id));
  EXPECT_TRUE(game.is_computer(computer_id));
  EXPECT_EQ(1u, game.get_player(human_id)->get_face());
  EXPECT_EQ(12u, game.get_player(computer_id)->get_face());
  std::string before = controller_save(&game);
  HumanController viewer(&game, *game.get_player(computer_id));
  EXPECT_FALSE(viewer.take_turn());
  EXPECT_EQ(before, controller_save(&game));
}

TEST(Controllers, HumanAttackPreviewDoesNotChangeWorldOrRandomState) {
  PGame game = GameInfo::get_mission(9)->instantiate();
  HumanController viewer(game.get(), *game->get_player(0));
  const Building* enemy = nullptr;
  for (const Building* building : game->get_buildings()) {
    if (building->get_owner() == 1 && building->is_military()) {
      enemy = building;
      break;
    }
  }
  ASSERT_NE(nullptr, enemy);
  std::string before = controller_save(game.get());
  viewer.prepare_attack(enemy->get_index());
  EXPECT_EQ(enemy->get_index(), viewer.attack_selection.target);
  EXPECT_EQ(before, controller_save(game.get()));
}

TEST(Controllers, TransportPolicyPreservesExistingAIBehavior) {
  PGame game = GameInfo::get_mission(9)->instantiate();
  Inventory* inventory = nullptr;
  for (const Building* building : game->get_buildings()) {
    if (building->get_owner() == 0 && building->has_inventory()) {
      inventory = game->get_building(building->get_index())->get_inventory();
      break;
    }
  }
  ASSERT_NE(nullptr, inventory);
  unsigned int flag_id = inventory->get_flag_index();
  ASSERT_NE(0u, flag_id);
  Serf* serf = game->create_serf();
  uint8_t data[16] = {};
  for (int i = 4; i < 8; i++) data[i] = 255;
  data[10] = Serf::StateTransporting;
  data[11] = 1;
  data[12] = static_cast<uint8_t>(flag_id);
  data[13] = static_cast<uint8_t>(flag_id / 256);
  SaveReaderBinary reader(data, sizeof(data));
  reader >> *serf;
  std::string destination = "dest\t" + std::to_string(flag_id) + "\n";
  ASSERT_NE(std::string::npos, serf->print_state().find(destination));
  PlayerActions& actions = game->get_controller(0)->get_actions();
  ASSERT_TRUE(actions.set_inventory_resource_mode(
      inventory->get_index(), Inventory::ModeOut,
      PlayerActions::PreserveDestinations));
  EXPECT_NE(std::string::npos, serf->print_state().find(destination));
  ASSERT_TRUE(actions.set_inventory_resource_mode(inventory->get_index(),
                                                  Inventory::ModeIn));
  ASSERT_TRUE(actions.set_inventory_resource_mode(inventory->get_index(),
                                                  Inventory::ModeOut));
  EXPECT_NE(std::string::npos, serf->print_state().find("dest\t0\n"));
}

TEST(Controllers, RemovedBuildingClearsHumanViewSelection) {
  PGame game = GameInfo::get_mission(9)->instantiate();
  HumanController viewer(game.get(), *game->get_player(0));
  const Building* own = nullptr;
  for (MapPos pos : game->get_map()->geom()) {
    if (viewer.get_actions().build_building(pos, Building::TypeHut)) {
      own = game->get_building_at_pos(pos);
      break;
    }
  }
  ASSERT_NE(nullptr, own);
  viewer.selected_object = own->get_index();
  ASSERT_TRUE(viewer.get_actions().demolish_building(own->get_position()));
  EXPECT_EQ(0u, viewer.selected_object);
}

TEST(Controllers, ConstructionAbandonmentIsAControllerCommand) {
  PGame game = GameInfo::get_mission(9)->instantiate();
  Player* player = game->get_player(1);
  PlayerController* ai = game->get_controller(1);
  Building* site = nullptr;
  for (MapPos pos : game->get_map()->geom()) {
    if (ai->get_actions().build_building(pos, Building::TypeHut)) {
      site = game->get_building_at_pos(pos);
      break;
    }
  }
  ASSERT_NE(nullptr, site);
  // Mark planks exhausted without restricting builder requests.
  player->set_emergency_bits(3);
  ASSERT_EQ(Building::UpdateResult::ConstructionReady,
            site->update(game->get_tick()));
  EXPECT_FALSE(site->is_burning());

  HumanController human(game.get(), *player);
  std::string before = controller_save(game.get());
  human.update_construction(*site);
  EXPECT_EQ(before, controller_save(game.get()));

  // Compare each AI roll with the same RNG state loaded from the save.
  Game reference;
  std::istringstream input(before);
  ASSERT_TRUE(GameStore::get_instance().read(&input, &reference));
  unsigned int limit = (65535 - site->get_progress()) / 32;
  for (int attempt = 0; attempt < 4096; attempt++) {
    bool abandon = reference.random_int() < limit;
    ai->update_construction(*site);
    EXPECT_EQ(abandon, site->is_burning());
    if (abandon) {
      std::string demolished = controller_save(game.get());
      site->update_construction_requests();
      EXPECT_EQ(demolished, controller_save(game.get()));
      return;
    }
  }
  FAIL() << "AI never abandoned construction with exhausted planks";
}


TEST(Controllers, ControllerStateRoundTripsInLegacyPlayerSection) {
  PGame original = GameInfo::get_mission(9)->instantiate();
  original->get_controller(1)->read_legacy_build_bits(19);
  std::string saved = controller_save(original.get());
  std::istringstream input(saved);
  Game loaded;
  ASSERT_TRUE(GameStore::get_instance().read(&input, &loaded));
  EXPECT_EQ(19, loaded.get_controller(1)->legacy_build_bits());
  EXPECT_EQ(original->get_player(1)->get_build_bits(),
            loaded.get_player(1)->get_build_bits());
  EXPECT_EQ(saved, controller_save(&loaded));
}

TEST(Controllers, BinarySaveRestoresControllerBits) {
  // Legacy game header, four player records, then eight bytes per map tile.
  const size_t header_size = 250;
  const size_t player_size = 8628;
  std::vector<uint8_t> data(header_size + 4 * player_size +
                            8 * MapGeometry(3).tile_count(), 0);
  data[190] = 3;  // map size
  data[180] = 49;  // scheduler slots
  for (size_t index = 0; index < 2; index++) {
    size_t start = header_size + index * player_size;
    data[start + 128] = index;  // player number
    data[start + 130] = index == 0 ? 64 : 192;  // in game, computer bit
    data[start + 131] = 23;  // spawning and all three controller flags
  }
  SaveReaderBinary reader(data.data(), data.size());
  Game loaded;
  reader >> loaded;
  ASSERT_NE(nullptr, loaded.get_player(0));
  ASSERT_NE(nullptr, loaded.get_player(1));
  EXPECT_FALSE(loaded.is_computer(0));
  EXPECT_TRUE(loaded.is_computer(1));
  EXPECT_EQ(4, loaded.get_player(0)->get_build_bits());
  EXPECT_EQ(4, loaded.get_player(1)->get_build_bits());
  EXPECT_EQ(0, loaded.get_controller(0)->legacy_build_bits());
  EXPECT_EQ(19, loaded.get_controller(1)->legacy_build_bits());
}

TEST(Controllers, OlderSaveWithoutAIStateRestoresControllerDefaults) {
  PGame original = GameInfo::get_mission(9)->instantiate();
  std::istringstream saved(controller_save(original.get()));
  std::ostringstream legacy;
  std::string line;
  while (std::getline(saved, line)) {
    if (line.find("  ai = ") == 0 || line.find("  ai_values = ") == 0 ||
        line.find("  ai_intelligence = ") == 0)
      continue;
    if (line.find("  face = ") == 0) line = "  face = -1";
    legacy << line << '\n';
  }
  std::istringstream input(legacy.str());
  Game loaded;
  ASSERT_TRUE(GameStore::get_instance().read(&input, &loaded));
  EXPECT_FALSE(loaded.is_computer(0));
  EXPECT_TRUE(loaded.is_computer(1));
  EXPECT_EQ(12u, loaded.get_player(0)->get_face());
  EXPECT_EQ(2u, loaded.get_player(1)->get_face());
  std::string restored = controller_save(&loaded);
  EXPECT_NE(std::string::npos, restored.find("  ai_intelligence = 65535\n"));
  std::istringstream round_trip(restored);
  Game reloaded;
  ASSERT_TRUE(GameStore::get_instance().read(&round_trip, &reloaded));
  EXPECT_EQ(restored, controller_save(&reloaded));
}
