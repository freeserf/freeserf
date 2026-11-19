/*
 * test_ai.cc - Tests of the computer player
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

#include <memory>
#include <sstream>
#include <string>

#include "src/ai-controller.h"
#include "src/ai.h"
#include "src/building.h"
#include "src/game.h"
#include "src/mission.h"
#include "src/player.h"
#include "src/savegame.h"
#include "src/serf.h"

class AIControllerTest {
 public:
  static void PlacesCastle();
  static void BuildsEconomy();
  static void Deterministic();
  static void LoadedGameGoesOn();
  static void CastleGiven();
  static void ConqueredFlags();
  static void WantFlag();
  static void LegacyStateLayout();
  static void ShoreFlagRatings();
};

static const Player::Color kRed = {207, 99, 99};
static const Player::Color kCyan = {0, 227, 227};

static std::string
save_state(Game* game) {
  std::stringstream str;
  GameStore::get_instance().write(&str, game);
  return str.str();
}

static std::unique_ptr<Game>
load_state(const std::string& state) {
  std::stringstream str(state);
  std::unique_ptr<Game> game(new Game());
  if (!GameStore::get_instance().read(&str, game.get())) {
    return nullptr;
  }
  /* Loading pauses the game. */
  if (game->is_paused()) game->pause();
  return game;
}

/* A random map with two computer players (faces 1..11) that place their
   castles themselves. The generator of the game, seeded from the clock,
   is set through a save, so that every run is the same. */
static std::unique_ptr<Game>
two_computers(const char* seed, size_t face0, size_t face1) {
  GameInfo info{Random(seed)};
  info.remove_all_players();
  info.add_player(face0, kRed, 40, 30, 40);
  info.add_player(face1, kCyan, 40, 30, 40);
  std::string state = save_state(info.instantiate().get());
  size_t random = state.find("  random = ");
  state.replace(random, state.find('\n', random) - random,
                "  random = 1234567812345678");
  return load_state(state);
}

static int
buildings_done(const Player* player) {
  int count = 0;
  for (int type = Building::TypeFisher; type <= Building::TypeGoldSmelter;
       type++) {
    count += player->get_completed_building_count(type);
  }
  return count;
}

/* The computer players find a place for their castles and build it. */
void
AIControllerTest::PlacesCastle() {
  for (const char* seed : {"8667715887436237", "3141592653589793"}) {
    std::unique_ptr<Game> game = two_computers(seed, 1, 2);
    ASSERT_TRUE(game != nullptr);
    for (int step = 0; step < 5000; step++) game->update();
    for (unsigned int i = 0; i < 2; i++) {
      Player* player = game->get_player(i);
      EXPECT_TRUE(game->is_computer(player->get_index()));
      EXPECT_TRUE(player->has_castle()) << "seed " << seed << ", player " << i;
      /* Past the castle placement. */
      EXPECT_EQ(2, (*static_cast<AIController*>(
                        game->get_controller(player->get_index())))
                       .phase);
    }
  }
}

/* After 40000 steps (13 minutes of the game) the computer players have
   started the wood economy, and on this map their military buildings
   took more land. */
void
AIControllerTest::BuildsEconomy() {
  std::unique_ptr<Game> game = two_computers("1234567812345678", 1, 2);
  ASSERT_TRUE(game != nullptr);
  int castle_land[2] = {0, 0};
  for (int step = 0; step < 40000; step++) {
    game->update();
    for (unsigned int i = 0; i < 2; i++) {
      Player* player = game->get_player(i);
      if (castle_land[i] == 0 && player->has_castle()) {
        castle_land[i] = player->get_land_area();
      }
    }
  }
  for (unsigned int i = 0; i < 2; i++) {
    Player* player = game->get_player(i);
    EXPECT_GE(player->get_completed_building_count(Building::TypeLumberjack),
              1);
    EXPECT_GE(player->get_completed_building_count(Building::TypeSawmill), 1);
    EXPECT_GE(player->get_completed_building_count(Building::TypeHut) +
                  player->get_completed_building_count(Building::TypeTower),
              1);
    EXPECT_GE(buildings_done(player), 5);
    EXPECT_GT(player->get_land_area(), castle_land[i]);
  }
}

/* The same start gives the same game. */
void
AIControllerTest::Deterministic() {
  std::unique_ptr<Game> game1 = two_computers("2718281828459045", 5, 9);
  std::unique_ptr<Game> game2 = two_computers("2718281828459045", 5, 9);
  ASSERT_TRUE(game1 != nullptr && game2 != nullptr);
  for (int step = 0; step < 20000; step++) {
    game1->update();
    game2->update();
  }
  EXPECT_TRUE(save_state(game1.get()) == save_state(game2.get()));
}

/* A game of computer players saved and loaded goes on as the saved one:
   the state of the computer players is in the save. */
void
AIControllerTest::LoadedGameGoesOn() {
  std::unique_ptr<Game> game = two_computers("1234567812345678", 3, 7);
  ASSERT_TRUE(game != nullptr);
  for (int step = 0; step < 15000; step++) game->update();

  std::unique_ptr<Game> loaded = load_state(save_state(game.get()));
  ASSERT_TRUE(loaded != nullptr);
  for (int step = 1; step <= 15000; step++) {
    game->update();
    loaded->update();
    if (step % 1000 == 0) {
      ASSERT_TRUE(save_state(game.get()) == save_state(loaded.get()))
          << "The loaded game went another way by step " << step;
    }
  }
}

/* A mission gives the castle (mission 10 to the computer player): the
   placement phase is skipped. */
void
AIControllerTest::CastleGiven() {
  PGame game = GameInfo::get_mission(9)->instantiate();
  ASSERT_TRUE(game != nullptr);
  Player* player = game->get_player(1);
  ASSERT_TRUE(game->is_computer(player->get_index()));
  EXPECT_TRUE(player->has_castle());
  EXPECT_EQ(
      1,
      (*static_cast<AIController*>(game->get_controller(player->get_index())))
          .phase);
}

/* The flags of the conquered buildings are kept for a road: 8 places,
   only for computer players. */
void
AIControllerTest::ConqueredFlags() {
  GameInfo info{Random("8667715887436237")};
  info.remove_all_players();
  info.add_player(12, kRed, 40, 30, 40);
  info.add_player(1, kCyan, 40, 30, 40);
  PGame game = info.instantiate();
  ASSERT_TRUE(game != nullptr);
  PMap map = game->get_map();

  Player* human = game->get_player(0);
  ASSERT_FALSE(game->is_computer(human->get_index()));
  game->get_controller(human->get_index())->building_conquered(map->pos(3, 4));
  EXPECT_EQ(nullptr, dynamic_cast<AIController*>(
                         game->get_controller(human->get_index())));

  Player* computer = game->get_player(1);
  for (unsigned int i = 0; i < 9; i++) {
    game->get_controller(computer->get_index())
        ->building_conquered(map->pos(i + 1, 2 * i));
  }
  const AIPosition* flags =
      (*static_cast<AIController*>(game->get_controller(computer->get_index())))
          .conquered_flags;
  for (int i = 0; i < 8; i++) {
    EXPECT_EQ(i + 1, flags[i].col);
    EXPECT_EQ(2 * i, flags[i].row);
  }
}

/* want_flag: a flag alone is wanted with at least 3 idle transporters and
   generic serfs and a stored flag site. */
void
AIControllerTest::WantFlag() {
  PGame game = GameInfo::get_mission(0)->instantiate();
  ASSERT_TRUE(game != nullptr);
  Player* player = game->get_player(1);
  AIController& ai =
      (*static_cast<AIController*>(game->get_controller(player->get_index())));
  ai.build_damp[24] = 32768;
  ai.locations[0][3].value = 8; /* the mean of the 8 sites is 1 */

  ai.idle_serfs[Serf::TypeTransporter] = 2;
  ai.idle_serfs[Serf::TypeGeneric] = 1;
  ai.build_want[24] = 0;
  static_cast<AIController*>(game->get_controller(player->get_index()))
      ->want_flag();
  EXPECT_EQ((56000 * 32768) >> 16, ai.build_want[24]);

  ai.idle_serfs[Serf::TypeGeneric] = 0;
  ai.build_want[24] = 0;
  static_cast<AIController*>(game->get_controller(player->get_index()))
      ->want_flag();
  EXPECT_EQ(0, ai.build_want[24]);

  ai.idle_serfs[Serf::TypeGeneric] = 1;
  ai.locations[0][3].value = 0;
  static_cast<AIController*>(game->get_controller(player->get_index()))
      ->want_flag();
  EXPECT_EQ(0, ai.build_want[24]);
}

/* Existing saves contain 1177 values, independent of the C++ field layout. */
void
AIControllerTest::LegacyStateLayout() {
  std::ostringstream input;
  for (int i = 0; i < 1177; i++) {
    if (i != 0) input << ',';
    input << (i == 8 ? 0 : i == 17 ? 2 : i);
  }
  Game game;
  game.init(3, Random("8667715887436237"));
  game.add_player(40, 30, 40, true);
  AIController& state = *static_cast<AIController*>(game.get_controller(0));
  state.read_ai_values(SaveReaderTextValue(input.str()));
  EXPECT_EQ(37, state.poi[0].own_land);
  EXPECT_EQ(213, state.stock_fill[0]);
  EXPECT_EQ(234, state.idle_serfs[0]);
  EXPECT_EQ(261, state.resources[0]);
  EXPECT_EQ(337, state.locations[0][0].value);
  SaveWriterTextValue saved;
  state.write_ai_values(saved);
  EXPECT_EQ(input.str(), saved.get_value());
}

void
AIControllerTest::ShoreFlagRatings() {
  PGame game = GameInfo::get_mission(0)->instantiate();
  ASSERT_TRUE(game != nullptr);
  Player* player = game->get_player(1);
  AIController& state =
      (*static_cast<AIController*>(game->get_controller(player->get_index())));
  state.panel_btn_type = AIController::BuildFlag;
  state.poi[0] = AIPoi{};
  state.poi[0].shore = AIPoi::ShoreOpen;
  state.poi[0].water = 12;
  state.resources[Resource::TypeBoat] = 1;
  state.build_building_type = AIController::SiteFlag;
  const int expected[] = {35000, 40000, 0};
  for (int roads = 0; roads < 3; roads++) {
    state.poi[0].shore = AIPoi::ShoreOpen;
    state.poi[0].roads = roads;
    EXPECT_EQ(expected[roads], state.rate_site_dispatch());
    SaveWriterTextValue saved;
    state.write_ai_values(saved);
    state.read_ai_values(SaveReaderTextValue(saved.get_value()));
    EXPECT_EQ(expected[roads], state.rate_site_dispatch());
  }
  state.poi[0].shore = AIPoi::ShoreBlocked;
  EXPECT_EQ(0, state.rate_site_dispatch());
}

TEST(AI, PlacesCastle) { AIControllerTest::PlacesCastle(); }
TEST(AI, BuildsEconomy) { AIControllerTest::BuildsEconomy(); }
TEST(AI, Deterministic) { AIControllerTest::Deterministic(); }
TEST(AI, LoadedGameGoesOn) { AIControllerTest::LoadedGameGoesOn(); }
TEST(AI, CastleGiven) { AIControllerTest::CastleGiven(); }
TEST(AI, ConqueredFlags) { AIControllerTest::ConqueredFlags(); }
TEST(AI, WantFlag) { AIControllerTest::WantFlag(); }
TEST(AI, LegacyStateLayout) { AIControllerTest::LegacyStateLayout(); }
TEST(AI, ShoreFlagRatings) { AIControllerTest::ShoreFlagRatings(); }

TEST(AIController, PlayerTypesSurviveLoading) {
  PGame game = GameInfo::get_mission(0)->instantiate();
  ASSERT_TRUE(game != nullptr);
  EXPECT_EQ(nullptr, dynamic_cast<AIController*>(game->get_controller(0)));
  EXPECT_NE(nullptr, dynamic_cast<AIController*>(game->get_controller(1)));
  std::unique_ptr<Game> loaded = load_state(save_state(game.get()));
  ASSERT_TRUE(loaded != nullptr);
  EXPECT_EQ(nullptr, dynamic_cast<AIController*>(loaded->get_controller(0)));
  EXPECT_NE(nullptr, dynamic_cast<AIController*>(loaded->get_controller(1)));
}

TEST(AIController, HumanHasNoAIState) {
  Game game;
  game.init(3, Random("8667715887436237"));
  game.add_player(35, 30, 40);
  std::string saved = save_state(&game);
  EXPECT_EQ(std::string::npos, saved.find("  ai = "));
  EXPECT_EQ(std::string::npos, saved.find("  ai_values = "));
  EXPECT_EQ(std::string::npos, saved.find("  ai_intelligence = "));
}
