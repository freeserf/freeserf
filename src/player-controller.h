/*
 * player-controller.h - Sources of player decisions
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

#ifndef SRC_PLAYER_CONTROLLER_H_
#define SRC_PLAYER_CONTROLLER_H_
#include "src/map-geometry.h"
#include "src/player-actions.h"
class Game;
class Player;
class Building;
class SaveReaderText;
class SaveWriterText;
class PlayerController {
 public:
  enum Type { Human, Computer };
  PlayerController(Game* game, Player& player);
  virtual ~PlayerController() = default;
  virtual Type type() const = 0;
  const Player&
  get_player() const {
    return player;
  }
  PlayerActions&
  get_actions() {
    return actions;
  }
  virtual unsigned int
  default_face() const {
    return 12;
  }
  virtual void
  init(unsigned int intelligence) {}
  virtual void
  init_view(unsigned int face) {}
  virtual void
  after_player_update() {}
  virtual void
  after_morale_update() {}
  virtual void
  scan_sites() {}
  virtual void
  update_build_damping(unsigned int elapsed) {}
  virtual bool
  take_turn() {
    return false;
  }
  virtual void
  object_removed(unsigned int id, bool building) {}
  virtual void
  building_conquered(MapPos flag_pos) {}
  virtual void
  castle_given(MapPos pos) {}
  virtual void
  update_construction(const Building& building) {}
  virtual int
  legacy_build_bits() const {
    return 0;
  }
  virtual void
  read_legacy_build_bits(int bits) {}
  virtual void
  read_state(SaveReaderText& reader) {}
  virtual void
  write_state(SaveWriterText& writer) const {}

 protected:
  Game* game;
  const Player& player;
  PlayerActions actions;
};
#endif  // SRC_PLAYER_CONTROLLER_H_
