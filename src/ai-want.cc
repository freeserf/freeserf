/*
 * ai-want.cc - Computer player: build wants per building type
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

#include <cstddef>
#include <cstdint>

#include "src/ai-controller.h"
#include "src/ai-internal.h"
#include "src/resource.h"

unsigned int
AIController::minimum(unsigned int a, unsigned int b) {
  return (a) < (b) ? (a) : (b);
}

unsigned int
AIController::want_curve(unsigned int have, unsigned int need, int shift,
                         int step, unsigned int base) {
  if (have < need)
    return (AIController::max_score -
            (((have * AIController::score_scale) >> shift) / need));
  have -= need;
  if (have >= 16) return 0;
  return (base - 1 - (have << step));
}

unsigned int
AIController::want_share(unsigned int want, unsigned int s1, unsigned int s2,
                         int* second) {
  if (s1 == 0) {
    *second = (s2 != 0) ? want : 0;
    return 0;
  }
  if (s2 == 0) {
    *second = 0;
    return s1;
  }
  if (s1 == s2) {
    *second = want;
    return want;
  }
  if (s2 > s1) {
    *second = want;
    return AIController::scale_score((s1 * AIController::score_scale) / s2,
                                     want);
  }
  *second =
      AIController::scale_score((s2 * AIController::score_scale) / s1, want);
  return want;
}

unsigned int
AIController::stone_needed() {
  unsigned int demand = AIController::add_score(
      player.get_incomplete_building_count(Building::TypeFortress),
      player.get_incomplete_building_count(Building::TypeFortress));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeStock));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeFarm));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeButcher));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypePigFarm));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeMill));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeBaker));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeSawmill));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeSteelSmelter));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeToolMaker));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeWeaponSmith));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeTower));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeGoldSmelter));
  demand = AIController::add_score(demand, demand);
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeStoneMine));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeHut));
  demand = AIController::add_score(demand, 8);
  return demand;
}

unsigned int
AIController::miners_available() {
  unsigned int value =
      minimum(idle_serfs[Serf::TypeGeneric], resources[Resource::TypePick]);
  unsigned int demand =
      player.get_incomplete_building_count(Building::TypeStonecutter);
  if (demand >= idle_serfs[Serf::TypeStonecutter]) {
    demand -= idle_serfs[Serf::TypeStonecutter];
    value = (value >= demand) ? value - demand : 0;
  }
  return (value + idle_serfs[Serf::TypeMiner]);
}

/* Incomplete mines of all four kinds. */
unsigned int
AIController::incomplete_mines() {
  return (player.get_incomplete_building_count(Building::TypeStoneMine) +
          player.get_incomplete_building_count(Building::TypeCoalMine) +
          player.get_incomplete_building_count(Building::TypeIronMine) +
          player.get_incomplete_building_count(Building::TypeGoldMine));
}

unsigned int
AIController::knights_available() {
  unsigned int value =
      minimum(idle_serfs[Serf::TypeGeneric], resources[Resource::TypeSword]);
  value = minimum(value, resources[Resource::TypeShield]);
  value = (value + idle_serfs[Serf::TypeKnight0] +
           idle_serfs[Serf::TypeKnight1] + idle_serfs[Serf::TypeKnight2] +
           idle_serfs[Serf::TypeKnight3] + idle_serfs[Serf::TypeKnight4]);
  return value;
}

unsigned int
AIController::incomplete_military() {
  return (player.get_incomplete_building_count(Building::TypeHut) +
          player.get_incomplete_building_count(Building::TypeTower) +
          player.get_incomplete_building_count(Building::TypeFortress));
}

unsigned int
AIController::want_scale(AILocation* loc) {
  unsigned int sum = 0;
  int i;
  for (i = 0; i < 8; i++) sum += (loc[i].value);
  return (sum >> 3);
}

unsigned int
AIController::want_scale_mine(AILocation* loc) {
  unsigned int second_best = 0, best = 0;
  int i;
  /* Original bug: the unrolled loop reads (A3) eight times without
     advancing, so the result is just the value of the first site.
     Each of the 8 sites is used here. */
  for (i = 0; i < 8; i++) {
    unsigned int v = (loc[i].value);
    if (v > second_best) {
      second_best = v;
      if (second_best > best) {
        unsigned int t = second_best;
        second_best = best;
        best = t;
      }
    }
  }
  return ((second_best >> 1) + (best >> 1));
}

void
AIController::want_flag() {
  if ((idle_serfs[Serf::TypeTransporter] + idle_serfs[Serf::TypeGeneric]) < 3)
    return;
  if (want_scale(locations[0]) == 0) return;
  build_want[25 - 1] = AIController::scale_score(56000, build_damp[25 - 1]);
}

void
AIController::want_fisher() {
  unsigned int value, demand, factor, count, s1, s2;
  int farm;

  /* Food demand of the mines weighted by their food stock fill. */
  demand = (player.get_completed_building_count(Building::TypeStoneMine) +
            player.get_incomplete_building_count(Building::TypeStoneMine));
  count = (demand < 8192 ? demand : 8191) << 3;
  value =
      AIController::scale_score(count, stock_fill[AIController::StonemineFood]);

  factor = (player.get_completed_building_count(Building::TypeCoalMine) +
            player.get_incomplete_building_count(Building::TypeCoalMine));
  demand = (demand + factor);
  count = (factor < 8192 ? factor : 8191) << 3;
  value = (value + AIController::scale_score(
                       count, stock_fill[AIController::CoalmineFood]));

  factor = (player.get_completed_building_count(Building::TypeIronMine) +
            player.get_incomplete_building_count(Building::TypeIronMine));
  demand = (demand + factor);
  count = (factor < 8192 ? factor : 8191) << 3;
  value = (value + AIController::scale_score(
                       count, stock_fill[AIController::IronmineFood]));

  factor = (player.get_completed_building_count(Building::TypeGoldMine) +
            player.get_incomplete_building_count(Building::TypeGoldMine));
  demand = (demand + factor);
  count = (factor < 8192 ? factor : 8191) << 3;
  value = AIController::add_score(
      value,
      AIController::scale_score(count, stock_fill[AIController::GoldmineFood]));

  /* Food in stock. */
  value = AIController::add_score(value, resources[Resource::TypeFish]);
  value = AIController::add_score(value, resources[Resource::TypeMeat]);
  value = AIController::add_score(value, resources[Resource::TypeBread]);
  if (player.get_completed_building_count(Building::TypeButcher) != 0)
    value = AIController::add_score(value, resources[Resource::TypePig]);
  if (player.get_completed_building_count(Building::TypeBaker) != 0) {
    value = AIController::add_score(value, resources[Resource::TypeFlour]);
    if (player.get_completed_building_count(Building::TypeMill) != 0) {
      value = AIController::add_score(value, resources[Resource::TypeWheat]);
    }
  }

  if (demand < 8) {
    value = (value + value);
    if (demand < 4) {
      value = (value + value);
      if (demand < 2) value = (value + value);
    }
  }

  if (demand >= 8192) demand = 8191;
  demand <<= 3;
  value = (value >= demand) ? value - demand : 0;

  if (value < 32) {
    value = (AIController::max_score - (value << 10));
  } else if (value < 80) {
    value = (AIController::max_score - (value << 9) - 16384);
  } else if (value < 112) {
    value = (28673 - 1 - (value << 8));
  } else {
    value = 0;
  }

  s1 = want_scale(locations[1]);
  s2 = want_scale(locations[12]);
  demand = want_share(value, s1, s2, &farm);
  build_want[Building::TypeFarm - 1] = farm;

  value = minimum(idle_serfs[Serf::TypeGeneric], resources[Resource::TypeRod]);
  value = (value + idle_serfs[Serf::TypeFisher]);
  if (player.get_incomplete_building_count(Building::TypeFisher) >= value)
    return;

  build_want[Building::TypeFisher - 1] =
      AIController::scale_score(demand, build_damp[Building::TypeFisher - 1]);
}

void
AIController::want_lumberjack() {
  unsigned int value, demand, factor;

  value = minimum(idle_serfs[Serf::TypeGeneric], resources[Resource::TypeAxe]);
  value = (value + idle_serfs[Serf::TypeLumberjack]);
  if (player.get_incomplete_building_count(Building::TypeLumberjack) >= value)
    return;

  if ((player.get_completed_building_count(Building::TypeLumberjack) +
       player.get_incomplete_building_count(Building::TypeLumberjack)) == 0) {
    build_want[Building::TypeLumberjack - 1] = AIController::max_score;
    return;
  }

  /* Planks and lumber available. */
  value = AIController::add_score(resources[Resource::TypeLumber],
                                  resources[Resource::TypePlank]);
  factor = player.get_completed_building_count(Building::TypeBoatbuilder);
  factor = (factor < 8192 ? factor : 8191) << 3;
  value = AIController::add_score(
      value, AIController::scale_score(
                 factor, stock_fill[AIController::BoatbuilderPlank]));
  factor = player.get_completed_building_count(Building::TypeToolMaker);
  factor = (factor < 8192 ? factor : 8191) << 3;
  value = AIController::add_score(
      value, AIController::scale_score(
                 factor, stock_fill[AIController::ToolmakerPlank]));

  /* Planks needed. */
  demand = AIController::add_score(
      player.get_completed_building_count(Building::TypeToolMaker),
      player.get_incomplete_building_count(Building::TypeFortress));
  demand = AIController::add_score(demand, demand);
  demand = AIController::add_score(
      demand, player.get_completed_building_count(Building::TypeBoatbuilder));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeStoneMine));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeCoalMine));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeIronMine));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeGoldMine));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeStock));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeFarm));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeButcher));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypePigFarm));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeMill));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeBaker));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeSawmill));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeSteelSmelter));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeToolMaker));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeWeaponSmith));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeTower));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeGoldSmelter));
  demand = AIController::add_score(demand, demand);
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeFisher));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeLumberjack));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeBoatbuilder));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeStonecutter));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeForester));
  demand = AIController::add_score(
      demand, player.get_incomplete_building_count(Building::TypeHut));

  value = (value >= demand) ? value - demand : 0;

  if (value < 64) {
    value = (AIController::max_score - (value << 9));
  } else if (value < 112) {
    value = (AIController::max_score - (value << 9));
  } else if (value < 144) {
    value = (AIController::max_score - (value << 8) - 28671);
  } else {
    value = 0;
  }

  build_want[Building::TypeLumberjack - 1] = AIController::scale_score(
      value, build_damp[Building::TypeLumberjack - 1]);
}

void
AIController::want_boatbuilder() {
  unsigned int value;

  value =
      minimum(idle_serfs[Serf::TypeGeneric], resources[Resource::TypeHammer]);
  value = (value + idle_serfs[Serf::TypeBoatBuilder]);
  if (player.get_incomplete_building_count(Building::TypeBoatbuilder) >= value)
    return;

  value = resources[Resource::TypeBoat];
  if (value == 0) {
    value = 35000;
  } else if (value < 2) {
    value = 20000;
  } else if (value < 8) {
    value = (10240 - 1 - (value << 10));
  } else {
    value = 0;
  }

  actions.set_priority(PlayerActions::PlanksBoatbuilder, value);
  build_want[Building::TypeBoatbuilder - 1] = AIController::scale_score(
      value, build_damp[Building::TypeBoatbuilder - 1]);
}

void
AIController::want_stonecutter() {
  unsigned int value, demand;

  /* Picks are kept for missing coal and iron mines and for the
     miners needed by incomplete mines. */
  value = minimum(idle_serfs[Serf::TypeGeneric], resources[Resource::TypePick]);
  if (player.get_completed_building_count(Building::TypeCoalMine) == 0 &&
      value > 0)
    value -= 1;
  if (player.get_completed_building_count(Building::TypeIronMine) == 0 &&
      value > 0)
    value -= 1;
  demand = incomplete_mines();
  if (demand >= idle_serfs[Serf::TypeMiner]) {
    demand -= idle_serfs[Serf::TypeMiner];
    value = (value >= demand) ? value - demand : 0;
  }
  value = (value + idle_serfs[Serf::TypeStonecutter]);
  if (player.get_incomplete_building_count(Building::TypeStonecutter) >= value)
    return;

  value = resources[Resource::TypeStone];
  demand = stone_needed();
  value = (value >= demand) ? value - demand : 0;

  if (value < 16) {
    value = (AIController::max_score - (value << 11));
  } else if (value < 64) {
    value = (AIController::max_score - (value << 9) - 24576);
  } else if (value < 320) {
    value = (10241 - 1 - (value << 5));
  } else {
    value = 0;
  }

  demand = want_scale(locations[4]);
  if (demand >= 1024) demand = 1023;
  value = AIController::scale_score(value, demand << 6);
  build_want[Building::TypeStonecutter - 1] = AIController::scale_score(
      value, build_damp[Building::TypeStonecutter - 1]);
}

void
AIController::want_stonemine() {
  unsigned int value, demand, factor;

  value = miners_available();
  if (player.get_completed_building_count(Building::TypeCoalMine) == 0) {
    if (value == 0) return;
    value -= 1;
  }
  if (player.get_completed_building_count(Building::TypeIronMine) == 0) {
    if (value == 0) return;
    value -= 1;
  }
  if (value <= incomplete_mines()) return;

  value = want_scale_mine(locations[5]);
  factor = resources[Resource::TypeStone];
  demand = stone_needed();
  if (factor < demand) {
    if (value >= 4080) value = 4079;
    value <<= 4;
  } else {
    if (value >= 8000) value = 7999;
    demand = (resources[Resource::TypeStone] << 4);
    value = (value >= demand) ? value - demand : 0;
    value = (value << 3);
  }

  build_want[Building::TypeStoneMine - 1] =
      AIController::scale_score(value, build_damp[Building::TypeStoneMine - 1]);
}

void
AIController::want_coalmine() {
  unsigned int value, demand;

  value = miners_available();
  if (player.get_completed_building_count(Building::TypeIronMine) == 0) {
    if (value == 0) return;
    value -= 1;
  }
  if (incomplete_mines() >= value) return;

  value = want_scale_mine(locations[6]);
  if (value >= 8000) value = 7999;
  demand = (resources[Resource::TypeCoal] << 2);
  value = (value >= demand) ? value - demand : 0;
  value <<= 3;
  if (value > AIController::max_score) value = AIController::max_score;

  build_want[Building::TypeCoalMine - 1] =
      AIController::scale_score(value, build_damp[Building::TypeCoalMine - 1]);
}

void
AIController::want_ironmine() {
  unsigned int value, demand;

  value = miners_available();
  if (player.get_completed_building_count(Building::TypeCoalMine) == 0) {
    if (value == 0) return;
    value -= 1;
  }
  if (incomplete_mines() >= value) return;

  value = want_scale_mine(locations[7]);
  if (value >= 8000) value = 7999;
  demand = (resources[Resource::TypeIronOre] << 3);
  value = (value >= demand) ? value - demand : 0;
  value <<= 3;
  if (value > AIController::max_score) value = AIController::max_score;

  build_want[Building::TypeIronMine - 1] =
      AIController::scale_score(value, build_damp[Building::TypeIronMine - 1]);
}

void
AIController::want_goldmine() {
  unsigned int value, demand;

  value = miners_available();
  if (player.get_completed_building_count(Building::TypeCoalMine) == 0) {
    if (value == 0) return;
    value -= 1;
  }
  if (player.get_completed_building_count(Building::TypeIronMine) == 0) {
    if (value == 0) return;
    value -= 1;
  }
  if (incomplete_mines() >= value) return;

  value = want_scale_mine(locations[8]);
  if (value >= 2040) value = 2039;
  demand = resources[Resource::TypeGoldOre];
  value = (value >= demand) ? value - demand : 0;
  value <<= 5;
  if (value > AIController::max_score) value = AIController::max_score;

  build_want[Building::TypeGoldMine - 1] =
      AIController::scale_score(value, build_damp[Building::TypeGoldMine - 1]);
}

void
AIController::want_forester() {
  unsigned int value, demand;

  value = (idle_serfs[Serf::TypeGeneric] + idle_serfs[Serf::TypeForester]);
  if (player.get_incomplete_building_count(Building::TypeForester) >= value)
    return;

  value = (player.get_completed_building_count(Building::TypeLumberjack) +
           player.get_incomplete_building_count(Building::TypeLumberjack));
  demand = (player.get_completed_building_count(Building::TypeForester) +
            player.get_incomplete_building_count(Building::TypeForester));
  if (demand < value) {
    value = want_scale(locations[9]);
    if (value >= 2000) value = 1999;
    value <<= 5;
  } else if (demand == 0) {
    build_want[Building::TypeForester - 1] = 0;
    return;
  } else if (value == 0) {
    value = 0;
  } else {
    value =
        (((static_cast<unsigned int>(value) * AIController::score_scale) - 1) /
         demand) >>
        5;
  }

  build_want[Building::TypeForester - 1] =
      AIController::scale_score(value, build_damp[Building::TypeForester - 1]);
}

void
AIController::want_stock() {
  unsigned int value, demand;

  if (player.get_incomplete_building_count(Building::TypeStock) >=
      idle_serfs[Serf::TypeGeneric])
    return;

  /* Large buildings count double. */
  value = ((player.get_completed_building_count(Building::TypeStoneMine) +
            player.get_incomplete_building_count(Building::TypeStoneMine)) +
           (player.get_completed_building_count(Building::TypeCoalMine) +
            player.get_incomplete_building_count(Building::TypeCoalMine)) +
           (player.get_completed_building_count(Building::TypeIronMine) +
            player.get_incomplete_building_count(Building::TypeIronMine)) +
           (player.get_completed_building_count(Building::TypeGoldMine) +
            player.get_incomplete_building_count(Building::TypeGoldMine)) +
           (player.get_completed_building_count(Building::TypeSteelSmelter) +
            player.get_incomplete_building_count(Building::TypeSteelSmelter)) +
           (player.get_completed_building_count(Building::TypeToolMaker) +
            player.get_incomplete_building_count(Building::TypeToolMaker)) +
           (player.get_completed_building_count(Building::TypeWeaponSmith) +
            player.get_incomplete_building_count(Building::TypeWeaponSmith)) +
           (player.get_completed_building_count(Building::TypeGoldSmelter) +
            player.get_incomplete_building_count(Building::TypeGoldSmelter)));
  value = AIController::add_score(value, value);
  value = AIController::add_score(
      value, player.get_incomplete_building_count(Building::TypeFisher));
  value = AIController::add_score(
      value, player.get_completed_building_count(Building::TypeFisher));
  value = AIController::add_score(
      value, player.get_incomplete_building_count(Building::TypeLumberjack));
  value = AIController::add_score(
      value, player.get_completed_building_count(Building::TypeLumberjack));
  value = AIController::add_score(
      value, player.get_incomplete_building_count(Building::TypeBoatbuilder));
  value = AIController::add_score(
      value, player.get_completed_building_count(Building::TypeBoatbuilder));
  value = AIController::add_score(
      value, player.get_incomplete_building_count(Building::TypeStonecutter));
  value = AIController::add_score(
      value, player.get_completed_building_count(Building::TypeStonecutter));
  value = AIController::add_score(
      value, player.get_incomplete_building_count(Building::TypeFarm));
  value = AIController::add_score(
      value, player.get_completed_building_count(Building::TypeFarm));
  value = AIController::add_score(
      value, player.get_incomplete_building_count(Building::TypeButcher));
  value = AIController::add_score(
      value, player.get_completed_building_count(Building::TypeButcher));
  value = AIController::add_score(
      value, player.get_incomplete_building_count(Building::TypePigFarm));
  value = AIController::add_score(
      value, player.get_completed_building_count(Building::TypePigFarm));
  value = AIController::add_score(
      value, player.get_incomplete_building_count(Building::TypeMill));
  value = AIController::add_score(
      value, player.get_completed_building_count(Building::TypeMill));
  value = AIController::add_score(
      value, player.get_incomplete_building_count(Building::TypeBaker));
  value = AIController::add_score(
      value, player.get_completed_building_count(Building::TypeBaker));
  value = AIController::add_score(
      value, player.get_incomplete_building_count(Building::TypeSawmill));
  value = AIController::add_score(
      value, player.get_completed_building_count(Building::TypeSawmill));

  if (resources[Resource::TypePlank] >= 80) {
    value = (value >> 4) + 4;
  } else if (resources[Resource::TypePlank] >= 40) {
    value = (value >> 4) + 2;
  } else if (value < 32) {
    value = 0;
  } else if (value < 64) {
    value = ((value - 32) >> 3) + 2;
  } else {
    value = (value >> 4) + 2;
  }

  demand = (player.get_completed_building_count(Building::TypeStock) +
            player.get_incomplete_building_count(Building::TypeStock));
  demand = want_curve(demand, value, 2, 8, 4097);
  if (demand >= 65200) demand = 65199;

  build_want[Building::TypeStock - 1] =
      AIController::scale_score(demand, build_damp[Building::TypeStock - 1]);
}

void
AIController::want_hut() {
  unsigned int value;

  if (incomplete_military() >= knights_available()) {
    return;
  }

  value = want_scale(locations[11]);
  if (value >= 16384) value = 16383;
  value <<= 2;
  if (value >= (max_hut_want)) value = (max_hut_want);

  build_want[Building::TypeHut - 1] =
      AIController::scale_score(value, build_damp[Building::TypeHut - 1]);
}

void
AIController::want_farm() {
  unsigned int value;

  value =
      minimum(idle_serfs[Serf::TypeGeneric], resources[Resource::TypeScythe]);
  value = (value + idle_serfs[Serf::TypeFarmer]);
  if (player.get_incomplete_building_count(Building::TypeFarm) >= value) {
    build_want[Building::TypeFarm - 1] = 0;
    return;
  }

  build_want[Building::TypeFarm - 1] = AIController::scale_score(
      build_want[Building::TypeFarm - 1], build_damp[Building::TypeFarm - 1]);
}

void
AIController::want_butcher() {
  unsigned int value, demand;

  value =
      minimum(idle_serfs[Serf::TypeGeneric], resources[Resource::TypeCleaver]);
  value = (value + idle_serfs[Serf::TypeButcher]);
  if (player.get_incomplete_building_count(Building::TypeButcher) >= value)
    return;

  value = (player.get_completed_building_count(Building::TypePigFarm) +
           player.get_incomplete_building_count(Building::TypePigFarm));
  demand = (player.get_completed_building_count(Building::TypeButcher) +
            player.get_incomplete_building_count(Building::TypeButcher));
  if (demand >= 16384) demand = 16383;
  demand <<= 2;
  demand = want_curve(demand, value, 2, 7, 2049);

  value = resources[Resource::TypePig];
  if (value >= 512) value = 511;
  value = AIController::add_score(value << 7, demand);

  build_want[Building::TypeButcher - 1] =
      AIController::scale_score(value, build_damp[Building::TypeButcher - 1]);
}

void
AIController::want_pigfarm() {
  unsigned int value, demand, factor, s1, s2;
  int mill;

  value = (idle_serfs[Serf::TypeGeneric] + idle_serfs[Serf::TypePigFarmer]);
  if (player.get_incomplete_building_count(Building::TypePigFarm) >= value)
    return;

  /* Wheat production. */
  value = (player.get_completed_building_count(Building::TypeFarm) +
           player.get_incomplete_building_count(Building::TypeFarm));
  if (value >= 16384) value = 16383;
  if (value == 0) return;
  value <<= 2;
  demand = AIController::add_score(resources[Resource::TypeWheat], 32) >> 6;
  value = AIController::add_score(value, demand);

  /* Wheat consumption: 12 per mill, 3 per pigfarm. */
  demand = (player.get_completed_building_count(Building::TypeMill) +
            player.get_incomplete_building_count(Building::TypeMill));
  demand = AIController::add_score(demand, demand);
  demand = AIController::add_score(demand, demand);
  factor = demand;
  demand = AIController::add_score(demand, demand);
  demand = AIController::add_score(demand, factor);
  factor = (player.get_completed_building_count(Building::TypePigFarm) +
            player.get_incomplete_building_count(Building::TypePigFarm)) *
           3;
  demand = (factor > AIController::max_score)
               ? AIController::max_score
               : AIController::add_score(demand, factor);

  demand = want_curve(demand, value, 2, 7, 2049);

  value = resources[Resource::TypeWheat];
  if (value >= 512) value = 511;
  value = AIController::add_score(value << 7, demand);

  s1 = want_scale(locations[14]);
  s2 = want_scale(locations[15]);
  demand = want_share(value, s1, s2, &mill);
  build_want[Building::TypeMill - 1] = mill;

  build_want[Building::TypePigFarm - 1] =
      AIController::scale_score(demand, build_damp[Building::TypePigFarm - 1]);
}

void
AIController::want_mill() {
  unsigned int value;

  value = (idle_serfs[Serf::TypeGeneric] + idle_serfs[Serf::TypeMiller]);
  if (player.get_incomplete_building_count(Building::TypeMill) >= value) {
    build_want[Building::TypeMill - 1] = 0;
    return;
  }

  build_want[Building::TypeMill - 1] = AIController::scale_score(
      build_want[Building::TypeMill - 1], build_damp[Building::TypeMill - 1]);
}

void
AIController::want_baker() {
  unsigned int value, demand;

  value = (idle_serfs[Serf::TypeGeneric] + idle_serfs[Serf::TypeBaker]);
  if (player.get_incomplete_building_count(Building::TypeBaker) >= value)
    return;

  value = (player.get_completed_building_count(Building::TypeMill) +
           player.get_incomplete_building_count(Building::TypeMill));
  demand = (player.get_completed_building_count(Building::TypeBaker) +
            player.get_incomplete_building_count(Building::TypeBaker));
  demand = want_curve(demand, value, 2, 7, 2049);

  value = resources[Resource::TypeFlour];
  if (value >= 512) value = 511;
  value = AIController::add_score(value << 7, demand);

  build_want[Building::TypeBaker - 1] =
      AIController::scale_score(value, build_damp[Building::TypeBaker - 1]);
}

void
AIController::want_sawmill() {
  unsigned int value, demand;

  value = minimum(idle_serfs[Serf::TypeGeneric], resources[Resource::TypeSaw]);
  value = (value + idle_serfs[Serf::TypeSawmiller]);
  if (player.get_incomplete_building_count(Building::TypeSawmill) >= value)
    return;

  value = (player.get_completed_building_count(Building::TypeLumberjack) +
           player.get_incomplete_building_count(Building::TypeLumberjack));
  demand = AIController::add_score(resources[Resource::TypeLumber], 32) >> 5;
  value = AIController::add_score(value, demand);

  demand = (player.get_completed_building_count(Building::TypeSawmill) +
            player.get_incomplete_building_count(Building::TypeSawmill)) *
           3;
  if (demand > AIController::max_score) demand = AIController::max_score;
  demand = want_curve(demand, value, 2, 7, 2049);

  value = resources[Resource::TypeLumber];
  if (value >= 512) value = 511;
  value = AIController::add_score(value << 7, demand);

  build_want[Building::TypeSawmill - 1] =
      AIController::scale_score(value, build_damp[Building::TypeSawmill - 1]);
}

void
AIController::want_steelsmelter() {
  unsigned int value, demand;

  value = (idle_serfs[Serf::TypeGeneric] + idle_serfs[Serf::TypeSmelter]);
  demand = (player.get_incomplete_building_count(Building::TypeSteelSmelter) +
            player.get_incomplete_building_count(Building::TypeGoldSmelter));
  if (demand >= value) return;

  value =
      minimum((player.get_completed_building_count(Building::TypeCoalMine) +
               player.get_incomplete_building_count(Building::TypeCoalMine)),
              (player.get_completed_building_count(Building::TypeIronMine) +
               player.get_incomplete_building_count(Building::TypeIronMine)));
  demand = minimum(resources[Resource::TypeIronOre],
                   resources[Resource::TypeCoal]) >>
           4;
  value = (value + demand + 1) >> 1;

  demand = (player.get_completed_building_count(Building::TypeSteelSmelter) +
            player.get_incomplete_building_count(Building::TypeSteelSmelter));
  demand = want_curve(demand, value, 2, 7, 2049);

  value = resources[Resource::TypeIronOre];
  if (value >= 1024) value = 1023;
  value = AIController::add_score(value << 6, demand);

  build_want[Building::TypeSteelSmelter - 1] = AIController::scale_score(
      value, build_damp[Building::TypeSteelSmelter - 1]);
}

void
AIController::want_toolmaker() {
  unsigned int value, demand, factor;
  int i;

  value = minimum(idle_serfs[Serf::TypeGeneric], resources[Resource::TypeSaw]);
  value = minimum(value, resources[Resource::TypeHammer]);
  value = (value + idle_serfs[Serf::TypeToolmaker]);
  if (player.get_incomplete_building_count(Building::TypeToolMaker) >= value)
    return;

  /* Highest tool priority. */
  factor = (player.get_tool_prio(0));
  for (i = 1; i < 9; i++) {
    if ((player.get_tool_prio(i)) > factor) factor = (player.get_tool_prio(i));
  }

  value = factor;
  if ((player.get_completed_building_count(Building::TypeToolMaker) +
       player.get_incomplete_building_count(Building::TypeToolMaker)) != 0) {
    demand =
        minimum(resources[Resource::TypePlank], resources[Resource::TypeSteel]);
    factor = minimum(
        (player.get_completed_building_count(Building::TypeLumberjack) +
         player.get_incomplete_building_count(Building::TypeLumberjack)),
        (player.get_completed_building_count(Building::TypeIronMine) +
         player.get_incomplete_building_count(Building::TypeIronMine)));
    demand = (demand + (factor << 4));
    factor = ((player.get_completed_building_count(Building::TypeToolMaker) +
               player.get_incomplete_building_count(Building::TypeToolMaker))
              << 6);
    demand = (demand >= factor) ? demand - factor : 0;
    if (demand >= 16) demand = 15;
    value = AIController::scale_score(value, demand << 12);
  }

  build_want[Building::TypeToolMaker - 1] =
      AIController::scale_score(value, build_damp[Building::TypeToolMaker - 1]);
}

void
AIController::want_weaponsmith() {
  unsigned int value, demand, factor;

  value =
      minimum(idle_serfs[Serf::TypeGeneric], resources[Resource::TypePincer]);
  value = minimum(value, resources[Resource::TypeHammer]);
  value = (value + idle_serfs[Serf::TypeWeaponSmith]);
  if (player.get_incomplete_building_count(Building::TypeWeaponSmith) >= value)
    return;

  value =
      minimum(resources[Resource::TypeSword], resources[Resource::TypeShield]);
  if (value < 64) {
    value = (AIController::max_score - (value << 9));
  } else if (value < 256) {
    value = (AIController::max_score - (value << 7) - 24576);
  } else if (value < 1280) {
    value = (10241 - 1 - (value << 3));
  } else {
    value = 0;
  }

  demand =
      (minimum(resources[Resource::TypeSteel], resources[Resource::TypeCoal]) +
       7);
  factor =
      minimum((player.get_completed_building_count(Building::TypeCoalMine) +
               player.get_incomplete_building_count(Building::TypeCoalMine)),
              (player.get_completed_building_count(Building::TypeIronMine) +
               player.get_incomplete_building_count(Building::TypeIronMine)));
  demand = (demand + (factor << 3));
  factor = ((player.get_completed_building_count(Building::TypeWeaponSmith) +
             player.get_incomplete_building_count(Building::TypeWeaponSmith))
            << 4);
  demand = (demand >= factor) ? demand - factor : 0;
  if (demand >= 16) demand = 15;
  demand = (demand << 12) + 4000;
  value = AIController::scale_score(value, demand);

  build_want[Building::TypeWeaponSmith - 1] = AIController::scale_score(
      value, build_damp[Building::TypeWeaponSmith - 1]);
}

void
AIController::want_tower() {
  unsigned int value, demand;

  if ((occupation_level) < 8) return;
  if (incomplete_military() >= knights_available()) {
    return;
  }

  /* Buildings to protect. */
  value = (player.get_completed_building_count(Building::TypeStoneMine) +
           player.get_completed_building_count(Building::TypeCoalMine) +
           player.get_completed_building_count(Building::TypeIronMine) +
           player.get_completed_building_count(Building::TypeGoldMine) +
           player.get_completed_building_count(Building::TypeFarm) +
           player.get_completed_building_count(Building::TypeButcher) +
           player.get_completed_building_count(Building::TypePigFarm) +
           player.get_completed_building_count(Building::TypeBaker) +
           player.get_completed_building_count(Building::TypeSawmill) +
           player.get_completed_building_count(Building::TypeSteelSmelter) +
           player.get_completed_building_count(Building::TypeToolMaker) +
           player.get_completed_building_count(Building::TypeWeaponSmith) +
           player.get_completed_building_count(Building::TypeGoldSmelter));
  demand = player.get_completed_building_count(Building::TypeStock);
  demand = (demand < 8192 ? demand : 8191) << 3;
  value = AIController::add_score(value, demand);

  /* Large military buildings. */
  demand = (player.get_completed_building_count(Building::TypeFortress) + 1);
  demand = AIController::add_score(demand, demand);
  demand = AIController::add_score(
      demand, player.get_completed_building_count(Building::TypeTower));
  if (demand >= 2048) demand = 2047;
  demand <<= 3;
  demand = want_curve(demand, value, 1, 7, 2049);

  build_want[Building::TypeFortress - 1] = demand;
  build_want[Building::TypeTower - 1] =
      AIController::scale_score(demand, build_damp[Building::TypeTower - 1]);
}

void
AIController::want_fortress() {
  if ((occupation_level) < 10) return;
  if (incomplete_military() >= knights_available()) {
    build_want[Building::TypeFortress - 1] = 0;
    return;
  }

  build_want[Building::TypeFortress - 1] =
      AIController::scale_score(build_want[Building::TypeFortress - 1],
                                build_damp[Building::TypeFortress - 1]);
}

void
AIController::want_goldsmelter() {
  unsigned int value, demand;

  value = (idle_serfs[Serf::TypeGeneric] + idle_serfs[Serf::TypeSmelter]);
  demand = (player.get_incomplete_building_count(Building::TypeSteelSmelter) +
            player.get_incomplete_building_count(Building::TypeGoldSmelter));
  if (demand >= value) return;

  value =
      minimum((player.get_completed_building_count(Building::TypeCoalMine) +
               player.get_incomplete_building_count(Building::TypeCoalMine)),
              (player.get_completed_building_count(Building::TypeGoldMine) +
               player.get_incomplete_building_count(Building::TypeGoldMine)));
  demand = minimum(resources[Resource::TypeGoldOre],
                   resources[Resource::TypeCoal]) >>
           4;
  value = (value + demand + 1) >> 1;

  demand = (player.get_completed_building_count(Building::TypeGoldSmelter) +
            player.get_incomplete_building_count(Building::TypeGoldSmelter));
  demand = want_curve(demand, value, 2, 7, 2049);

  value = resources[Resource::TypeGoldOre];
  if (value >= 1024) value = 1023;
  value = AIController::add_score(value << 6, demand);

  build_want[Building::TypeGoldSmelter - 1] = AIController::scale_score(
      value, build_damp[Building::TypeGoldSmelter - 1]);
}

void
AIController::want_castle() {
  unsigned int value, demand;

  if (idle_serfs[Serf::TypeGeologist] != 0) {
    if ((idle_serfs[Serf::TypeTransporter] + idle_serfs[Serf::TypeGeneric]) < 2)
      return;
  } else {
    value = ((player.get_land_area() >> 7) + 3);
    if (value < (player.get_serf_count(Serf::TypeGeologist))) return;
    if (resources[Resource::TypeHammer] == 0) return;
    if (idle_serfs[Serf::TypeGeneric] == 0) return;
    if ((idle_serfs[Serf::TypeGeneric] + idle_serfs[Serf::TypeTransporter]) < 3)
      return;
  }

  demand = want_scale(locations[25]);
  if (demand >= 15000) demand = 14999;
  demand <<= 2;

  build_want[Building::TypeCastle - 1] =
      AIController::scale_score(demand, build_damp[Building::TypeCastle - 1]);
}
