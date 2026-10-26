/*
 * intro.h - Intro screen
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

#ifndef SRC_INTRO_H_
#define SRC_INTRO_H_

#include <cstdint>
#include <map>

#include "src/audio.h"
#include "src/data.h"
#include "src/gui.h"

class Frame;

// Displays the playback protocol supplied by the active data source.
class Intro : public GuiObject {
 protected:
  Data::PIntro player;
  Frame *canvas;
  std::map<uint64_t, Audio::PTrack> sound_tracks;
  Audio::PTrack music_track;

 public:
  Intro();
  virtual ~Intro();
  bool load();
  void start();
  void update();
  bool is_done() const { return !player || player->is_done(); }
  virtual void invalidate();

 protected:
  void play_sounds();
  virtual void internal_draw();
  virtual bool handle_click_left(int x, int y);
  virtual bool handle_click_right(int x, int y);
  virtual bool handle_dbl_click(int x, int y, Event::Button button);
  virtual bool handle_key_pressed(char key, int modifier);
};

#endif  // SRC_INTRO_H_
