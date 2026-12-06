/*
 * ai.h - Computer player of the Amiga original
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

#ifndef SRC_AI_H_
#define SRC_AI_H_

#include <set>

class SaveReaderTextValue;
class SaveWriterTextValue;

#include "src/map-geometry.h"

class Game;
class Player;

/* Weighted counts of terrain, objects and buildings around a site. */
typedef struct AIPoi {
  typedef enum ShoreState {
    ShoreUnchecked,
    ShoreOpen,
    ShoreBlocked
  } ShoreState;
  ShoreState shore;

  int own_land;
  int free_land;
  int enemy_land;
  int grass;
  int mountain;
  int water;
  int buildings[24];
  int trees;
  int meadow;
  int stones;
  int signs[4];
  int roads;
  int deposits[4];
  int other_objects;
  int empty_signs;
} AIPoi;

struct AIPosition {
  int col;
  int row;
};

struct AILocation : AIPosition {
  int value;
};

/* AI fields of the player record. */

#endif  // SRC_AI_H_
