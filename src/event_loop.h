/*
 * event_loop.h - User and system events handling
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

#ifndef SRC_EVENT_LOOP_H_
#define SRC_EVENT_LOOP_H_

#include <list>
#include <functional>

class Event {
 public:
  typedef enum Type {
    TypeClick,
    TypeDoubleClick,
    TypeDrag,
    TypeKeyPressed,
    TypeResize,
    TypeUpdate,
    TypeDraw,
    /* The pictures kept by the GUI objects were lost. */
    TypeInvalidate,
  } Type;

  typedef enum Button {
    ButtonLeft = 1,
    ButtonMiddle,
    ButtonRight
  } Button;

 public:
  void *object;
  int x, y;
  int dx, dy;
  Type type;
  Button button;
};

class Frame;

enum class SpecialClickMode {
  CombinedButtons,
  RightButtonOnly,
};

class Timer {
 public:
  class Handler {
   public:
    virtual ~Handler() {}
    virtual void on_timer_fired(unsigned int id) = 0;
  };

 protected:
  unsigned int id;
  unsigned int interval;
  Handler *handler;

  Timer(unsigned int _id, unsigned int _interval, Handler *_handler)
    : id(_id), interval(_interval), handler(_handler) {}

 public:
  virtual ~Timer() {}

  virtual void run() = 0;
  virtual void stop() = 0;

  static Timer *create(unsigned int _id, unsigned int _interval,
                       Handler *_handler);
};

class EventLoop {
 public:
  class Handler {
   public:
    virtual ~Handler() {}
    virtual bool handle_event(const Event *event) = 0;
  };

 protected:
  typedef std::list<Handler*> Handlers;
  typedef std::function<void(void*)> DeferredCall;

 protected:
  Handlers event_handlers;
  Handlers removed;
  static EventLoop *instance;

 public:
  static EventLoop &get_instance();
  virtual ~EventLoop() {}

  /* Run until quit(), then call on_end. In the browser run() returns at
     once and the loop goes on after the return of main(). */
  virtual void run(std::function<void()> on_end) = 0;
  virtual void quit() = 0;
  virtual void deferred_call(DeferredCall call, void *data) = 0;
  /* Milliseconds since the start. */
  virtual unsigned int get_ticks() = 0;
  virtual void set_special_click_mode(SpecialClickMode mode) {
    (void)mode;
  }
  virtual SpecialClickMode get_special_click_mode() const {
    return SpecialClickMode::CombinedButtons;
  }

  void add_handler(Handler *handler);
  void del_handler(Handler *handler);

 protected:
  EventLoop();

  bool notify_handlers(Event *event);

  bool notify_click(int x, int y, Event::Button button);
  bool notify_dbl_click(int x, int y, Event::Button button);
  bool notify_drag(int x, int y, int dx, int dy, Event::Button button);
  bool notify_key_pressed(unsigned char key, unsigned char morifier);
  bool notify_resize(unsigned int width, unsigned int height);
  bool notify_invalidate();
  bool notify_update();
  bool notify_draw(Frame *frame);
};

#endif  // SRC_EVENT_LOOP_H_
