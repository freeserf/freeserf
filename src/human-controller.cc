/*
 * human-controller.cc - Human player input and selection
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

#include "src/human-controller.h"

#include "src/game.h"

int
HumanController::prepare_attack(unsigned int target_id) {
  attack_selection.target = target_id;
  attack_selection.options = actions.query_attack(target_id);
  return attack_selection.options.total_knights;
}

bool
HumanController::start_attack() {
  return actions.attack(attack_selection.target, attack_selection.knights);
}

HumanController::HumanController(Game* game, Player& player)
    : PlayerController(game, player) {
  game->add_input_observer(this);
}

HumanController::~HumanController() { game->remove_input_observer(this); }

void
HumanController::object_removed(unsigned int id, bool building) {
  if (selected_object == id) selected_object = 0;
  if (building && attack_selection.target == id)
    attack_selection = AttackSelection{};
}
