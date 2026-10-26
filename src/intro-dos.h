/*
 * intro-dos.h - DOS intro resources and playback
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

#ifndef SRC_INTRO_DOS_H_
#define SRC_INTRO_DOS_H_

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "src/intro-player.h"

class IntroDOS : public IntroPlayer {
 public:
  /* An image of a PA file: raw pixels (block files) or rows of runs
     (cookie file); x and y are added when it is drawn. */
  class Image {
   public:
    int width;
    int height;
    int x;
    int y;
    bool rle;
    std::vector<uint8_t> data;

    Image() : width(0), height(0), x(0), y(0), rle(false) {}
  };
  typedef std::vector<Image> Images;

  /* Indexed pixels. */
  class Bitmap {
   public:
    int width;
    int height;
    std::vector<uint8_t> pixels;

    Bitmap(int _width, int _height)
      : width(_width), height(_height),
        pixels(static_cast<size_t>(_width) * _height) {}
    uint8_t *row(int y) { return &pixels[static_cast<size_t>(y) * width]; }
  };

  /* A rectangle of a bitmap that images are drawn into, clipped to it. */
  class View {
   public:
    Bitmap *bitmap;
    int x;
    int y;
    int x2;
    int y2;

    View(Bitmap *_bitmap, int _x, int _y, int width, int height)
      : bitmap(_bitmap), x(_x), y(_y), x2(_x + width), y2(_y + height) {}

    void draw(const Image &image, int x, int y);
  };

  class Scene;

 protected:
  typedef enum State {
    StateStart,
    StateFadeIn,
    StateDelay,
    StateFrames,
    StateFadeOut,
    StateDone
  } State;

  Images blocks[2];
  Images cookie;
  std::vector<uint8_t> sounds;
  std::vector<uint8_t> palettes[8];
  PBuffer music;

  /* Tracks of the sounds, by offset in sounds.pa and length. */
  std::map<uint64_t, PBuffer> sound_data;
  std::vector<Sound> events;

  std::unique_ptr<Scene> scene;
  int scene_index;
  State state;
  bool skip_requested;

  Bitmap screen;
  int palette;
  int fade;  /* 0 (black) .. 39 (the palette) */

  /* Time in ticks of 1/67 s, as the timer of INTRO.EXE. */
  unsigned int last_time;
  unsigned int time_rest;
  unsigned int state_time;
  int counter;

  std::vector<uint32_t> argb;

 public:
  IntroDOS();
  virtual ~IntroDOS();

  bool load(const std::string &directory);
  virtual void start(unsigned int now);
  virtual void update(unsigned int now);
  virtual void skip() { skip_requested = true; }
  virtual bool is_done() const { return state == StateDone; }
  virtual int get_width() const { return 320; }
  virtual int get_height() const { return 200; }
  virtual const std::vector<uint32_t>& get_pixels() const { return argb; }
  virtual PBuffer get_music() const { return music; }
  virtual const std::vector<Sound>& get_sounds() const { return events; }
  virtual void clear_sounds() { events.clear(); }

  /* For the scenes. */
  const Image &block(int index) const;
  const Image &cookie_image(int index) const { return cookie[index]; }
  void use_second_block() { block_index = 1; }
  /* The 320x200 pixels from offset of the bitmap become the screen. */
  void show(const Bitmap &bitmap, size_t offset = 0);
  void play_sound(int channel, unsigned int offset, unsigned int length,
                  int loops, int volume);

 protected:
  unsigned int current_time;
  int block_index;

  bool load_images(const std::string &path, bool rle, Images *images);
  void start_scene();
  void end_scene();
  unsigned int elapsed_ticks();
  void render();
};

#endif  // SRC_INTRO_DOS_H_
