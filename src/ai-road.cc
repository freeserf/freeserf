/*
 * ai-road.cc - Computer player: road building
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
#include <limits>
#include <vector>

#include "src/ai-controller.h"
#include "src/ai-internal.h"
#include "src/log.h"
#include "src/misc.h"

/* Grid index offsets of the six directions (right, down right,
   down, left, up left, up). */
static const int grid_dir_offset[6] = {1, 20, 19, -1, -20, -19};

static const int cost_farm[7 * 7] = {
    7, 7, 7, 7, 0, 0, 0, 7, 8, 8, 8, 7, 0, 0, 7, 8, 9, 9, 8, 7, 0, 7, 8, 9, 9,
    9, 8, 7, 0, 7, 8, 9, 9, 8, 7, 0, 0, 7, 8, 8, 8, 7, 0, 0, 0, 7, 7, 7, 7};

static const int cost_forester[13 * 13] = {
    4, 4, 4, 4, 4, 4, 4, 0, 0, 0, 0, 0, 0, 4, 5, 5, 5, 5, 5, 5, 4, 0, 0, 0, 0,
    0, 4, 5, 6, 6, 6, 6, 6, 5, 4, 0, 0, 0, 0, 4, 5, 6, 7, 7, 7, 7, 6, 5, 4, 0,
    0, 0, 4, 5, 6, 7, 8, 8, 8, 7, 6, 5, 4, 0, 0, 4, 5, 6, 7, 8, 9, 9, 8, 7, 6,
    5, 4, 0, 4, 5, 6, 7, 8, 9, 9, 9, 8, 7, 6, 5, 4, 0, 4, 5, 6, 7, 8, 9, 9, 8,
    7, 6, 5, 4, 0, 0, 4, 5, 6, 7, 8, 8, 8, 7, 6, 5, 4, 0, 0, 0, 4, 5, 6, 7, 7,
    7, 7, 6, 5, 4, 0, 0, 0, 0, 4, 5, 6, 6, 6, 6, 6, 5, 4, 0, 0, 0, 0, 0, 4, 5,
    5, 5, 5, 5, 5, 4, 0, 0, 0, 0, 0, 0, 4, 4, 4, 4, 4, 4, 4};

static const int kFlagTargets = 16;
static const int kMaxWalkingCost = 63;
static const int kUnreachableCost = std::numeric_limits<int>::max();

void
AIController::cursor_at(MapPos pos) {
  cursor_col = map->pos_col(pos);
  cursor_row = map->pos_row(pos);
  determine_map_cursor_type();
}

int
AIController::water_marker(MapPos pos) {
  return map->type_up(pos) <= Map::TerrainWater3 ||
         map->type_down(pos) <= Map::TerrainWater3;
}

int
AIController::tile_blocked(MapPos pos) {
  return ai_map_blocked(game, pos);
}

int
AIController::owned_by(MapPos pos) {
  return map->has_owner(pos) &&
         static_cast<int>(map->get_owner(pos)) == player.get_index();
}

void
AIController::road_tile_cost(int index, MapPos pos, int ring, int* found) {
  RoadCell* grid = road_grid;

  /* Only cells next to an already passable cell. */
  if (!grid[index - 1].passable && !grid[index - 19].passable &&
      !grid[index - 20].passable && !grid[index + 1].passable &&
      !grid[index + 19].passable && !grid[index + 20].passable) {
    goto out;
  }

  if (!owned_by(pos)) goto out;

  if (map->has_flag(pos)) {
    /* Flag: a category 0 target. */
    if (road_count < 0) {
      /* Connecting a flag (ai_find_flag_connection): skip
         flags of its own network; with road_count = -2 only
         those found in the first three search layers. */
      Flag* flag = game->get_flag(map->get_obj_index(pos));
      if (road_count == -1 || flag->get_search_dir() == 0) {
        if ((flag->get_search_id()) == (flag_search_id)) {
          goto out;
        }
      }
    }

    if (next_flag_target == kFlagTargets) goto out;
    grid[index].target = next_flag_target;
    next_flag_target += 1;
    goto out;
  }

  if (water_roads) {
    /* Water road. */
    if (map->paths(pos) != 0) goto out;
    if (map->get_obj(pos) != 0) goto out;

    if (map->is_in_water(pos)) {
      grid[index].cost = 2;
      grid[index].passable = true;
      *found = 0;
      goto out;
    }

    /* Shore: a category 1 target where a flag can be built. */
    if (ring < 3) goto out;
    cursor_at(pos);
    if ((map_cursor_type == AIController::CursorClear ||
         map_cursor_type == AIController::CursorPath) &&
        panel_btn_type == AIController::BuildFlag && allow_flag() &&
        next_path_target < kMaxTargets) {
      grid[index].target = next_path_target;
      next_path_target += 1;
    }
    goto out;
  }

  if (tile_blocked(pos)) goto out;
  if (map->get_obj(pos) != 0 &&
      ai_space_from_obj[map->get_obj(pos)] >= AISpaceImpassable) {
    goto out;
  }

  if (map->paths(pos) != 0) {
    /* Path: a category 1 target (a flag splits the road). */
    if (road_count < 0) goto out;
    cursor_at(pos);
    if (map_cursor_type == AIController::CursorPath &&
        panel_btn_type == AIController::BuildFlag && allow_flag() &&
        next_path_target < kMaxTargets) {
      grid[index].target = next_path_target;
      next_path_target += 1;
    }
    goto out;
  }

  /* Free tile. */
  cursor_at(pos);
  if (map_cursor_type >= AIController::CursorClearByFlag &&
      panel_btn_type >= AIController::BuildMine) {
    /* Keep building sites free (mine and large sites more). */
    if (panel_btn_type >= AIController::BuildLarge) {
      grid[index].cost = 20;
      grid[index].passable = true;
    } else if (panel_btn_type >= AIController::BuildSmall) {
      grid[index].cost = 3;
      grid[index].passable = true;
    } else {
      grid[index].cost = 20;
      grid[index].passable = true;
    }
  } else if (water_marker(pos) || water_marker(map->move_up_left(pos))) {
    grid[index].cost = 4;
    grid[index].passable = true;
  } else if (owned_by(map->move_up_left(pos)) && owned_by(map->move_up(pos)) &&
             owned_by(map->move_right(pos)) &&
             owned_by(map->move_down_right(pos)) &&
             owned_by(map->move_down(pos)) && owned_by(map->move_left(pos))) {
    /* Inside own land. */
    grid[index].cost = 0;
    grid[index].passable = true;
  } else {
    /* At the border. */
    grid[index].cost = 3;
    grid[index].passable = true;
  }
  *found = 0;

out:
  grid_pos[index] = pos;
}

int
AIController::build_road_along_path(const std::vector<Direction>& path,
                                    int category) {
  int length = path.size();
  MapPos source = map->pos(cursor_col, cursor_row);

  /* The tiles between the ends must be free of paths. */
  MapPos pos = source;
  for (int i = 0; i < length; i++) {
    pos = map->move(pos, path[i]);
    if (i < length - 1 && map->paths(pos) != 0) return -1;
  }
  MapPos dest = pos;

  /* Not in the original: the game checks the segments (objects, owner,
     water/land changes) more strictly than the AI cost grid. Check
     the part that does not depend on the end flag before anything
     is changed. */
  if (category == 0) {
    ::Road road;
    road.start(source);
    for (int i = 0; i < length; i++) road.extend(path[i]);
    if (game->can_build_road(road, &player, nullptr, nullptr) <= 0) {
      return -1;
    }
  } else if (length > 1) {
    ::Road road;
    road.start(source);
    for (int i = 0; i < length - 1; i++) road.extend(path[i]);
    if (game->can_build_road(road, &player, nullptr, nullptr) <= 0) {
      return -1;
    }
  }

  if (category != 0) {
    int cursor_col = cursor_col;
    int cursor_row = cursor_row;
    cursor_at(dest);

    int ok = 0;
    if (map_cursor_type == AIController::CursorPath) {
      if (panel_btn_type >= AIController::BuildFlag && allow_flag()) {
        actions.build_flag(dest);
        ok = 1;
      }
    } else if (water_roads && map_cursor_type == AIController::CursorClear &&
               panel_btn_type >= AIController::BuildFlag && allow_flag()) {
      actions.build_flag(dest);
      pull_roads_through_flag();
      ok = 1;
    }

    cursor_col = cursor_col;
    cursor_row = cursor_row;
    if (!ok) return -1;
  }

  /* Adjust the limits for the next roads of player call. */
  if (road_count > 0) {
    road_count -= 1;
    if (road_count == 0) {
      road_max_cost = 70;
      road_max_step_cost = 10;
    }
  } else {
    if ((road_max_cost) == 0) {
      int limit = (road_cost * 2);
      if (limit >= 70) limit = 70;
      road_max_cost = limit;
    }
    if ((road_max_step_cost) == 0) {
      road_max_step_cost = road_next_step_cost;
    }
  }

  /* The original cannot fail here; the game may still refuse the last
     segment (the end flag stays then). */
  ::Road road;
  road.start(source);
  for (int i = 0; i < length; i++) road.extend(path[i]);
  if (!actions.build_road(road)) {
    Log::Debug["ai"] << "player " << player.get_index() << ": road from "
                     << source << " failed";
    return -1;
  }

  return 0;
}

int
AIController::build_road() {
  RoadCell* grid = road_grid;

  std::fill(grid, grid + kGridCells, RoadCell{});
  /* The original keeps these tables in a scratch area shared with
     other routines; start from a defined state so that a loaded
     game continues exactly like the saved one. */
  std::fill(grid_pos, grid_pos + kGridCells, 0);
  std::fill(grid_best, grid_best + kGridCells, kUnreachableCost);
  for (auto& path : target_path) path.clear();
  std::fill(target_cost, target_cost + kMaxTargets + 1, 0);

  road_start_col = cursor_col;
  road_start_row = cursor_row;

  MapPos pos = map->pos(cursor_col, cursor_row);
  int index = kGridCenter;

  next_flag_target = 0;
  next_path_target = kFlagTargets;
  grid[index].cost = 0;
  grid[index].passable = true;
  grid_pos[index] = pos;

  /* Evaluate rings around the cursor while they have passable
     cells (at most 8 rings). */
  for (int ring = 0; ring < 8; ring++) {
    int found = -1;
    pos = map->move_right(pos);
    index += 1;

    for (int i = 0; i <= ring; i++) {
      road_tile_cost(index, pos, ring, &found);
      pos = map->move_down(pos);
      index += 19;
    }
    for (int i = 0; i <= ring; i++) {
      road_tile_cost(index, pos, ring, &found);
      pos = map->move_left(pos);
      index -= 1;
    }
    for (int i = 0; i <= ring; i++) {
      road_tile_cost(index, pos, ring, &found);
      pos = map->move_up_left(pos);
      index -= 20;
    }
    for (int i = 0; i <= ring; i++) {
      road_tile_cost(index, pos, ring, &found);
      pos = map->move_up(pos);
      index -= 19;
    }
    for (int i = 0; i <= ring; i++) {
      road_tile_cost(index, pos, ring, &found);
      pos = map->move_right(pos);
      index += 1;
    }
    for (int i = 0; i <= ring; i++) {
      road_tile_cost(index, pos, ring, &found);
      pos = map->move_down_right(pos);
      index += 20;
    }

    if (found < 0) break;
  }

  /* The start is blocked, its neighbours (where no flag can be
     placed anyway) get 30 more. */
  grid[kGridCenter].passable = false;
  for (int d = 0; d < 6; d++) {
    static const int order[6] = {1, 20, 19, -1, -20, -19};
    RoadCell* v = &grid[kGridCenter + order[d]];
    if (v->passable || v->target >= 0) {
      int c = v->cost + 30;
      c = std::min(c, kMaxWalkingCost);
      v->cost = c;
      v->passable = true;
      v->target = -1;
    }
  }

  /* Extra cost around own foresters and farms. */
  int start_col = road_start_col;
  int start_row = road_start_row;
  for (int y = -6; y < 25; y++) {
    for (int x = -6; x < 25; x++) {
      MapPos p = map->pos((start_col + x - 9) & map->get_col_mask(),
                          (start_row + y - 9) & map->get_row_mask());
      const int* table;
      int width;

      if (map->get_obj(p) == Map::ObjectSmallBuilding) {
        Building* b = game->get_building(map->get_obj_index(p));

        if (b->get_type() != Building::TypeForester ||
            b->get_owner() != player.get_index()) {
          continue;
        }
        table = cost_forester;
        width = 13;
      } else if (map->get_obj(p) == Map::ObjectLargeBuilding) {
        Building* b = game->get_building(map->get_obj_index(p));

        if (b->get_type() != Building::TypeFarm ||
            b->get_owner() != player.get_index()) {
          continue;
        }
        table = cost_farm;
        width = 7;
      } else {
        continue;
      }

      int half = width / 2;
      for (int ty = 0; ty < width; ty++) {
        int gy = y - half + ty;
        if (gy < 0 || gy >= kGridSize) continue;
        for (int tx = 0; tx < width; tx++) {
          int gx = x - half + tx;
          if (gx < 0 || gx >= kGridSize) continue;
          RoadCell* v = &grid[gy * kGridSize + gx];
          if (v->passable) {
            int c = v->cost + table[ty * width + tx];
            c = std::min(c, kMaxWalkingCost);
            v->cost = c;
            v->passable = true;
            v->target = -1;
          }
        }
      }
    }
  }

  /* Shortest paths, one layer per step, at most 21 steps. */
  std::fill(grid_best, grid_best + kGridCells, kUnreachableCost);
  grid_best[kGridCenter] = -1;
  std::fill(target_cost, target_cost + kMaxTargets + 1, 0);

  int sel = 0;
  int count = 1;
  road_queue[0][0].cost = -1;
  road_queue[0][0].index = kGridCenter;
  road_queue[0][0].path.clear();

  int layers = 21;
  while (1) {
    RoadQueue* in = road_queue[sel];
    RoadQueue* out = road_queue[!sel];
    int out_count = 0;

    for (int e = 0; e < count; e++) {
      int idx = in[e].index;
      if (grid_best[idx] != in[e].cost) continue;

      int cost = in[e].cost + 3;
      const std::vector<Direction>& path = in[e].path;
      int h = map->get_height(grid_pos[idx]);

      for (int d = 0; d < 6; d++) {
        int nb = idx + grid_dir_offset[d];
        const RoadCell& cell = grid[nb];
        if (!cell.passable && cell.target < 0) continue;
        int c = cell.cost;
        if (cost >= grid_best[nb]) continue;

        int new_cost = cost + c;
        int dh = static_cast<int>(map->get_height(grid_pos[nb])) - h;
        if (dh < 0) dh = -dh;
        if (dh == 2) {
          new_cost += 1;
        } else if (dh == 3) {
          new_cost += 3;
        } else if (dh > 3) {
          new_cost += 8;
        }

        if (new_cost >= grid_best[nb]) continue;
        grid_best[nb] = new_cost;

        std::vector<Direction> new_path = path;
        new_path.push_back(static_cast<Direction>(d));
        if (cell.target >= 0) {
          target_cost[cell.target] = new_cost;
          target_path[cell.target] = new_path;
        } else if (out_count < kRoadQueueSize) {
          out[out_count].cost = new_cost;
          out[out_count].index = nb;
          out[out_count].path = new_path;
          out_count += 1;
        }
      }
    }

    sel = !sel;
    layers -= 1;
    if (layers == 0) break;
    count = out_count;
    if (count == 0) break;
  }
  cursor_col = road_start_col;
  cursor_row = road_start_row;

  /* Candidates: cost minus target code, path/shore targets 1.5x. */
  int cand_cost[kMaxTargets];
  int cand_cat[kMaxTargets];
  std::vector<Direction> cand_path[kMaxTargets];
  int cand_count = 0;
  for (int k = 0; k < kMaxTargets; k++) {
    if (target_cost[k] == 0) continue;
    int cost = target_cost[k];
    int cat = 0;
    if (k >= kFlagTargets) {
      cost += cost >> 1;
      cat = 1;
    }
    cand_cost[cand_count] = cost;
    cand_cat[cand_count] = cat;
    cand_path[cand_count] = target_path[k];
    cand_count += 1;
  }

  /* Build the roads, cheapest first. */
  while (1) {
    int best = -1;
    int best_cost = kUnreachableCost;
    for (int i = 0; i < cand_count; i++) {
      if (cand_cost[i] == 0) continue;
      if (cand_cost[i] < best_cost) {
        best_cost = cand_cost[i];
        best = i;
      }
    }
    if (best < 0) break;

    if ((road_max_cost) != 0 && best_cost >= (road_max_cost)) {
      break;
    }

    if ((road_max_step_cost) != 0) {
      size_t length = cand_path[best].size();
      size_t limit = (road_max_step_cost * length);
      if (best_cost >= limit) {
        /* Too much detour. */
        cand_cost[best] = 0;
        continue;
      }
    }

    road_cost = best_cost;
    cand_cost[best] = 0;
    if (build_road_along_path(cand_path[best], cand_cat[best]) >= 0) {
      road_result = 0;
    }
  }

  return road_result;
}

int
AIController::find_flag_connection() {
  MapPos pos = map->pos(cursor_col, cursor_row);
  Flag* flag = game->get_flag(map->get_obj_index(pos));

  if (flag->paths() == 63) return 1;

  FlagSearch search(game);
  int id = search.get_id();

  bool connected = search.mark_inventory_connections(flag);

  if (connected) {
    road_max_cost = 100;
    road_max_step_cost = 20;
    road_count = -2;
    flag_search_id = id;
    road_result = 0;
  } else {
    road_max_cost = 0;
    road_max_step_cost = 0;
    road_next_step_cost = 12;
    road_count = -1;
    flag_search_id = id;
    road_result = -1;
  }

  cursor_col = map->pos_col(pos);
  cursor_row = map->pos_row(pos);
  water_roads = false;
  if (build_road() < 0) return -1;
  return 0;
}

int
AIController::pull_roads_through_flag() {
  return actions.pull_roads_through_flag(map->pos(cursor_col, cursor_row)) ? 0
                                                                           : -1;
}
