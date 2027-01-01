/*
 * profiler.cc - Profiling tool.
 *
 * Copyright (C) 2018   Wicked_Digger <wicked_digger@mail.ru>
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

#include "src/profiler.h"

#include <chrono>
#include <cstdlib>
#include <string>
#include <istream>

#include "src/command_line.h"
#include "src/log.h"
#include "src/version.h"
#include "src/game-manager.h"
#include "src/savegame.h"

int
main(int argc, char *argv[]) {
  std::string save_file;
  std::string output_file;
  unsigned int ticks = 0;

  CommandLine command_line;
  command_line.add_option('h', "Show this help text", [&command_line](){
                  command_line.show_help();
                  exit(EXIT_SUCCESS);
                });
  command_line.add_option('l', "Load saved game")
                .add_parameter("FILE", [&save_file](std::istream& s) {
                  std::getline(s, save_file);
                  return true;
                });
  command_line.add_option('n', "Number of updates to run (default: endless)")
                .add_parameter("TICKS", [&ticks](std::istream& s) {
                  s >> ticks;
                  return !s.fail();
                });
  command_line.add_option('o', "Save the game after the updates")
                .add_parameter("FILE", [&output_file](std::istream& s) {
                  std::getline(s, output_file);
                  return true;
                });
  command_line.set_comment("Please report bugs to <" PACKAGE_BUGREPORT ">");
  if (!command_line.process(argc, argv) || save_file.empty()) {
    return EXIT_FAILURE;
  }

  Log::Info["profiler"] << "starts " << FREESERF_VERSION;

  GameManager &game_manager = GameManager::get_instance();

  if (!game_manager.load_game(save_file)) {
    return EXIT_FAILURE;
  }
  Log::Info["profiler"] << "loaded game '" << save_file << "'";

  PGame game = game_manager.get_current_game();
  /* Loading pauses the game. */
  if (game->is_paused()) {
    game->pause();
  }

  typedef std::chrono::steady_clock Clock;
  Clock::time_point start = Clock::now();
  for (unsigned int i = 0; ticks == 0 || i < ticks; i++) {
    game->update();
  }
  double ms = std::chrono::duration<double, std::milli>(Clock::now() -
                                                        start).count();
  Log::Info["profiler"] << ticks << " updates in " << ms << " ms ("
                        << (ms * 1000. / ticks) << " us per update)";

  if (!output_file.empty() &&
      !GameStore::get_instance().save(output_file, game.get())) {
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}
