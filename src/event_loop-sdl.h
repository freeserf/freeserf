/*
 * event_loop-sdl.h - User and system events handling
 *
 * Copyright (C) 2012-2017  Jon Lund Steffensen <jonlst@gmail.com>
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

#ifndef SRC_EVENT_LOOP_SDL_H_
#define SRC_EVENT_LOOP_SDL_H_

#include <SDL3/SDL.h>

#include <functional>
#include <list>
#include <mutex>

#include "src/event_loop.h"

class EventLoopSDL : public EventLoop {
 public:
  typedef enum EventUserType {
    EventUserTypeQuit,
    EventUserTypeCall,
  } EventUserType;

 protected:
  /* Also filled by the audio thread. */
  typedef std::list<DeferredCall> DeferredCalls;
  DeferredCalls deferred_calls;
  std::mutex deferred_calls_mutex;
  float zoom_factor;   // Zoom of the whole screen (panel and boxes)
  float zoom_level;    // Zoom of the map view, 1 = none
  float screen_factor_x;
  float screen_factor_y;

  /* Mouse state between events. */
  int drag_button;
  int drag_x;
  int drag_y;
  int drag_last_x;  // Position of the last drag step
  int drag_last_y;
  bool drag_started;
  bool suppress_clicks_until_release;
  Uint32 buttons_down;
  bool special_click_pending;
  SpecialClickMode special_click_mode;
  unsigned int last_click[6];
  int last_click_x;
  int last_click_y;

  Frame *screen;
  Uint64 next_step;  // Time of the next step of the game
  std::function<void()> loop_end;

 public:
  EventLoopSDL();

  virtual void quit();
  virtual void run(std::function<void()> on_end);
  virtual void deferred_call(DeferredCall call, void *data);
  virtual unsigned int get_ticks();
  virtual void set_special_click_mode(SpecialClickMode mode);
  virtual SpecialClickMode get_special_click_mode() const;

 protected:
  void zoom(float delta);
  void apply_zoom();
  bool iterate(int timeout);
  void finish();
  bool handle_sdl_event(const SDL_Event &event);
};

#endif  // SRC_EVENT_LOOP_SDL_H_
