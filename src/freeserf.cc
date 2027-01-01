/*
 * freeserf.cc - Main program source.
 *
 * Copyright (C) 2013-2018  Jon Lund Steffensen <jonlst@gmail.com>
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

#include "src/freeserf.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include <cstdlib>

#include <list>
#include <memory>
#include <string>
#include <iostream>

#include "src/log.h"
#include "src/version.h"
#include "src/data.h"
#include "src/audio.h"
#include "src/gfx.h"
#include "src/interface.h"
#include "src/settings.h"
#include "src/game-manager.h"
#include "src/command_line.h"
#include "src/translation.h"

#ifdef __EMSCRIPTEN__
/* The browser may close a hidden page without notice, and it draws no
   more frames then: the event can not wait for the event loop. */
static bool SDLCALL
store_settings_when_hidden(void *interface, SDL_Event *event) {
  if (event->type == SDL_EVENT_WINDOW_HIDDEN ||
      event->type == SDL_EVENT_WINDOW_FOCUS_LOST) {
    reinterpret_cast<Interface*>(interface)->store_settings();
  }
  return true;
}
#endif

int
main(int argc, char *argv[]) {
#ifdef __EMSCRIPTEN__
  /* The saved games go to the persistent storage (see cmake/Web.cmake). */
  setenv("XDG_DATA_HOME", FREESERF_WEB_STORAGE, 1);
#endif

  std::list<std::string> data_dirs;
  std::string save_file;

  unsigned int screen_width = 0;
  unsigned int screen_height = 0;
  bool fullscreen = false;

  CommandLine command_line;
  command_line.add_option('d', "Set Debug output level")
                .add_parameter("NUM", [](std::istream& s) {
                  int d;
                  s >> d;
                  if (d >= 0 && d < Log::LevelMax) {
                    Log::set_level(static_cast<Log::Level>(d));
                  }
                  return true;
                });
  command_line.add_option('f', "Run in Fullscreen mode",
                          [&fullscreen](){ fullscreen = true; });
  command_line.add_option('g', "Use specified data directory (may be "
                               "given more than once)")
                .add_parameter("DATA-PATH", [&data_dirs](std::istream& s) {
                  std::string data_dir;
                  std::getline(s, data_dir);
                  data_dirs.push_back(data_dir);
                  return true;
                });
  command_line.add_option('h', "Show this help text", [&command_line](){
                  command_line.show_help();
                  exit(EXIT_SUCCESS);
                });
  command_line.add_option('l', "Load saved game")
                .add_parameter("FILE", [&save_file](std::istream& s) {
                  std::getline(s, save_file);
                  return true;
                });
  command_line.add_option('r', "Set display resolution (e.g. 800x600)")
                .add_parameter("RES",
                              [&screen_width, &screen_height](std::istream& s) {
                  s >> screen_width;
                  char c; s >> c;
                  s >> screen_height;
                  return true;
                });
  command_line.set_comment("Please report bugs to <" PACKAGE_BUGREPORT ">");
  if (!command_line.process(argc, argv)) {
    return EXIT_FAILURE;
  }

  Log::Info["main"] << "freeserf " << FREESERF_VERSION;

  /* Settings of the last run; the language already for the messages. */
  Settings &settings = Settings::get_instance();
  settings.load();
  Translation::get_instance().set_language(
    settings.get("advanced", "language", std::string()));

  Data &data = Data::get_instance();
  if (!data.load(data_dirs)) {
    Log::Error["main"] << "Could not load game data.";
    /* Without the data there is no font to show it in the game. */
    std::string message = _("Could not find the game data.\n\n"
                            "Copy the data file of the original game "
                            "(SPAE.PA, SPAD.PA, SPAF.PA or SPAU.PA) into "
                            "the FreeSerf data directory, or give its "
                            "directory with -g DATA-PATH.");
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "FreeSerf",
                             message.c_str(), nullptr);
    return EXIT_FAILURE;
  }

  Log::Info["main"] << "Initialize graphics...";

  Graphics &gfx = Graphics::get_instance();

  /* TODO move to right place */
  Audio &audio = Audio::get_instance();
  Audio::PPlayer player = audio.get_music_player();
  if (player) {
    Audio::PTrack t = player->play_track(Audio::TypeMidiTrack0);
  }

  GameManager &game_manager = GameManager::get_instance();

  /* Either load a save game if specified or
     start a new game. */
  if (!save_file.empty()) {
    if (!game_manager.load_game(save_file)) {
      return EXIT_FAILURE;
    }
  } else {
    if (!game_manager.start_random_game()) {
      return EXIT_FAILURE;
    }
  }

  /* Initialize interface */
  std::shared_ptr<Interface> interface = std::make_shared<Interface>();
  if ((screen_width == 0) || (screen_height == 0)) {
    gfx.get_resolution(&screen_width, &screen_height);
  }
  interface->set_size(screen_width, screen_height);
  interface->set_displayed(true);

  /* Settings of the last run; -f asks for fullscreen in any case. */
  interface->apply_settings();
#ifndef __EMSCRIPTEN__  // A web page needs a click or key for fullscreen.
  fullscreen = fullscreen || settings.get("options", "fullscreen", false);
#endif
  if (fullscreen) {
    gfx.set_fullscreen(true);
  }

  if (save_file.empty()) {
    interface->open_game_init();
  }

  /* Init game loop */
  EventLoop &event_loop = EventLoop::get_instance();
  event_loop.add_handler(interface.get());

#ifdef __EMSCRIPTEN__
  SDL_AddEventWatch(store_settings_when_hidden, interface.get());
#endif

  /* Start game loop. The interface lives until its end: in the browser
     that is after the return of this function. */
  event_loop.run([interface, &event_loop]() {
    event_loop.del_handler(interface.get());

    /* Options changed by keys (music, sound, fullscreen) too. */
    interface->store_settings();

#ifdef __EMSCRIPTEN__
    SDL_RemoveEventWatch(store_settings_when_hidden, interface.get());
    EM_ASM({
      FS.syncfs(false, function() {
        if (Module['onGameEnd']) Module['onGameEnd']();
      });
    });
#endif
    Log::Info["main"] << "Cleaning up...";
  });

  return EXIT_SUCCESS;
}
