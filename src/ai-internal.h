/*
 * ai-internal.h - Computer player of the Amiga original, shared parts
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

#ifndef SRC_AI_INTERNAL_H_
#define SRC_AI_INTERNAL_H_

#include <cstdint>

#include "src/ai.h"
#include "src/building.h"
#include "src/flag.h"
#include "src/game.h"
#include "src/inventory.h"
#include "src/map.h"
#include "src/player.h"
#include "src/serf.h"

typedef enum AISpace {
  AISpaceOpen = 0,
  AISpaceFilled,
  AISpaceImpassable,
  AISpaceFlag,
  AISpaceSmallBuilding,
  AISpaceLargeBuilding,
  AISpaceCastle,
  AISpaceInvalid /* object 127 */
} AISpace;

extern const AISpace ai_space_from_obj[128];

/* A tile cannot carry a new road when occupied by a building or an
   impassable object, or when entirely underwater. */
bool ai_map_blocked(Game* game, MapPos pos);

#endif  // SRC_AI_INTERNAL_H_
