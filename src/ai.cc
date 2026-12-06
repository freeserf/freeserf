/*
 * ai.cc - Computer player of the Amiga original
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

#include "src/ai.h"

#include <set>

#include "src/ai-internal.h"
#include "src/savegame.h"

const AISpace ai_space_from_obj[128] = {
    AISpaceOpen,           // NONE = 0,
    AISpaceFlag,           // FLAG,
    AISpaceSmallBuilding,  // SMALL_BUILDING,
    AISpaceLargeBuilding,  // LARGE_BUILDING,
    AISpaceCastle,         // CASTLE,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,

    AISpaceFilled,  // TREE_0 = 8,
    AISpaceFilled,  // TREE_1,
    AISpaceFilled,  // TREE_2, /* 10 */
    AISpaceFilled,  // TREE_3,
    AISpaceFilled,  // TREE_4,
    AISpaceFilled,  // TREE_5,
    AISpaceFilled,  // TREE_6,
    AISpaceFilled,  // TREE_7, /* 15 */

    AISpaceFilled,  // PINE_0,
    AISpaceFilled,  // PINE_1,
    AISpaceFilled,  // PINE_2,
    AISpaceFilled,  // PINE_3,
    AISpaceFilled,  // PINE_4, /* 20 */
    AISpaceFilled,  // PINE_5,
    AISpaceFilled,  // PINE_6,
    AISpaceFilled,  // PINE_7,

    AISpaceFilled,  // PALM_0,
    AISpaceFilled,  // PALM_1, /* 25 */
    AISpaceFilled,  // PALM_2,
    AISpaceFilled,  // PALM_3,

    AISpaceImpassable,  // WATER_TREE_0,
    AISpaceImpassable,  // WATER_TREE_1,
    AISpaceImpassable,  // WATER_TREE_2, /* 30 */
    AISpaceImpassable,  // WATER_TREE_3,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,
    AISpaceOpen,

    AISpaceImpassable,  // STONE_0 = 72,
    AISpaceImpassable,  // STONE_1,
    AISpaceImpassable,  // STONE_2,
    AISpaceImpassable,  // STONE_3, /* 75 */
    AISpaceImpassable,  // STONE_4,
    AISpaceImpassable,  // STONE_5,
    AISpaceImpassable,  // STONE_6,
    AISpaceImpassable,  // STONE_7,

    AISpaceImpassable,  // SANDSTONE_0, /* 80 */
    AISpaceImpassable,  // SANDSTONE_1,
    //
    AISpaceFilled,  // CROSS,
    AISpaceOpen,    // STUB,

    AISpaceOpen,  // STONE,
    AISpaceOpen,  // SANDSTONE_3, /* 85 */

    AISpaceOpen,  // CADAVER_0,
    AISpaceOpen,  // CADAVER_1,

    AISpaceImpassable,  // WATER_STONE_0,
    AISpaceImpassable,  // WATER_STONE_1,

    AISpaceFilled,  // CACTUS_0, /* 90 */
    AISpaceFilled,  // CACTUS_1,

    AISpaceFilled,  // DEAD_TREE,

    AISpaceFilled,  // FELLED_PINE_0,
    AISpaceFilled,  // FELLED_PINE_1,
    AISpaceFilled,  // FELLED_PINE_2, /* 95 */
    AISpaceFilled,  // FELLED_PINE_3,
    AISpaceOpen,    // FELLED_PINE_4,

    AISpaceFilled,  // FELLED_TREE_0,
    AISpaceFilled,  // FELLED_TREE_1,
    AISpaceFilled,  // FELLED_TREE_2, /* 100 */
    AISpaceFilled,  // FELLED_TREE_3,
    AISpaceOpen,    // FELLED_TREE_4,

    AISpaceFilled,  // NEW_PINE,
    AISpaceFilled,  // NEW_TREE,

    AISpaceImpassable,  // SEEDS_0, /* 105 */
    AISpaceImpassable,  // SEEDS_1,
    AISpaceImpassable,  // SEEDS_2,
    AISpaceImpassable,  // SEEDS_3,
    AISpaceImpassable,  // SEEDS_4,
    AISpaceImpassable,  // SEEDS_5, /* 110 */
    AISpaceOpen,        // FIELD_EXPIRED,

    AISpaceOpen,  // SIGN_LARGE_GOLD,
    AISpaceOpen,  // SIGN_SMALL_GOLD,
    AISpaceOpen,  // SIGN_LARGE_IRON,
    AISpaceOpen,  // SIGN_SMALL_IRON, /* 115 */
    AISpaceOpen,  // SIGN_LARGE_COAL,
    AISpaceOpen,  // SIGN_SMALL_COAL,
    AISpaceOpen,  // SIGN_LARGE_STONE,
    AISpaceOpen,  // SIGN_SMALL_STONE,

    AISpaceOpen,  // SIGN_EMPTY, /* 120 */

    AISpaceImpassable,  // FIELD_0,
    AISpaceImpassable,  // FIELD_1,
    AISpaceImpassable,  // FIELD_2,
    AISpaceImpassable,  // FIELD_3,
    AISpaceImpassable,  // FIELD_4, /* 125 */
    AISpaceImpassable,  // FIELD_5,
    AISpaceInvalid,     // 127
};

bool
ai_map_blocked(Game* game, MapPos pos) {
  if (game->get_map()->is_in_water(pos)) {
    return true;
  }
  AISpace space = ai_space_from_obj[game->get_map()->get_obj(pos)];
  return space >= AISpaceImpassable && space != AISpaceFlag;
}
