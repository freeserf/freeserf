/*
 * event_loop-sdl.cc - User and system events handling
 *
 * Copyright (C) 2012-2018  Jon Lund Steffensen <jonlst@gmail.com>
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

#include "src/event_loop-sdl.h"

#include <SDL3/SDL.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

#include "src/log.h"
#include "src/gfx.h"
#include "src/freeserf.h"
#include "src/video-sdl.h"

EventLoop &
EventLoop::get_instance() {
  static EventLoopSDL event_loop;
  return event_loop;
}

/* How fast consequtive mouse events need to be generated
 in order to be interpreted as click and double click. */
#define MOUSE_TIME_SENSITIVITY  600
/* How much the mouse can move between events to be still
 considered as a double click. */
#define MOUSE_MOVE_SENSITIVITY  8
/* How far the mouse must move before a button press becomes a drag. */
#define MOUSE_DRAG_SENSITIVITY  4

EventLoopSDL::EventLoopSDL()
  : zoom_factor(1.f)
  , zoom_level(1.f)
  , screen_factor_x(1.f)
  , screen_factor_y(1.f)
  , drag_button(0)
  , drag_x(0)
  , drag_y(0)
  , drag_last_x(0)
  , drag_last_y(0)
  , drag_started(false)
  , suppress_clicks_until_release(false)
  , buttons_down(0)
  , special_click_pending(false)
  , special_click_mode(SpecialClickMode::CombinedButtons)
  , last_click_x(0)
  , last_click_y(0)
  , screen(nullptr)
  , next_step(0) {
  for (unsigned int &click : last_click) click = 0;
  SDL_InitSubSystem(SDL_INIT_EVENTS);
}

void
EventLoopSDL::set_special_click_mode(SpecialClickMode mode) {
  special_click_mode = mode;
}

SpecialClickMode
EventLoopSDL::get_special_click_mode() const {
  return special_click_mode;
}

void
EventLoopSDL::quit() {
  SDL_Event event;
  SDL_zero(event);
  event.type = SDL_EVENT_USER;
  event.user.type = SDL_EVENT_USER;
  event.user.code = EventUserTypeQuit;
  event.user.data1 = 0;
  event.user.data2 = 0;
  SDL_PushEvent(&event);
}

void
EventLoopSDL::deferred_call(DeferredCall call, void *data) {
  {
    std::lock_guard<std::mutex> lock(deferred_calls_mutex);
    deferred_calls.push_back(call);
  }

  SDL_Event event;
  SDL_zero(event);
  event.type = SDL_EVENT_USER;
  event.user.type = SDL_EVENT_USER;
  event.user.code = EventUserTypeCall;
  SDL_PushEvent(&event);
}

// event_loop() has been turned into a SDL based loop.
// The code for one iteration of the original game_loop is in game_loop_iter.
/* Handle one SDL event; false when the loop has to end. */
bool
EventLoopSDL::handle_sdl_event(const SDL_Event &event) {
  Graphics &gfx = Graphics::get_instance();
  unsigned int current_ticks = static_cast<unsigned int>(SDL_GetTicks());

  switch (event.type) {
    case SDL_EVENT_MOUSE_BUTTON_UP: {
      if (event.button.button > 3) {
        break;
      }

      Uint32 button_mask = SDL_BUTTON_MASK(event.button.button);
      buttons_down &= ~button_mask;

      bool was_dragging = drag_started;
      bool suppress_click = suppress_clicks_until_release;
      if (drag_button == event.button.button) {
        drag_button = 0;
      }

      int x = static_cast<int>(static_cast<float>(event.button.x) *
                               zoom_factor * screen_factor_x);
      int y = static_cast<int>(static_cast<float>(event.button.y) *
                               zoom_factor * screen_factor_y);

      if (special_click_mode == SpecialClickMode::CombinedButtons &&
          special_click_pending && !was_dragging) {
        if (event.button.button == SDL_BUTTON_LEFT) {
          /* Right was pressed first, so the left release is the original
             special click. */
          notify_click(x, y, Event::ButtonRight);
          special_click_pending = false;
          last_click[SDL_BUTTON_LEFT] = 0;
          last_click[SDL_BUTTON_RIGHT] = 0;
          break;
        }

        if (event.button.button == SDL_BUTTON_RIGHT) {
          /* The right button was released before the left one. */
          special_click_pending = false;
          suppress_clicks_until_release = true;
          break;
        }
      }

      if (special_click_mode == SpecialClickMode::RightButtonOnly &&
          event.button.button == SDL_BUTTON_RIGHT && !was_dragging) {
        notify_click(x, y, Event::ButtonRight);
        break;
      }

      /* Right-click alone is camera input in the original control scheme.
         A drag must not also become a click at release. */
      if (event.button.button == SDL_BUTTON_RIGHT || was_dragging ||
          suppress_click) {
        break;
      }

      notify_click(x, y, (Event::Button)event.button.button);

      int bx = static_cast<int>(event.button.x);
      int by = static_cast<int>(event.button.y);
      if (current_ticks - last_click[event.button.button] <
            MOUSE_TIME_SENSITIVITY &&
          bx >= (last_click_x - MOUSE_MOVE_SENSITIVITY) &&
          bx <= (last_click_x + MOUSE_MOVE_SENSITIVITY) &&
          by >= (last_click_y - MOUSE_MOVE_SENSITIVITY) &&
          by <= (last_click_y + MOUSE_MOVE_SENSITIVITY)) {
        notify_dbl_click(x, y, (Event::Button)event.button.button);
      }

      last_click[event.button.button] = current_ticks;
      last_click_x = bx;
      last_click_y = by;
      break;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
      if (event.button.button > 3) {
        break;
      }

      if (buttons_down == 0) {
        drag_started = false;
        suppress_clicks_until_release = false;
        special_click_pending = false;
      }

      bool right_was_down =
        (buttons_down & SDL_BUTTON_MASK(SDL_BUTTON_RIGHT)) != 0;
      buttons_down |= SDL_BUTTON_MASK(event.button.button);

      if (special_click_mode == SpecialClickMode::CombinedButtons &&
          event.button.button == SDL_BUTTON_LEFT && right_was_down &&
          drag_button == SDL_BUTTON_RIGHT && !drag_started) {
        special_click_pending = true;
      }

      if (drag_button == 0) {
        drag_button = event.button.button;
        drag_x = static_cast<int>(event.button.x);
        drag_y = static_cast<int>(event.button.y);
        drag_last_x = drag_x;
        drag_last_y = drag_y;
        drag_started = false;
      }
      break;
    }
    case SDL_EVENT_MOUSE_MOTION: {
      int mx = static_cast<int>(event.motion.x);
      int my = static_cast<int>(event.motion.y);
      if (drag_button == 0 ||
          !(event.motion.state & SDL_BUTTON_MASK(drag_button))) {
        break;
      }

      int dx = mx - drag_last_x;
      int dy = my - drag_last_y;
      if (!drag_started) {
        if (std::abs(dx) < MOUSE_DRAG_SENSITIVITY &&
            std::abs(dy) < MOUSE_DRAG_SENSITIVITY) {
          break;
        }
        drag_started = true;
        special_click_pending = false;
        suppress_clicks_until_release = true;
      }

      if ((dx == 0) && (dy == 0)) {
        break;
      }

      int x = static_cast<int>(static_cast<float>(drag_x) *
                               zoom_factor * screen_factor_x);
      int y = static_cast<int>(static_cast<float>(drag_y) *
                               zoom_factor * screen_factor_y);
      notify_drag(x, y, dx, dy, (Event::Button)drag_button);

#ifdef __EMSCRIPTEN__
      /* A web page can not move the mouse. */
      drag_last_x = mx;
      drag_last_y = my;
#else
      SDL_WarpMouseInWindow(SDL_GetWindowFromID(event.motion.windowID),
                            static_cast<float>(drag_x),
                            static_cast<float>(drag_y));
#endif
      break;
    }
    case SDL_EVENT_MOUSE_WHEEL: {
      SDL_Keymod mod = SDL_GetModState();
      if ((mod & SDL_KMOD_CTRL) != 0) {
        /* Whole wheel steps only: trackpads send many fractional ones. */
#if SDL_VERSION_ATLEAST(3, 2, 12)
        int steps = event.wheel.integer_y;
#else
        int steps = static_cast<int>(event.wheel.y);
#endif
        if (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) {
          steps = -steps;
        }
        if (steps != 0) {
          zoom(0.2f * static_cast<float>(steps));
        }
      }
      break;
    }
    case SDL_EVENT_KEY_DOWN: {
      /* Key symbols without the modifiers, as with SDL2. */
      SDL_Keycode sym = SDL_GetKeyFromScancode(event.key.scancode,
                                               SDL_KMOD_NONE, false);
      if (sym == SDLK_Q &&
          (event.key.mod & SDL_KMOD_CTRL)) {
        quit();
        break;
      }

      unsigned char modifier = 0;
      if (event.key.mod & SDL_KMOD_CTRL) {
        modifier |= 1;
      }
      if (event.key.mod & SDL_KMOD_SHIFT) {
        modifier |= 2;
      }
      if (event.key.mod & SDL_KMOD_ALT) {
        modifier |= 4;
      }

      switch (sym) {
        // Map scroll
        case SDLK_UP: {
          notify_drag(0, 0, 0, -32, Event::ButtonLeft);
          break;
        }
        case SDLK_DOWN: {
          notify_drag(0, 0, 0, 32, Event::ButtonLeft);
          break;
        }
        case SDLK_LEFT: {
          notify_drag(0, 0, -32, 0, Event::ButtonLeft);
          break;
        }
        case SDLK_RIGHT: {
          notify_drag(0, 0, 32, 0, Event::ButtonLeft);
          break;
        }

        case SDLK_PLUS:
        case SDLK_KP_PLUS:
        case SDLK_EQUALS:
          notify_key_pressed('+', 0);
          break;
        case SDLK_MINUS:
        case SDLK_KP_MINUS:
          notify_key_pressed('-', 0);
          break;

        // Video
        case SDLK_F:
          if ((event.key.mod & SDL_KMOD_CTRL) &&
              !(event.key.mod & SDL_KMOD_SHIFT)) {
            gfx.set_fullscreen(!gfx.is_fullscreen());
          } else {
              // if this isn't handled the 'f' key
              // doesn't work for savegame names
              notify_key_pressed(sym, modifier);
          }
          break;
        case SDLK_RIGHTBRACKET:
          zoom(-0.2f);
          break;
        case SDLK_LEFTBRACKET:
          zoom(0.2f);
          break;

        // Misc
        case SDLK_F10:
          notify_key_pressed('n', 1);
          break;

        default:
          notify_key_pressed(sym, modifier);
          break;
      }

      break;
    }
    case SDL_EVENT_QUIT:
      notify_key_pressed('c', 1);
      break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: {
      unsigned int width = event.window.data1;
      unsigned int height = event.window.data2;
      gfx.set_resolution(width, height, gfx.is_fullscreen());
      gfx.get_screen_factor(&screen_factor_x, &screen_factor_y);
      apply_zoom();
      break;
    }
    case SDL_EVENT_RENDER_DEVICE_RESET:
      /* All textures are gone, also the sprites. */
      Image::clear_cache();
      /* fall through */
    case SDL_EVENT_RENDER_TARGETS_RESET:
      /* The contents of the render targets are gone (Direct3D on window
         resize or device loss): make a new screen and draw everything
         again. */
      apply_zoom();
      notify_invalidate();
      break;
    case SDL_EVENT_USER:
      switch (event.user.code) {
        case EventUserTypeQuit:
          return false;
        case EventUserTypeCall: {
          DeferredCalls calls;
          {
            std::lock_guard<std::mutex> lock(deferred_calls_mutex);
            calls.swap(deferred_calls);
          }
          for (DeferredCall &call : calls) {
            call(nullptr);
          }
          break;
        }
        default:
          break;
      }
      break;
    default:
      break;
  }

  return true;
}

/* The game advances in fixed steps of TICK_LENGTH ms, as the original on
   the vertical blank. The steps follow the clock: when a frame took too
   long, the missed steps are made up before the next drawing, up to
   kMaxCatchUpSteps; beyond that the game slows down instead of freezing
   the screen. Between the steps the loop waits for events; in the browser
   it returns instead and is called again for the next animation frame. */
void
EventLoopSDL::run(std::function<void()> on_end) {
  loop_end = std::move(on_end);
  Graphics::get_instance().get_screen_factor(&screen_factor_x,
                                             &screen_factor_y);
  next_step = SDL_GetTicks() + TICK_LENGTH;

#ifdef __EMSCRIPTEN__
  /* Not simulate_infinite_loop: it leaves main() with an exception. */
  emscripten_set_main_loop_arg([](void *arg) {
    EventLoopSDL *loop = reinterpret_cast<EventLoopSDL*>(arg);
    if (!loop->iterate(0)) {
      emscripten_cancel_main_loop();
      loop->finish();
    }
  }, this, 0, false);
#else
  Uint64 now = 0;
  do {
    now = SDL_GetTicks();
  } while (iterate((now < next_step) ? static_cast<int>(next_step - now) : 0));
  finish();
#endif
}

/* Handle the events, waiting for the first one up to timeout ms, and when
   it is time, advance and draw the game; false when the loop has to end. */
bool
EventLoopSDL::iterate(int timeout) {
  static const int kMaxCatchUpSteps = 5;

  SDL_Event event;
  bool have_event = (timeout > 0) ? SDL_WaitEventTimeout(&event, timeout)
                                  : SDL_PollEvent(&event);
  while (have_event) {
    if (!handle_sdl_event(event)) {
      return false;
    }
    have_event = SDL_PollEvent(&event);
  }

  Uint64 now = SDL_GetTicks();
  if (now < next_step) {
    return true;
  }

  int steps = 0;
  while (now >= next_step && steps < kMaxCatchUpSteps) {
    notify_update();
    next_step += TICK_LENGTH;
    steps++;
  }
  if (now >= next_step) {
    next_step = now + TICK_LENGTH;
  }

  Graphics &gfx = Graphics::get_instance();
  if (screen == nullptr) {
    screen = gfx.get_screen_frame();
  }
  notify_draw(screen);
  gfx.swap_buffers();
  return true;
}

void
EventLoopSDL::finish() {
  if (screen != nullptr) {
    delete screen;
    screen = nullptr;
  }
  if (loop_end) {
    loop_end();
    loop_end = nullptr;
  }
}

/* Zoom levels are screen pixels per map pixel from 1 (no zoom) down to
   0.2 (5 times), in steps of 0.2. */
void
EventLoopSDL::zoom(float delta) {
  float level = std::round((zoom_level + delta) * 10.f) / 10.f;
  if (level < 0.2f || level > 1.f) {
    return;
  }
  zoom_level = level;
  apply_zoom();
}

/* The panel and the boxes are magnified up to 2 times by zooming the
   whole screen; the map view gets the rest of the zoom on its own, so
   that the panel stays usable. */
void
EventLoopSDL::apply_zoom() {
  Graphics &gfx = Graphics::get_instance();
  float screen_level = std::max(zoom_level, 0.5f);
  gfx.set_zoom_factor(screen_level);
  zoom_factor = gfx.get_zoom_factor();
  gfx.set_map_zoom(zoom_factor / zoom_level);

  unsigned int width = 0;
  unsigned int height = 0;
  gfx.get_resolution(&width, &height);
  notify_resize(
    static_cast<unsigned int>(static_cast<float>(width) * zoom_factor),
    static_cast<unsigned int>(static_cast<float>(height) * zoom_factor));
}

unsigned int
EventLoopSDL::get_ticks() {
  return static_cast<unsigned int>(SDL_GetTicks());
}

class TimerSDL : public Timer {
 protected:
  SDL_TimerID timer_id;

 public:
  TimerSDL(unsigned int _id, unsigned int _interval, Timer::Handler *_handler)
    : Timer(_id, _interval, _handler), timer_id(0) {}

  virtual ~TimerSDL() {
    stop();
  }

  virtual void run() {
    if (timer_id == 0) {
      timer_id = SDL_AddTimer(interval, TimerSDL::callback, this);
    }
  }

  virtual void stop() {
    if (timer_id != 0) {
      SDL_RemoveTimer(timer_id);
      timer_id = 0;
    }
  }

  static Uint32 callback(void *param, SDL_TimerID /*timer_id*/,
                         Uint32 interval) {
    TimerSDL *timer = reinterpret_cast<TimerSDL*>(param);
    if (timer->handler != nullptr) {
      timer->handler->on_timer_fired(timer->id);
    }
    return interval;
  }
};

Timer *
Timer::create(unsigned int _id, unsigned int _interval,
              Timer::Handler *_handler) {
  return new TimerSDL(_id, _interval, _handler);
}
