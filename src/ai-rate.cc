/*
 * ai-rate.cc - Computer player: site and attack ratings, area statistics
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

#include <algorithm>
#include <set>

#include "src/ai-controller.h"
#include "src/ai-internal.h"

/* Scores share the game's priority scale. Intermediate products use
   ordinary arithmetic; only complete scores are passed to the callers. */
unsigned int
AIController::clamp_count(unsigned int value, unsigned int limit) {
  return std::min(value, limit - 1);
}

unsigned int
AIController::multiply_score(unsigned int score, unsigned int factor) {
  return score * factor / AIController::score_scale;
}

unsigned int
AIController::weighted_sum(AIPoi* const areas[4], int AIPoi::* field) {
  return ((areas[3]->*field * 2 + areas[2]->*field) * 2 + areas[1]->*field) *
             2 +
         areas[0]->*field;
}

unsigned int
AIController::weighted_buildings(AIPoi* const areas[4], Building::Type type) {
  int index = type - 1;
  return ((areas[3]->buildings[index] * 2 + areas[2]->buildings[index]) * 2 +
          areas[1]->buildings[index]) *
             2 +
         areas[0]->buildings[index];
}

unsigned int
AIController::weighted_signs(AIPoi* const areas[4], int mineral) {
  return ((areas[3]->signs[mineral] * 2 + areas[2]->signs[mineral]) * 2 +
          areas[1]->signs[mineral]) *
             2 +
         areas[0]->signs[mineral];
}

static unsigned int
falling_factor(unsigned int value, unsigned int multiplier) {
  return AIController::max_score - value * multiplier;
}

static unsigned int
rising_factor(unsigned int value, unsigned int multiplier, unsigned int base) {
  return value * multiplier + base;
}

/* ---- Attack target evaluators ---- */

unsigned int
AIController::attack_score_base() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = AIController::max_score;
  unsigned int count;

  /* Military buildings (fortress + castle, tower, hut). */
  count = (((a2->buildings[Building::TypeFortress - 1] +
             a2->buildings[Building::TypeCastle - 1]) *
                2 +
            a2->buildings[Building::TypeTower - 1]) *
               2 +
           a2->buildings[Building::TypeHut - 1]);
  score = multiply_score(score, falling_factor(clamp_count(count, 200), 256));
  count = (((a1->buildings[Building::TypeFortress - 1] +
             a1->buildings[Building::TypeCastle - 1]) *
                2 +
            a1->buildings[Building::TypeTower - 1]) *
               2 +
           a1->buildings[Building::TypeHut - 1]);
  score = multiply_score(score, falling_factor(clamp_count(count, 350), 128));
  count = (((a0->buildings[Building::TypeFortress - 1] +
             a0->buildings[Building::TypeCastle - 1]) *
                2 +
            a0->buildings[Building::TypeTower - 1]) *
               2 +
           a0->buildings[Building::TypeHut - 1]);
  score = multiply_score(score, falling_factor(clamp_count(count, 600), 64));
  /* Stocks. */
  count = weighted_buildings(ap, Building::TypeStock);
  score =
      multiply_score(score, rising_factor(clamp_count(count, 140), 128, 47615));
  /* Land of the target's owner. */
  score = multiply_score(
      score, rising_factor(clamp_count(a0->own_land, 900), 64, 7935));
  return score;
}

unsigned int
AIController::rate_attack_steel_weapons() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = attack_score_base();
  unsigned int count = weighted_buildings(ap, Building::TypeCoalMine) +
                       weighted_buildings(ap, Building::TypeIronMine) +
                       weighted_buildings(ap, Building::TypeSteelSmelter) +
                       weighted_buildings(ap, Building::TypeWeaponSmith);
  score =
      multiply_score(score, rising_factor(clamp_count(count, 200), 256, 14335));
  return score;
}

unsigned int
AIController::rate_attack_tools() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = attack_score_base();
  unsigned int count = weighted_buildings(ap, Building::TypeCoalMine) +
                       weighted_buildings(ap, Building::TypeIronMine) +
                       weighted_buildings(ap, Building::TypeSteelSmelter) +
                       weighted_buildings(ap, Building::TypeToolMaker) +
                       weighted_buildings(ap, Building::TypeLumberjack) +
                       weighted_buildings(ap, Building::TypeForester) +
                       weighted_buildings(ap, Building::TypeSawmill);
  score =
      multiply_score(score, rising_factor(clamp_count(count, 400), 128, 14335));
  return score;
}

unsigned int
AIController::rate_attack_gold() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = attack_score_base();
  unsigned int count = weighted_buildings(ap, Building::TypeCoalMine) +
                       weighted_buildings(ap, Building::TypeGoldMine) +
                       weighted_buildings(ap, Building::TypeGoldSmelter);
  score =
      multiply_score(score, rising_factor(clamp_count(count, 200), 256, 14335));
  return score;
}

unsigned int
AIController::rate_attack_food() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = attack_score_base();
  unsigned int count = weighted_buildings(ap, Building::TypeFisher) +
                       weighted_buildings(ap, Building::TypeFarm) +
                       weighted_buildings(ap, Building::TypeButcher) +
                       weighted_buildings(ap, Building::TypePigFarm) +
                       weighted_buildings(ap, Building::TypeMill) +
                       weighted_buildings(ap, Building::TypeBaker);
  score =
      multiply_score(score, rising_factor(clamp_count(count, 400), 128, 14335));
  return score;
}

unsigned int
AIController::rate_attack_wood_stone() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = attack_score_base();
  unsigned int count = weighted_buildings(ap, Building::TypeLumberjack) +
                       weighted_buildings(ap, Building::TypeStonecutter) +
                       weighted_buildings(ap, Building::TypeForester) +
                       weighted_buildings(ap, Building::TypeStoneMine);
  score =
      multiply_score(score, rising_factor(clamp_count(count, 200), 256, 14335));
  return score;
}

unsigned int
AIController::rate_attack_gold_deposit() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = attack_score_base();
  unsigned int count =
      weighted_signs(ap, 0) + weighted_buildings(ap, Building::TypeGoldMine);
  score =
      multiply_score(score, rising_factor(clamp_count(count, 125), 512, 1535));
  return score;
}

unsigned int
AIController::rate_attack_iron_deposit() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = attack_score_base();
  unsigned int count =
      weighted_signs(ap, 1) + weighted_buildings(ap, Building::TypeIronMine);
  score =
      multiply_score(score, rising_factor(clamp_count(count, 250), 256, 1535));
  return score;
}

unsigned int
AIController::rate_attack_coal_deposit() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = attack_score_base();
  unsigned int count =
      weighted_signs(ap, 2) + weighted_buildings(ap, Building::TypeCoalMine);
  score =
      multiply_score(score, rising_factor(clamp_count(count, 500), 128, 1535));
  return score;
}

unsigned int
AIController::rate_attack_stone_deposit() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = attack_score_base();
  unsigned int count = weighted_signs(ap, 3) +
                       weighted_buildings(ap, Building::TypeStoneMine) +
                       a2->stones;
  score =
      multiply_score(score, rising_factor(clamp_count(count, 250), 256, 1535));
  return score;
}

/* ---- Location store ---- */

void
AIController::store_location(int category, unsigned int value) {
  AILocation* loc = locations[category];
  int col = cursor_col;
  int row = cursor_row;
  AILocation* min_loc = nullptr;
  unsigned int min = AIController::max_score;

  for (int i = 0; i < AIController::locations_per_category; i++) {
    unsigned int v = static_cast<unsigned int>(loc[i].value);
    if (!(min < v)) {
      min = v;
      min_loc = &loc[i];
    }
    if (loc[i].col == col && loc[i].row == row) {
      loc[i].value = value;
      return;
    }
  }

  if (value >= (static_cast<unsigned int>(min_loc->value))) {
    min_loc->value = value;
    min_loc->col = col;
    min_loc->row = row;
  }
}

/* ---- Common site factors ---- */

/* Military buildings near: ((((3.fortress * 2 + 3.tower + 2.fortress) * 2
   + 3.hut + 2.tower) * 2 + 2.hut. */
unsigned int
AIController::military_near(AIPoi* a2, AIPoi* a3) {
  unsigned int count = a3->buildings[Building::TypeFortress - 1];
  count = count + count + a3->buildings[Building::TypeTower - 1] +
          a2->buildings[Building::TypeFortress - 1];
  count = count + count + a3->buildings[Building::TypeHut - 1] +
          a2->buildings[Building::TypeTower - 1];
  count = count + count + a2->buildings[Building::TypeHut - 1];
  return count;
}

/* Economic buildings in poi a1 (tower/fortress rating). */
unsigned int
AIController::economy_near(AIPoi* a1) {
  unsigned int count = a1->buildings[Building::TypeStock - 1];
  count = count + count + a1->buildings[Building::TypeCastle - 1] +
          a1->buildings[Building::TypeWeaponSmith - 1] +
          a1->buildings[Building::TypeToolMaker - 1] +
          a1->buildings[Building::TypeCoalMine - 1] +
          a1->buildings[Building::TypeIronMine - 1] +
          a1->buildings[Building::TypeGoldMine - 1];
  count = count + count + a1->buildings[Building::TypeFarm - 1] +
          a1->buildings[Building::TypeButcher - 1] +
          a1->buildings[Building::TypePigFarm - 1] +
          a1->buildings[Building::TypeBaker - 1] +
          a1->buildings[Building::TypeSawmill - 1] +
          a1->buildings[Building::TypeSteelSmelter - 1] +
          a1->buildings[Building::TypeGoldSmelter - 1] +
          a1->buildings[Building::TypeStoneMine - 1];
  count = count + count + a1->buildings[Building::TypeFisher - 1] +
          a1->buildings[Building::TypeLumberjack - 1] +
          a1->buildings[Building::TypeBoatbuilder - 1] +
          a1->buildings[Building::TypeStonecutter - 1] +
          a1->buildings[Building::TypeForester - 1] +
          a1->buildings[Building::TypeMill - 1];
  return count;
}

unsigned int
AIController::site_score_base_b(unsigned int score) {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int count;

  count = (a3->enemy_land + a2->enemy_land) * 4 + a2->free_land;
  score = multiply_score(score, falling_factor(clamp_count(count, 4000), 16));
  count = a0->enemy_land * 4 + a0->free_land;
  score = multiply_score(score, falling_factor(clamp_count(count, 20000), 2));
  score = multiply_score(
      score,
      rising_factor(clamp_count(military_near(a2, a3), 110), 256, 37375));
  score = multiply_score(
      score, falling_factor(
                 clamp_count(a3->buildings[Building::TypeFarm - 1], 16), 4096));
  score = multiply_score(
      score,
      falling_factor(clamp_count(a2->buildings[Building::TypeForester - 1], 32),
                     2048));
  count = a1->buildings[Building::TypeStock - 1] +
          a1->buildings[Building::TypeCastle - 1];
  score =
      multiply_score(score, rising_factor(clamp_count(count, 20), 1024, 45055));
  return score;
}

unsigned int
AIController::site_score_base_a(unsigned int score) {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int count;

  score = multiply_score(score,
                         falling_factor(clamp_count(a1->free_land, 2048), 16));
  score = multiply_score(score,
                         falling_factor(clamp_count(a2->enemy_land, 900), 64));
  score = multiply_score(score,
                         falling_factor(clamp_count(a1->enemy_land, 1024), 32));
  count = a3->buildings[Building::TypeFarm - 1] * 8 +
          a2->buildings[Building::TypeFarm - 1];
  score = multiply_score(score, falling_factor(clamp_count(count, 128), 512));
  score = multiply_score(
      score,
      falling_factor(clamp_count(a2->buildings[Building::TypeForester - 1], 32),
                     2048));
  return score;
}

unsigned int
AIController::site_score_base_mine(unsigned int score) {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int count;

  score = multiply_score(score,
                         falling_factor(clamp_count(a1->free_land, 4096), 4));

  score = multiply_score(score,
                         falling_factor(clamp_count(a1->enemy_land, 8191), 8));
  count = a1->buildings[Building::TypeStock - 1] +
          a1->buildings[Building::TypeCastle - 1];
  score =
      multiply_score(score, rising_factor(clamp_count(count, 20), 1024, 45055));
  return score;
}

unsigned int
AIController::rate_site_flag() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int count = (a0->free_land + a0->enemy_land);
  if (count != 0) return 0;

  if (a0->shore == AIPoi::ShoreBlocked) return 0;
  count = a0->roads;
  if (a0->shore != AIPoi::ShoreOpen) return count == 0 ? 40000 : 0;
  if (count == 1) return 40000;
  if (count != 0) return 0;
  if (a0->water < 12) return 0;

  if ((idle_serfs[Serf::TypeSailor]) == 0 &&
      (resources[Resource::TypeBoat]) == 0) {
    return 0;
  }
  return 35000;
}

unsigned int
AIController::rate_site_fisher() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = site_score_base_a(AIController::max_score);
  unsigned int count = a3->water;
  if (count < 80) return 0;
  count -= 80;
  score = multiply_score(score, rising_factor(clamp_count(count, 256), 256, 0));
  score = multiply_score(score,
                         rising_factor(clamp_count(a2->water, 512), 64, 32767));
  score = multiply_score(
      score, rising_factor(clamp_count(a1->water, 1024), 16, 49151));
  score = multiply_score(
      score,
      falling_factor(clamp_count(a2->buildings[Building::TypeFisher - 1], 16),
                     4096));
  return score;
}

unsigned int
AIController::rate_site_lumberjack() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = site_score_base_a(AIController::max_score);
  unsigned int count;

  count = a1->buildings[Building::TypeStock - 1] +
          a1->buildings[Building::TypeCastle - 1];
  score =
      multiply_score(score, rising_factor(clamp_count(count, 20), 256, 60415));
  count = (a3->buildings[Building::TypeForester - 1] * 8 +
           a2->buildings[Building::TypeForester - 1]) *
              2 +
          a1->buildings[Building::TypeForester - 1];
  score =
      multiply_score(score, rising_factor(clamp_count(count, 256), 64, 49151));
  count = (a3->buildings[Building::TypeLumberjack - 1] * 8 +
           a2->buildings[Building::TypeLumberjack - 1]) *
              2 +
          a1->buildings[Building::TypeLumberjack - 1];
  score = multiply_score(score, falling_factor(clamp_count(count, 256), 64));
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypeSawmill - 1], 20),
                    1024, 45055));
  score =
      multiply_score(score, falling_factor(clamp_count(a2->roads, 2000), 32));
  score =
      multiply_score(score, rising_factor(clamp_count(a2->trees, 2048), 32, 0));
  return score;
}

unsigned int
AIController::rate_site_boatbuilder() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = site_score_base_a(AIController::max_score);
  unsigned int count = a1->buildings[Building::TypeStock - 1] +
                       a1->buildings[Building::TypeCastle - 1];
  score =
      multiply_score(score, rising_factor(clamp_count(count, 20), 2048, 24575));
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypeSawmill - 1], 20),
                    2048, 24575));
  return score;
}

unsigned int
AIController::rate_site_stonecutter() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = site_score_base_a(AIController::max_score);
  unsigned int count = a1->buildings[Building::TypeStock - 1] +
                       a1->buildings[Building::TypeCastle - 1];
  score =
      multiply_score(score, rising_factor(clamp_count(count, 20), 256, 60415));
  score = multiply_score(score,
                         rising_factor(clamp_count(a2->stones, 256), 256, 0));
  if (a3->buildings[Building::TypeStonecutter - 1] != 0) score = 0;
  score = multiply_score(
      score,
      falling_factor(
          clamp_count(a2->buildings[Building::TypeStonecutter - 1], 32), 4096));
  return score;
}

unsigned int
AIController::rate_site_mine(int mineral, Building::Type type) {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = site_score_base_mine(AIController::max_score);
  score = multiply_score(
      score, rising_factor(clamp_count(a3->signs[mineral], 16), 4096, 0));
  score = multiply_score(
      score, falling_factor(clamp_count(a2->buildings[type - 1], 31), 2048));
  return score;
}

unsigned int
AIController::rate_site_stonemine() {
  return rate_site_mine(3, Building::TypeStoneMine);
}

unsigned int
AIController::rate_site_coalmine() {
  return rate_site_mine(2, Building::TypeCoalMine);
}

unsigned int
AIController::rate_site_ironmine() {
  return rate_site_mine(1, Building::TypeIronMine);
}

unsigned int
AIController::rate_site_goldmine() {
  return rate_site_mine(0, Building::TypeGoldMine);
}

unsigned int
AIController::rate_site_forester() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = site_score_base_b(AIController::max_score);
  unsigned int count;

  count = a2->buildings[Building::TypeForester - 1] * 16 +
          a1->buildings[Building::TypeForester - 1];
  score = multiply_score(score, falling_factor(clamp_count(count, 256), 256));
  count = (a3->buildings[Building::TypeLumberjack - 1] * 8 +
           a2->buildings[Building::TypeLumberjack - 1]) *
              2 +
          a1->buildings[Building::TypeLumberjack - 1];
  score =
      multiply_score(score, rising_factor(clamp_count(count, 256), 128, 32767));
  score = multiply_score(
      score, rising_factor(
                 clamp_count(a3->buildings[Building::TypeLumberjack - 1], 15),
                 4096, 4095));
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypeSawmill - 1], 20),
                    512, 55295));
  score =
      multiply_score(score, falling_factor(clamp_count(a2->roads, 1024), 64));
  score =
      multiply_score(score, falling_factor(clamp_count(a2->trees, 2048), 8));
  return score;
}

unsigned int
AIController::rate_site_stock() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = site_score_base_b(AIController::max_score);
  unsigned int count;

  count = a2->buildings[Building::TypeStock - 1] * 2 +
          a1->buildings[Building::TypeStock - 1] +
          a1->buildings[Building::TypeCastle - 1];
  score = multiply_score(score, falling_factor(clamp_count(count, 30), 2048));
  count = (a2->enemy_land * 2 + a2->free_land);
  if (count != 0) score = 0;
  count = a1->enemy_land * 2 + a1->free_land;
  score = multiply_score(score, falling_factor(clamp_count(count, 511), 128));
  count = a0->enemy_land * 2 + a0->free_land;
  score = multiply_score(score, falling_factor(clamp_count(count, 4096), 16));
  return score;
}

unsigned int
AIController::rate_site_hut() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = AIController::max_score;
  unsigned int count;

  count = a3->free_land + a3->enemy_land;
  score =
      multiply_score(score, rising_factor(clamp_count(count, 127), 512, 511));
  count = a2->free_land + a2->enemy_land;
  score =
      multiply_score(score, rising_factor(clamp_count(count, 500), 128, 1535));
  score = multiply_score(
      score, rising_factor(clamp_count(a3->free_land, 100), 256, 39935));
  score = multiply_score(
      score, rising_factor(clamp_count(a2->free_land, 500), 64, 33535));
  if (a3->buildings[Building::TypeHut - 1] != 0) score = 0;
  score = multiply_score(
      score, falling_factor(
                 clamp_count(a2->buildings[Building::TypeHut - 1], 80), 256));
  return score;
}

unsigned int
AIController::rate_site_farm() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = site_score_base_b(AIController::max_score);
  unsigned int count;

  score =
      multiply_score(score, falling_factor(clamp_count(a3->roads, 500), 128));
  score = multiply_score(
      score, rising_factor(clamp_count(a3->meadow, 500), 128, 1535));
  score = multiply_score(
      score, falling_factor(
                 clamp_count(a2->buildings[Building::TypeFarm - 1], 30), 2048));
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypeMill - 1], 40), 512,
                    45055));
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypePigFarm - 1], 40),
                    256, 55295));
  count = a1->buildings[Building::TypeButcher - 1] +
          a1->buildings[Building::TypeBaker - 1];
  score =
      multiply_score(score, rising_factor(clamp_count(count, 40), 64, 62975));
  return score;
}

unsigned int
AIController::rate_site_butcher() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = site_score_base_b(AIController::max_score);
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypePigFarm - 1], 20),
                    2048, 24575));
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypeFarm - 1], 20), 512,
                    55295));
  score = multiply_score(
      score,
      falling_factor(clamp_count(a1->buildings[Building::TypeButcher - 1], 20),
                     2048));
  return score;
}

unsigned int
AIController::rate_site_pigfarm() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = site_score_base_b(AIController::max_score);
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypeFarm - 1], 20),
                    2048, 24575));
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypeButcher - 1], 20),
                    1024, 45055));
  return score;
}

unsigned int
AIController::rate_site_mill() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = site_score_base_a(AIController::max_score);
  unsigned int count = a1->buildings[Building::TypeStock - 1] +
                       a1->buildings[Building::TypeCastle - 1];
  score =
      multiply_score(score, rising_factor(clamp_count(count, 30), 1024, 34815));
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypeFarm - 1], 20),
                    2048, 24575));
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypeBaker - 1], 20),
                    1024, 45055));
  score = multiply_score(
      score, falling_factor(
                 clamp_count(a1->buildings[Building::TypeMill - 1], 20), 2048));
  return score;
}

unsigned int
AIController::rate_site_baker() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = site_score_base_b(AIController::max_score);
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypeMill - 1], 20),
                    2048, 24575));
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypeFarm - 1], 20), 512,
                    55295));
  score = multiply_score(
      score,
      falling_factor(clamp_count(a1->buildings[Building::TypeBaker - 1], 20),
                     2048));
  return score;
}

unsigned int
AIController::rate_site_sawmill() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = site_score_base_b(AIController::max_score);
  score = multiply_score(
      score, rising_factor(
                 clamp_count(a1->buildings[Building::TypeLumberjack - 1], 20),
                 1024, 45055));
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypeForester - 1], 20),
                    512, 55295));
  score = multiply_score(
      score,
      falling_factor(clamp_count(a1->buildings[Building::TypeSawmill - 1], 20),
                     2048));
  return score;
}

unsigned int
AIController::rate_site_steelsmelter() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = site_score_base_b(AIController::max_score);
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypeIronMine - 1], 26),
                    2048, 12287));
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypeCoalMine - 1], 26),
                    2048, 12287));
  score = multiply_score(
      score, falling_factor(
                 clamp_count(a2->buildings[Building::TypeSteelSmelter - 1], 20),
                 2048));
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypeToolMaker - 1], 20),
                    1024, 45055));
  score = multiply_score(
      score, rising_factor(
                 clamp_count(a1->buildings[Building::TypeWeaponSmith - 1], 20),
                 1024, 45055));
  return score;
}

unsigned int
AIController::rate_site_toolmaker() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = site_score_base_b(AIController::max_score);
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypeSawmill - 1], 18),
                    2048, 28671));
  score = multiply_score(
      score, rising_factor(
                 clamp_count(a1->buildings[Building::TypeSteelSmelter - 1], 18),
                 2048, 28671));
  score = multiply_score(
      score,
      falling_factor(
          clamp_count(a2->buildings[Building::TypeToolMaker - 1], 20), 2048));
  return score;
}

unsigned int
AIController::rate_site_weaponsmith() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = site_score_base_b(AIController::max_score);
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypeCoalMine - 1], 26),
                    2048, 12287));
  score = multiply_score(
      score, rising_factor(
                 clamp_count(a1->buildings[Building::TypeSteelSmelter - 1], 22),
                 2048, 20479));
  score = multiply_score(
      score,
      falling_factor(
          clamp_count(a2->buildings[Building::TypeWeaponSmith - 1], 20), 2048));
  return score;
}

unsigned int
AIController::rate_site_tower() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = AIController::max_score;
  unsigned int count;

  count = a2->enemy_land * 4 + a2->free_land;
  score = multiply_score(score, falling_factor(clamp_count(count, 950), 64));
  count = a0->enemy_land * 4 + a0->free_land;
  score = multiply_score(score, falling_factor(clamp_count(count, 4000), 8));
  score = multiply_score(
      score, rising_factor(clamp_count(military_near(a2, a3), 110), 512, 9215));
  score = multiply_score(
      score, rising_factor(clamp_count(economy_near(a1), 512), 128, 0));
  return score;
}

unsigned int
AIController::rate_site_fortress() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = AIController::max_score;
  unsigned int count;

  count = a2->enemy_land * 4 + a2->free_land;
  score = multiply_score(score, falling_factor(clamp_count(count, 500), 128));
  count = a0->enemy_land * 4 + a0->free_land;
  score = multiply_score(score, falling_factor(clamp_count(count, 3000), 16));
  score = multiply_score(
      score,
      rising_factor(clamp_count(military_near(a2, a3), 50), 1024, 14335));
  score = multiply_score(
      score, rising_factor(clamp_count(economy_near(a1), 512), 128, 0));
  return score;
}

unsigned int
AIController::rate_site_goldsmelter() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = site_score_base_b(AIController::max_score);
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypeGoldMine - 1], 26),
                    2048, 12287));
  score = multiply_score(
      score,
      rising_factor(clamp_count(a1->buildings[Building::TypeCoalMine - 1], 26),
                    2048, 12287));
  score = multiply_score(
      score,
      falling_factor(
          clamp_count(a2->buildings[Building::TypeGoldSmelter - 1], 20), 2048));
  return score;
}

unsigned int
AIController::rate_site_geologist() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = site_score_base_mine(AIController::max_score);
  unsigned int count;

  count = a3->buildings[Building::TypeStoneMine - 1] +
          a3->buildings[Building::TypeCoalMine - 1] +
          a3->buildings[Building::TypeIronMine - 1] +
          a3->buildings[Building::TypeGoldMine - 1];
  score = multiply_score(score, falling_factor(clamp_count(count, 64), 512));
  count = a3->signs[0] + a3->signs[1] + a3->signs[2] + a3->signs[3] +
          a3->empty_signs;
  count = count + count + a2->signs[0] + a2->signs[1] + a2->signs[2] +
          a2->signs[3] + a2->empty_signs;
  score = multiply_score(score, falling_factor(clamp_count(count, 255), 256));
  return score;
}

unsigned int
AIController::rate_castle() {
  AIPoi* a0 = &poi[0];
  AIPoi* a1 = &poi[1];
  AIPoi* a2 = &poi[2];
  AIPoi* a3 = &poi[3];
  AIPoi* const ap[4] = {a0, a1, a2, a3};
  (void)ap;
  unsigned int score = AIController::max_score;
  unsigned int count;

  score = multiply_score(score,
                         falling_factor(clamp_count(a0->enemy_land, 950), 64));
  score = multiply_score(score,
                         falling_factor(clamp_count(a2->enemy_land, 252), 256));
  count = a0->grass + a0->mountain;
  score =
      multiply_score(score, rising_factor(clamp_count(count, 7000), 4, 37535));
  score = multiply_score(
      score, rising_factor(clamp_count(a0->water, 160), 128, 45055));
  score =
      multiply_score(score, rising_factor(clamp_count(a1->trees, 2048), 32, 0));
  score = multiply_score(
      score, rising_factor(clamp_count(a0->trees, 2048), 16, 32767));
  score = multiply_score(score,
                         rising_factor(clamp_count(a2->meadow, 2048), 32, 0));
  score = multiply_score(
      score, rising_factor(clamp_count(a0->meadow, 6000), 4, 41535));
  count = (a1->deposits[3] >> 1) + a1->stones;
  score =
      multiply_score(score, rising_factor(clamp_count(count, 255), 256, 255));
  count = (a0->deposits[3] >> 1) + a0->stones;
  score =
      multiply_score(score, rising_factor(clamp_count(count, 1024), 16, 49151));
  score = multiply_score(score,
                         rising_factor(clamp_count(a1->stones, 64), 1024, 0));
  score = multiply_score(
      score, rising_factor(clamp_count(a0->deposits[0], 250), 256, 1535));
  score = multiply_score(
      score, rising_factor(clamp_count(a0->deposits[1], 250), 256, 1535));
  score = multiply_score(
      score, rising_factor(clamp_count(a0->deposits[2], 500), 128, 1535));
  score = multiply_score(
      score, rising_factor(clamp_count(a0->deposits[3], 100), 128, 52735));

  unsigned int supplies = player.get_initial_supplies();
  if (supplies < 15) {
    if (supplies >= 8) {
      score = multiply_score(
          score, rising_factor(clamp_count(a1->deposits[1], 127), 256, 33023));
      score = multiply_score(
          score, rising_factor(clamp_count(a1->deposits[2], 255), 128, 32895));
    } else {
      score = multiply_score(
          score, rising_factor(clamp_count(a2->deposits[1], 63), 512, 33279));
      score = multiply_score(
          score, rising_factor(clamp_count(a2->deposits[2], 127), 256, 33023));
      count = a2->water * 4 + a1->water;
      score = multiply_score(score,
                             rising_factor(clamp_count(count, 255), 256, 255));
    }
  }
  return score;
}

int
AIController::rate_site_castle() {
  return static_cast<int>(rate_castle());
}

/* ---- Dispatch ---- */

/* Evaluators by location category (the index of ai.locations[] and
   of the bits of rate_building_site's mask). */
const AIController::RateFn AIController::rate_by_category[category_count] = {
    &AIController::rate_site_flag, /* 0 flag */
    &AIController::rate_site_fisher,
    &AIController::rate_site_lumberjack,
    &AIController::rate_site_boatbuilder,
    &AIController::rate_site_stonecutter,
    &AIController::rate_site_stonemine, /* 5 */
    &AIController::rate_site_coalmine,
    &AIController::rate_site_ironmine,
    &AIController::rate_site_goldmine,
    &AIController::rate_site_forester,
    &AIController::rate_site_stock, /* 10 */
    &AIController::rate_site_hut,
    &AIController::rate_site_farm,
    &AIController::rate_site_butcher,
    &AIController::rate_site_pigfarm,
    &AIController::rate_site_mill, /* 15 */
    &AIController::rate_site_baker,
    &AIController::rate_site_sawmill,
    &AIController::rate_site_steelsmelter,
    &AIController::rate_site_toolmaker,
    &AIController::rate_site_weaponsmith, /* 20 */
    &AIController::rate_site_tower,
    &AIController::rate_site_fortress,
    &AIController::rate_site_goldsmelter,
    &AIController::rate_castle,
    &AIController::rate_site_geologist, /* 25 */
    &AIController::rate_attack_steel_weapons,
    &AIController::rate_attack_tools,
    &AIController::rate_attack_gold,
    &AIController::rate_attack_food,
    &AIController::rate_attack_wood_stone, /* 30 */
    &AIController::rate_attack_gold_deposit,
    &AIController::rate_attack_iron_deposit,
    &AIController::rate_attack_coal_deposit,
    &AIController::rate_attack_stone_deposit /* 34 */
};

int
AIController::rate_site_dispatch() {
  int type = build_building_type;

  if (type < 0 || type >= category_count) {
    return 0;
  }
  return static_cast<int>((this->*rate_by_category[type])());
}

/* ---- Rating of the cursor site ---- */

void
AIController::rate_attack_target() {
  for (int cat = 26; cat <= 34; cat++) {
    unsigned int score = (this->*rate_by_category[cat])();
    if (score) store_location(cat, score);
  }
}

void
AIController::rate_building_site(
    const std::set<AIController::SiteCategory>& categories) {
  for (AIController::SiteCategory cat : categories) {
    unsigned int score = (this->*rate_by_category[cat])();

    if (score != 0) store_location(cat, score);
  }
}

/* ---- Area statistics ---- */

enum class AreaObject {
  Empty,
  Other,
  Building,
  Trees,
  Stones,
  GoldSign,
  IronSign,
  CoalSign,
  StoneSign,
  EmptySign
};

static const AreaObject area_object[128] = {
    AreaObject::Empty,     AreaObject::Other,     AreaObject::Building,
    AreaObject::Building,  AreaObject::Building,  AreaObject::Empty,
    AreaObject::Empty,     AreaObject::Empty,     AreaObject::Trees,
    AreaObject::Trees,     AreaObject::Trees,     AreaObject::Trees,
    AreaObject::Trees,     AreaObject::Trees,     AreaObject::Trees,
    AreaObject::Trees,     AreaObject::Trees,     AreaObject::Trees,
    AreaObject::Trees,     AreaObject::Trees,     AreaObject::Trees,
    AreaObject::Trees,     AreaObject::Trees,     AreaObject::Trees,
    AreaObject::Other,     AreaObject::Other,     AreaObject::Other,
    AreaObject::Other,     AreaObject::Other,     AreaObject::Other,
    AreaObject::Other,     AreaObject::Other,     AreaObject::Empty,
    AreaObject::Empty,     AreaObject::Empty,     AreaObject::Empty,
    AreaObject::Empty,     AreaObject::Empty,     AreaObject::Empty,
    AreaObject::Empty,     AreaObject::Empty,     AreaObject::Empty,
    AreaObject::Empty,     AreaObject::Empty,     AreaObject::Empty,
    AreaObject::Empty,     AreaObject::Empty,     AreaObject::Empty,
    AreaObject::Empty,     AreaObject::Empty,     AreaObject::Empty,
    AreaObject::Empty,     AreaObject::Empty,     AreaObject::Empty,
    AreaObject::Empty,     AreaObject::Empty,     AreaObject::Empty,
    AreaObject::Empty,     AreaObject::Empty,     AreaObject::Empty,
    AreaObject::Empty,     AreaObject::Empty,     AreaObject::Empty,
    AreaObject::Empty,     AreaObject::Empty,     AreaObject::Empty,
    AreaObject::Empty,     AreaObject::Empty,     AreaObject::Empty,
    AreaObject::Empty,     AreaObject::Empty,     AreaObject::Empty,
    AreaObject::Stones,    AreaObject::Stones,    AreaObject::Stones,
    AreaObject::Stones,    AreaObject::Stones,    AreaObject::Stones,
    AreaObject::Stones,    AreaObject::Stones,    AreaObject::Other,
    AreaObject::Other,     AreaObject::Empty,     AreaObject::Empty,
    AreaObject::Empty,     AreaObject::Empty,     AreaObject::Empty,
    AreaObject::Empty,     AreaObject::Other,     AreaObject::Other,
    AreaObject::Other,     AreaObject::Other,     AreaObject::Other,
    AreaObject::Other,     AreaObject::Other,     AreaObject::Other,
    AreaObject::Other,     AreaObject::Empty,     AreaObject::Other,
    AreaObject::Other,     AreaObject::Other,     AreaObject::Other,
    AreaObject::Empty,     AreaObject::Other,     AreaObject::Other,
    AreaObject::Other,     AreaObject::Other,     AreaObject::Other,
    AreaObject::Other,     AreaObject::Other,     AreaObject::Other,
    AreaObject::Empty,     AreaObject::GoldSign,  AreaObject::GoldSign,
    AreaObject::IronSign,  AreaObject::IronSign,  AreaObject::CoalSign,
    AreaObject::CoalSign,  AreaObject::StoneSign, AreaObject::StoneSign,
    AreaObject::EmptySign, AreaObject::Other,     AreaObject::Other,
    AreaObject::Other,     AreaObject::Other,     AreaObject::Other,
    AreaObject::Other,     AreaObject::Building,
};

void
AIController::count_object(Ring* ring, MapPos pos, bool done_only) {
  AIPoi* area = ring->poi;
  int weight = ring->weight;
  switch (area_object[map->get_obj(pos)]) {
    case AreaObject::Empty:
      break;
    case AreaObject::Building:
      ring_count_building(ring, pos, done_only);
      break;
    case AreaObject::Trees:
      area->trees += weight;
      break;
    case AreaObject::Stones:
      area->stones += weight;
      break;
    case AreaObject::Other:
      area->other_objects += weight;
      break;
    case AreaObject::GoldSign:
      area->signs[0] += weight;
      break;
    case AreaObject::IronSign:
      area->signs[1] += weight;
      break;
    case AreaObject::CoalSign:
      area->signs[2] += weight;
      break;
    case AreaObject::StoneSign:
      area->signs[3] += weight;
      break;
    case AreaObject::EmptySign:
      area->empty_signs += weight;
      break;
  }
}

int
AIController::water_vertex(MapPos pos) {
  return map->type_up(pos) <= Map::TerrainWater3 ||
         map->type_down(pos) <= Map::TerrainWater3;
}

/* Ownership part shared by all ring counters. */
void
AIController::ring_count_owner(Ring* r, MapPos pos) {
  if (!map->has_owner(pos)) {
    r->poi->free_land += r->weight;
  } else if (static_cast<int>(map->get_owner(pos)) == r->owner) {
    r->poi->own_land += r->weight;
  } else {
    r->poi->enemy_land += r->weight;
  }
}

/* Count a building at pos by its type; done_only skips unfinished. */
void
AIController::ring_count_building(Ring* r, MapPos pos, int done_only) {
  if (map->get_obj(pos) < Map::ObjectSmallBuilding ||
      map->get_obj(pos) > Map::ObjectCastle) {
    return;
  }
  Building* building = game->get_building(map->get_obj_index(pos));
  if (done_only && !building->is_done()) return;
  r->poi->buildings[building->get_type() - 1] += r->weight;
}

void
AIController::ring_tile_deposits(Ring* r, MapPos pos) {
  ring_count_owner(r, pos);

  if (water_vertex(pos)) {
    r->poi->water += r->weight;
  } else {
    AreaObject kind = area_object[map->get_obj(pos)];
    int deposits = 1;
    if (kind == AreaObject::Empty) {
      if (map->type_up(pos) == Map::TerrainGrass1 &&
          map->type_down(pos) == Map::TerrainGrass1) {
        r->poi->meadow += r->weight;
      }
    } else if (kind == AreaObject::Building) {
      deposits = 0;
    } else {
      count_object(r, pos, false);
    }

    if (map->get_obj(pos) == Map::ObjectFlag) deposits = 0;

    if (deposits) {
      int res = map->get_res_type(pos);

      if (res >= 1 && res <= 4) {
        r->poi->deposits[res - 1] += r->weight;
      }
    }
  }

  int down = map->type_down(pos);
  if (down >= 4 && down < 8) {
    r->poi->grass += r->weight;
  } else if (down >= 11 && down < 15) {
    r->poi->mountain += r->weight;
  }
}

void
AIController::ring_tile_full(Ring* r, MapPos pos) {
  ring_count_owner(r, pos);

  if (water_vertex(pos)) {
    r->poi->water += r->weight;
  } else {
    AreaObject kind = area_object[map->get_obj(pos)];
    if (kind == AreaObject::Empty) {
      if (map->type_up(pos) == Map::TerrainGrass1 &&
          map->type_down(pos) == Map::TerrainGrass1) {
        r->poi->meadow += r->weight;
      }
    } else if (kind == AreaObject::Building) {
      ring_count_building(r, pos, 0);
    } else {
      count_object(r, pos, false);
    }
  }

  if (map->paths(pos) != 0) r->poi->roads += r->weight;
}

void
AIController::ring_tile_no_grass(Ring* r, MapPos pos) {
  ring_count_owner(r, pos);

  if (water_vertex(pos)) {
    r->poi->water += r->weight;
  } else {
    AreaObject kind = area_object[map->get_obj(pos)];
    if (kind == AreaObject::Empty) {
      /* nothing */
    } else if (kind == AreaObject::Building) {
      ring_count_building(r, pos, 0);
    } else {
      count_object(r, pos, false);
    }
  }

  if (map->paths(pos) != 0) r->poi->roads += r->weight;
}

void
AIController::ring_tile_owner(Ring* r, MapPos pos) {
  ring_count_owner(r, pos);
}

void
AIController::ring_tile_objects(Ring* r, MapPos pos) {
  ring_count_owner(r, pos);

  if (water_vertex(pos)) {
    r->poi->water += r->weight;
  } else {
    AreaObject kind = area_object[map->get_obj(pos)];
    if (kind == AreaObject::Empty) {
      /* nothing */
    } else if (kind == AreaObject::Building) {
      ring_count_building(r, pos, 1);
    } else {
      count_object(r, pos, false);
    }
  }
}

void
AIController::ring_tile_shore(Ring* r, MapPos pos) {
  if (water_vertex(pos)) r->poi->water += r->weight;
  ring_count_owner(r, pos);
  if (map->paths(pos) != 0) r->poi->roads += r->weight;
}

void
AIController::poi_count_rings_generic(Ring* r, int rings, RingTileFn fn) {
  static const Direction sides[6] = {DirectionUp,        DirectionUpLeft,
                                     DirectionLeft,      DirectionDown,
                                     DirectionDownRight, DirectionRight};

  for (int i = 0; i < rings; i++) {
    r->pos = map->move_down_right(r->pos);
    for (int s = 0; s < 6; s++) {
      for (int j = 0; j <= r->side; j++) {
        r->pos = map->move(r->pos, sides[s]);
        (this->*fn)(r, r->pos);
      }
    }
    r->side += 1;
    r->weight = (r->weight - 1);
  }
}

void
AIController::poi_check_shore(Ring* r, int rings) {
  MapPos pos = r->pos;
  int down = map->type_down(pos);

  if (down < 8 || down >= 11) {
    MapPos p = map->move_up_left(pos);
    int shore;
    if (map->type_up(pos) <= Map::TerrainWater3) {
      if (map->type_up(p) > Map::TerrainWater3 ||
          map->type_down(p) > Map::TerrainWater3) {
        shore = 1;
      } else {
        p = map->move_right(p);
        shore = (map->type_up(p) > Map::TerrainWater3);
      }
    } else {
      if (map->type_up(p) <= Map::TerrainWater3 ||
          map->type_down(p) <= Map::TerrainWater3) {
        shore = 1;
      } else {
        p = map->move_right(p);
        shore = (map->type_up(p) <= Map::TerrainWater3);
      }
    }

    if (!shore) {
      r->poi->shore = AIPoi::ShoreBlocked;
      return;
    }
    r->poi->shore = AIPoi::ShoreOpen;
  }

  poi_count_rings_generic(r, rings, &AIController::ring_tile_shore);
}

void
AIController::poi_copy_to_slot(int slot) {
  poi[slot] = poi[0];
}

void
AIController::scan_points_of_interest() {
  Ring r;

  poi[0] = AIPoi{};

  r.pos = map->pos(cursor_col, cursor_row);
  r.side = 0;
  r.weight = 18;
  r.owner = player.get_index();
  r.poi = &poi[0];

  switch (panel_btn_type) {
    case AIController::BuildSmall:
      poi_count_rings_generic(&r, 3, &AIController::ring_tile_full);
      poi_copy_to_slot(3);
      poi_count_rings_generic(&r, 4, &AIController::ring_tile_full);
      poi_copy_to_slot(2);
      poi_count_rings_generic(&r, 5, &AIController::ring_tile_no_grass);
      poi_copy_to_slot(1);
      break;
    case AIController::BuildMine:
      poi_count_rings_generic(&r, 1, &AIController::ring_tile_no_grass);
      poi_copy_to_slot(3);
      poi_count_rings_generic(&r, 3, &AIController::ring_tile_no_grass);
      poi_copy_to_slot(2);
      poi_count_rings_generic(&r, 8, &AIController::ring_tile_no_grass);
      poi_copy_to_slot(1);
      break;
    case AIController::BuildLarge:
      poi_count_rings_generic(&r, 3, &AIController::ring_tile_full);
      poi_copy_to_slot(3);
      poi_count_rings_generic(&r, 4, &AIController::ring_tile_full);
      poi_copy_to_slot(2);
      poi_count_rings_generic(&r, 5, &AIController::ring_tile_no_grass);
      poi_copy_to_slot(1);
      poi_count_rings_generic(&r, 6, &AIController::ring_tile_owner);
      break;
    case AIController::BuildFlag:
      poi_check_shore(&r, 3);
      break;
    case AIController::BuildCastle:
      poi_count_rings_generic(&r, 3, &AIController::ring_tile_deposits);
      poi_copy_to_slot(3);
      poi_count_rings_generic(&r, 4, &AIController::ring_tile_deposits);
      poi_copy_to_slot(2);
      poi_count_rings_generic(&r, 5, &AIController::ring_tile_deposits);
      poi_copy_to_slot(1);
      poi_count_rings_generic(&r, 6, &AIController::ring_tile_deposits);
      break;
    default:
      /* Attack target: own = owner of the centre vertex. */
      r.owner = static_cast<int>(map->get_owner(r.pos));
      poi_count_rings_generic(&r, 2, &AIController::ring_tile_objects);
      poi_copy_to_slot(3);
      poi_count_rings_generic(&r, 2, &AIController::ring_tile_objects);
      poi_copy_to_slot(2);
      poi_count_rings_generic(&r, 2, &AIController::ring_tile_objects);
      poi_copy_to_slot(1);
      poi_count_rings_generic(&r, 3, &AIController::ring_tile_objects);
      break;
  }
}
