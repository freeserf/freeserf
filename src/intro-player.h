/*
 * intro-player.h - Common intro playback protocol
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

#ifndef SRC_INTRO_PLAYER_H_
#define SRC_INTRO_PLAYER_H_

#include <cstdint>
#include <vector>

#include "src/buffer.h"

// A fresh playback session supplied by a data source. It owns its decoded
// resources and never accesses the display, audio device, or wall clock.
class IntroPlayer {
 public:
  struct Sound {
    enum Type { Play, StopAll };
    Type type;
    uint64_t id;
    PBuffer data;  // WAV data for Play; empty for StopAll.
    int channel;
    float volume;  // Linear gain, 0..1.
    int loops;  // Additional repetitions; -1 repeats indefinitely.

    Sound() : type(StopAll), id(0), channel(0), volume(0), loops(0) {}
    Sound(uint64_t id, PBuffer data, int channel, float volume, int loops)
      : type(Play), id(id), data(data), channel(channel), volume(volume),
        loops(loops) {}
  };

  virtual ~IntroPlayer() {}
  virtual void start(unsigned int now) = 0;
  virtual void update(unsigned int now) = 0;
  virtual void skip() = 0;
  virtual bool is_done() const = 0;
  virtual int get_width() const = 0;
  virtual int get_height() const = 0;
  // Pixels are ARGB, in row order. Both originals were displayed at 4:3.
  virtual const std::vector<uint32_t>& get_pixels() const = 0;
  virtual PBuffer get_music() const = 0;
  // Events remain pending until acknowledged, in playback order.
  virtual const std::vector<Sound>& get_sounds() const = 0;
  virtual void clear_sounds() = 0;
};

#endif  // SRC_INTRO_PLAYER_H_
