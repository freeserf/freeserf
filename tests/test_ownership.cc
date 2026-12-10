/*
 * test_ownership.cc - Ownership checks for roads and military buildings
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

#include <sstream>
#include <string>

#include "src/building.h"
#include "src/flag.h"
#include "src/game.h"
#include "src/inventory.h"
#include "src/map-generator.h"
#include "src/player-actions.h"
#include "src/savegame.h"
#include "src/serf.h"

namespace {
class FlatMap : public ClassicMapGenerator {
 public:
  explicit FlatMap(const Map& map) : ClassicMapGenerator(map, Random()) {
    tiles.assign(map.geom().tile_count(),
                 {5, Map::TerrainGrass1, Map::TerrainGrass1,
                  Map::MineralsNone, 0, Map::ObjectNone});
  }
};

class Ownership : public ::testing::Test {
 protected:
  Game game;
  PMap map;
  Flag *center;
  Flag *first;
  Flag *second;

  void SetUp() override {
    ASSERT_TRUE(game.init(3, Random("8667715887436237")));
    game.add_player(35, 30, 40);
    game.add_player(35, 30, 40);
    map = game.get_map();
    FlatMap flat(*map);
    map->init_tiles(flat);
    center = make_flag(map->pos(20, 20), 0);
  }

  Flag* make_flag(MapPos pos, unsigned int owner) {
    Flag* flag = game.create_flag();
    flag->set_position(pos);
    flag->set_owner(owner);
    map->set_object(pos, Map::ObjectFlag, flag->get_index());
    map->set_owner(pos, owner);
    return flag;
  }

  void make_corner(Direction dir, unsigned int owner) {
    MapPos a = map->move(center->get_position(), dir);
    Direction next = turn_direction(dir, 1);
    MapPos b = map->move(center->get_position(), next);
    for (int i = 0; i < 3; i++) {
      a = map->move(a, dir);
      b = map->move(b, next);
    }
    first = make_flag(a, owner);
    second = make_flag(b, owner);
    MapPos pos = a;
    auto step = [&](Direction direction) {
      MapPos target = map->move(pos, direction);
      map->add_path(pos, direction);
      map->add_path(target, reverse_direction(direction));
      map->set_owner(target, owner);
      pos = target;
    };
    for (int i = 0; i < 3; i++) step(reverse_direction(dir));
    step(turn_direction(dir, 2));
    for (int i = 0; i < 3; i++) step(next);
    ASSERT_EQ(b, pos);
    first->link_with_flag(second, false, 7, reverse_direction(next),
                           reverse_direction(dir));
  }

  Building* make_building(Flag* flag, Building::Type type) {
    Building* building = game.create_building();
    MapPos pos = map->move_up_left(flag->get_position());
    building->set_position(pos);
    building->set_owner(flag->get_owner());
    Map::Object object = building->start_building(type);
    building->link_flag(flag->get_index());
    flag->link_building(building);
    map->set_object(pos, object, building->get_index());
    map->set_owner(pos, flag->get_owner());
    map->add_path(pos, DirectionDownRight);
    map->add_path(flag->get_position(), DirectionUpLeft);
    game.get_player(flag->get_owner())->building_founded(building);
    while (!building->is_done()) building->build_progress();
    return building;
  }

  Serf* make_inventory_knight(Flag* flag) {
    Building* building = make_building(flag, Building::TypeStock);
    Inventory* inventory = game.create_inventory();
    inventory->set_owner(flag->get_owner());
    inventory->set_building_index(building->get_index());
    inventory->set_flag_index(flag->get_index());
    building->set_inventory(inventory);
    flag->set_has_inventory();
    Serf* knight = game.create_serf();
    knight->set_owner(flag->get_owner());
    knight->init_generic(inventory);
    knight->set_type(Serf::TypeKnight0);
    inventory->serf_idle_in_stock(knight);
    return knight;
  }

  std::string snapshot() {
    std::ostringstream stream;
    GameStore::get_instance().write(&stream, &game);
    return stream.str();
  }
};
}  // namespace

class RoadCorner : public Ownership,
                  public ::testing::WithParamInterface<Direction> {};

TEST_P(RoadCorner, CannotMergeEnemyRoad) {
  make_corner(GetParam(), 1);
  std::string before = snapshot();
  EXPECT_FALSE(game.flag_has_road_corner(center->get_position()));
  EXPECT_FALSE(game.pull_roads_through_flag(center->get_position(),
                                             game.get_player(0)));
  EXPECT_TRUE(before == snapshot()) << "Rejected merge changed game state";
}

INSTANTIATE_TEST_SUITE_P(Corners, RoadCorner,
  ::testing::Values(DirectionRight, DirectionDownRight, DirectionDown,
                    DirectionLeft, DirectionUpLeft, DirectionUp));

TEST_P(RoadCorner, MergeFriendlyRoadPreservesConnectivity) {
  Direction dir = GetParam();
  Direction next = turn_direction(dir, 1);
  make_corner(dir, 0);
  ASSERT_TRUE(game.flag_has_road_corner(center->get_position()));
  ASSERT_TRUE(game.pull_roads_through_flag(center->get_position(),
                                           game.get_player(0)));
  EXPECT_EQ(center, first->get_other_end_flag(reverse_direction(dir)));
  EXPECT_EQ(center, second->get_other_end_flag(reverse_direction(next)));
  EXPECT_EQ(first, center->get_other_end_flag(dir));
  EXPECT_EQ(second, center->get_other_end_flag(next));
  EXPECT_FALSE(game.flag_has_road_corner(center->get_position()));
}

TEST_F(Ownership, CannotOperateAnotherPlayersFlag) {
  make_corner(DirectionRight, 0);
  std::string before = snapshot();
  PlayerActions actions(&game, 1);
  EXPECT_FALSE(actions.pull_roads_through_flag(center->get_position()));
  EXPECT_TRUE(before == snapshot()) << "Rejected merge changed game state";
}

TEST_F(Ownership, RoadOwnersAreCheckedEvenAfterLandChangesOwner) {
  make_corner(DirectionRight, 1);
  map->set_owner(map->move_right(center->get_position()), 0);
  map->set_owner(map->move_down_right(center->get_position()), 0);
  std::string before = snapshot();
  EXPECT_FALSE(game.flag_has_road_corner(center->get_position()));
  EXPECT_FALSE(game.pull_roads_through_flag(center->get_position(),
                                             game.get_player(0)));
  EXPECT_TRUE(before == snapshot()) << "Rejected merge changed game state";
}

TEST_F(Ownership, BothEndsOfExistingRoadMustBelongToPlayer) {
  make_corner(DirectionRight, 0);
  second->set_owner(1);
  std::string before = snapshot();
  EXPECT_FALSE(game.flag_has_road_corner(center->get_position()));
  EXPECT_FALSE(game.pull_roads_through_flag(center->get_position(),
                                             game.get_player(0)));
  EXPECT_TRUE(before == snapshot()) << "Rejected merge changed game state";
}

TEST_F(Ownership, EnemyKnightsAreNotDispatchedAfterRejectedMerge) {
  make_corner(DirectionRight, 1);
  Building* target = make_building(center, Building::TypeHut);
  Serf* enemy = make_inventory_knight(first);
  EXPECT_FALSE(game.pull_roads_through_flag(center->get_position(),
                                             game.get_player(0)));
  EXPECT_FALSE(game.send_serf_to_flag(center, Serf::TypeNone,
                                      Resource::TypeNone, Resource::TypeNone));
  EXPECT_EQ(Serf::StateIdleInStock, enemy->get_state());
  EXPECT_EQ(1u, enemy->get_owner());
  EXPECT_EQ(0, target->get_requested_in_stock(0));
  EXPECT_EQ(0u, target->get_res_count_in_stock(0));
  EXPECT_EQ(0u, target->get_first_knight());
}

TEST_F(Ownership, FriendlyKnightsAreDispatchedAfterMerge) {
  make_corner(DirectionRight, 0);
  Building* target = make_building(center, Building::TypeHut);
  Serf* friendly = make_inventory_knight(first);
  ASSERT_TRUE(game.pull_roads_through_flag(center->get_position(),
                                           game.get_player(0)));
  ASSERT_TRUE(game.send_serf_to_flag(center, Serf::TypeNone,
                                     Resource::TypeNone, Resource::TypeNone));
  EXPECT_EQ(Serf::StateReadyToLeaveInventory, friendly->get_state());
  EXPECT_EQ(0u, friendly->get_owner());
  EXPECT_EQ(1, target->get_requested_in_stock(0));
}

TEST_F(Ownership, MergeFriendlyCornerLeavesEnemyCornerUntouched) {
  make_corner(DirectionRight, 0);
  Flag* friendly_first = first;
  Flag* friendly_second = second;
  make_corner(DirectionLeft, 1);
  ASSERT_TRUE(game.flag_has_road_corner(center->get_position()));
  ASSERT_TRUE(game.pull_roads_through_flag(center->get_position(),
                                           game.get_player(0)));
  EXPECT_EQ(center, friendly_first->get_other_end_flag(DirectionLeft));
  EXPECT_EQ(center, friendly_second->get_other_end_flag(DirectionUpLeft));
  EXPECT_EQ(second, first->get_other_end_flag(DirectionRight));
  EXPECT_EQ(first, second->get_other_end_flag(DirectionDownRight));
  EXPECT_FALSE(center->has_path(DirectionLeft));
  EXPECT_FALSE(center->has_path(DirectionUpLeft));
  EXPECT_FALSE(game.flag_has_road_corner(center->get_position()));
}

TEST_F(Ownership, MergeStillRemovesFriendlyRoadLoops) {
  const Direction directions[] = {
    DirectionUp, DirectionRight, DirectionDown,
    DirectionDown, DirectionLeft, DirectionUp};
  MapPos pos = center->get_position();
  for (Direction dir : directions) {
    MapPos next = map->move(pos, dir);
    map->add_path(pos, dir);
    map->add_path(next, reverse_direction(dir));
    map->set_owner(next, 0);
    pos = next;
  }
  ASSERT_EQ(center->get_position(), pos);
  center->link_with_flag(center, false, 6, DirectionDown, DirectionUp);
  ASSERT_TRUE(game.flag_has_road_corner(center->get_position()));
  ASSERT_TRUE(game.pull_roads_through_flag(center->get_position(),
                                           game.get_player(0)));
  EXPECT_EQ(0, center->paths());
  for (Direction dir : directions) {
    EXPECT_EQ(0, map->paths(pos));
    pos = map->move(pos, dir);
  }
}
