/*
 * human-controller.h - Human player input and selection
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

#ifndef SRC_HUMAN_CONTROLLER_H_
#define SRC_HUMAN_CONTROLLER_H_
#include "src/player-controller.h"
class HumanController : public PlayerController {
 public:
  HumanController(Game* game, Player& player);
  ~HumanController() override;
  void object_removed(unsigned int id, bool building) override;
  struct AttackSelection {
    unsigned int target = 0;
    AttackOptions options;
    int knights = 0;
  };
  AttackSelection attack_selection;
  unsigned int selected_object = 0;
  int prepare_attack(unsigned int target_id);
  bool start_attack();
  Type
  type() const override {
    return Human;
  }
};
#endif  // SRC_HUMAN_CONTROLLER_H_
