/*
 * intro-amiga.h - The intro of the Amiga game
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

#ifndef SRC_INTRO_AMIGA_H_
#define SRC_INTRO_AMIGA_H_

#include <cstdint>
#include <list>
#include <map>
#include <string>
#include <vector>

#include "src/intro-player.h"

/* Resource decoder and PAL-timed player for the original Amiga intro.
   No display or audio device is required to load or advance it. */
class IntroAmiga : public IntroPlayer {
 public:
  typedef std::vector<uint8_t> Bytes;
  struct Bitmap {
    int width = 0;
    int height = 0;
    Bytes pixels;
  };

  bool load(const std::list<std::string>& paths);
  virtual void start(unsigned int now);
  virtual void update(unsigned int now);
  virtual void skip();
  virtual int get_width() const { return 320; }
  virtual int get_height() const { return 256; }
  virtual bool is_done() const { return done; }
  int get_scene() const { return scene; }
  virtual const std::vector<uint32_t>& get_pixels() const { return pixels; }
  virtual const std::vector<Sound>& get_sounds() const { return sounds; }
  virtual void clear_sounds() { sounds.clear(); }
  virtual PBuffer get_music() const;
  PBuffer get_sound(const std::string& bank, int sample) const;

  /* The two original packing formats and row-interleaved bitplanes.
     The expected size bounds allocations and validates truncated input. */
  static Bytes unpack(const Bytes& data, size_t limit);
  static Bytes unpack_picture(const Bytes& data, size_t expected);
  static void apply_delta(Bytes* target, const Bytes& delta, int row_bytes);
  static Bitmap decode_bitmap(const Bytes& data, int width, int height,
                               int planes, int row_bytes = 0);

 private:
  struct Scene {
    Bitmap background;
    std::vector<uint32_t> palette;
    bool available = false;
  };
  std::map<std::string, Bytes> files;
  std::map<std::string, std::vector<Bytes>> banks;
  std::map<std::string, Bitmap> images;
  std::vector<Scene> scenes;
  Bytes script;
  Bytes music;
  Bitmap canvas;
  std::vector<uint32_t> pixels;
  std::vector<Sound> sounds;
  int scene = 0;
  int frame = 0;
  int fade = 0;
  int phase = 0;
  int hold = 0;
  int sprite_frame = 0;
  unsigned int last_time = 0;
  unsigned int time_rest = 0;
  bool done = true;
  bool skipping = false;
  int channel_until[3]{};

  static uint16_t word(const Bytes& data, size_t offset);
  static uint32_t number(const Bytes& data, size_t offset);
  static int signed_word(const Bytes& data, size_t offset);
  static Bytes read_file(const std::list<std::string>& paths,
                         const std::string& name);
  static std::vector<Bytes> read_bank(const Bytes& data);
  void load_scene(int index, const std::string& setup,
                   const std::string& picture);
  bool next_scene();
  void tick();
  void render();
  void draw(int bank_frame, const std::string& bank, int width, int height,
             int x, int y, bool masked = false, int planes = 5);
  void blit(const Bitmap& source, int x, int y, bool transparent = false);
  const Bitmap& image(int bank_frame, const std::string& bank, int width,
                       int height, bool masked, int planes = 5);
  void scale(const Bitmap& source, int x, int bottom, int width, int height,
              int shade = 0, bool mirror = false);
  void forest();
  void knight();
  void runners();
  void dog();
  void fight();
  void caravan();
  void queue_sound(const std::string& bank, int sample, int channel,
                    int volume, int loops);
  void sound_table(size_t offset, const std::string& bank, int at);
};

#endif  // SRC_INTRO_AMIGA_H_
