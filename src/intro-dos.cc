/*
 * intro-dos.cc - DOS intro resources and playback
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

#include "src/intro-dos.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "src/debug.h"
#include "src/log.h"
#include "src/pcm2wav.h"
#include "src/tpwm.h"
#include "src/xmi2mid.h"

/* Each PA file has 150 entries. */
static const size_t kEntries = 150;

/* The screen of the intro. */
static const int kWidth = 320;
static const int kHeight = 200;

/* The timer of INTRO.EXE (67 ticks a second), the fades step on the
   vertical retrace (70 a second) in 40 steps. */
static const unsigned int kTicksPerSecond = 67;
static const unsigned int kRetracesPerSecond = 70;
static const int kFadeSteps = 40;

/* sounds.pa: 6-bit samples at 8000 Hz (Sound Blaster time constant
   0x83). The 4 channels are mixed into 8 bits, so that one is at most a
   quarter of the full scale. */
static const size_t kSoundRate = 8000;
static const float kChannelScale = 0.25f;

/* Reads little endian values of the unpacked files, throwing at the end. */
class Reader {
 protected:
  PBuffer buffer;
  const uint8_t *data;
  size_t size;
  size_t pos;

 public:
  explicit Reader(PBuffer _buffer)
    : buffer(_buffer)
    , data(reinterpret_cast<const uint8_t*>(_buffer->get_data()))
    , size(_buffer->get_size())
    , pos(0) {}

  const uint8_t *take(size_t count) {
    if (count > size - pos) {
      throw ExceptionFreeserf("IntroDOS data is truncated");
    }
    const uint8_t *result = data + pos;
    pos += count;
    return result;
  }
  uint16_t u16() {
    const uint8_t *p = take(2);
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
  }
  uint32_t u32() {
    const uint8_t *p = take(4);
    return static_cast<uint32_t>(p[0] | (p[1] << 8) | (p[2] << 16)) |
           (static_cast<uint32_t>(p[3]) << 24);
  }
};

/* A file of the intro next to the DOS data, upper or lower case, unpacked
   (all the files are packed with TPWM). */
static PBuffer
load_file(const std::string &dir, std::string name) {
  std::string lower = name;
  std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
  for (const std::string &file_name : {name, lower}) {
    PBuffer data;
    try {
      data = std::make_shared<Buffer>(dir + '/' + file_name);
    } catch (...) {
      continue;
    }
    if (UnpackerTPWM::is_packed(data)) {
      UnpackerTPWM unpacker(data);
      data = unpacker.convert();
    }
    return data;
  }
  return nullptr;
}

/* Draws an image: x and y of the image and of the view are added, the
   drawing is clipped to the view. Raw images are copied whole (colour 0
   too), images of runs only where the runs are (RawImage_draw @0x1a09c,
   RleImage_draw @0x1a2d6). */
void
IntroDOS::View::draw(const Image &image, int dx, int dy) {
  int left = dx + image.x + x;
  int top = dy + image.y + y;
  const uint8_t *src = image.data.data();
  for (int row = 0; row < image.height; row++) {
    int py = top + row;
    bool visible = (py >= y) && (py < y2);
    uint8_t *dest = visible ? bitmap->row(py) : nullptr;
    if (!image.rle) {
      if (visible) {
        for (int col = 0; col < image.width; col++) {
          int px = left + col;
          if (px >= x && px < x2) {
            dest[px] = src[col];
          }
        }
      }
      src += image.width;
      continue;
    }
    /* Runs: skip, count, pixels; a count of 0 ends the row. */
    int px = left;
    while (true) {
      int skip = src[0] | (src[1] << 8);
      int count = src[2] | (src[3] << 8);
      src += 4;
      px += skip;
      if (count == 0) {
        break;
      }
      if (visible) {
        for (int i = 0; i < count; i++) {
          if (px + i >= x && px + i < x2) {
            dest[px + i] = src[i];
          }
        }
      }
      src += count;
      px += count;
    }
  }
}

/* The scenes of INTRO.EXE (intro_main @0x127c0 plays them in order). The
   numbers are frames; a frame comes every `ticks` ticks of the timer. */
class IntroDOS::Scene {
 public:
  IntroDOS *intro;
  int palette;
  int ticks;
  int delay;  /* Ticks before the first frame, else `ticks`. */

  Scene(IntroDOS *_intro, int _palette, int _ticks, int _delay = 0)
    : intro(_intro), palette(_palette), ticks(_ticks), delay(_delay) {}
  virtual ~Scene() {}

  /* Before the fade in: the first picture. */
  virtual void start() = 0;
  /* After the fade in. */
  virtual void started() {}
  /* A frame; false after the last one. */
  virtual bool frame() = 0;
  /* Before and after the fade out. */
  virtual void end() {}
  virtual void finished() {}

 protected:
  const Image &block(int index) const { return intro->block(index); }
  const Image &cookie(int index) const { return intro->cookie_image(index); }
  void sound(int channel, unsigned int offset, unsigned int length,
             int loops, int volume) {
    intro->play_sound(channel, offset, length, loops, volume);
  }
};

/* The knight of block 120..125 (80x152) drawn into an own bitmap and from
   there scaled to `height` lines and height * 80 / 152 columns, bottom
   centred at (x, bottom), adding `shade` to the colours (darker colours
   for 0xc0). Scenes 2 and 6. */
static void
draw_scaled(IntroDOS::Bitmap *knight, IntroDOS::Bitmap *back, int x, int bottom,
            unsigned int height, uint8_t shade) {
  unsigned int width = height * 80 / 152;
  int dest_row = bottom * kWidth + x + static_cast<int>((80 - width) >> 1);
  int error_y = 0x4c;
  for (int row = 151; row >= 0; row--) {
    error_y -= static_cast<int>(height);
    if (error_y < 0) {
      error_y += 152;
      int error_x = 0x28;
      int dest = dest_row;
      const uint8_t *src = knight->row(row);
      for (int col = 0; col < 80; col++) {
        error_x -= static_cast<int>(width);
        if (error_x < 0) {
          error_x += 80;
          if (src[col] != 0 && dest >= 0 &&
              dest < static_cast<int>(back->pixels.size())) {
            back->pixels[dest] = static_cast<uint8_t>(src[col] + shade);
          }
          dest++;
        }
      }
      dest_row -= kWidth;
    }
  }
}

/* Heights of the waves in scene 1 (0x3106c). */
static const int scene1_heights[] = {
  41, 41, 42, 42, 43, 43, 44, 44, 45, 45, 46, 46, 46, 47, 47, 48, 48, 49,
  49, 50, 50, 51, 51, 52, 52, 52, 53, 53, 53, 54, 54, 54, 55, 55, 55, 56,
  56, 56, 57, 57, 57, 58, 58, 58, 59, 59, 59, 60, 60, 60, 61, 61, 61, 62,
  62, 62, 62, 62, 62, 62, 63, 63, 63, 63, 63, 63, 63, 64, 64, 64, 64, 64,
  64, 64, 65, 65, 65, 65, 65, 65, 65 };

static int
scene1_height(int index) {
  const int count = sizeof(scene1_heights) / sizeof(scene1_heights[0]);
  return (index < count) ? scene1_heights[index] : 66;
}

/* 1. The landscape of block 0 and 1 (320x512), scrolled down a line a
   frame (scene1_scroll @0x10380); sprites every 4th frame. */
class Scene1 : public IntroDOS::Scene {
 protected:
  IntroDOS::Bitmap back;
  IntroDOS::View full;
  IntroDOS::View clip;
  int frame_index;
  int scroll;
  bool flags[8];

 public:
  explicit Scene1(IntroDOS *intro)
    : Scene(intro, 0, 2, 150)
    , back(kWidth, 512)
    , full(&back, 0, 0, kWidth, 512)
    , clip(&back, 2, 2, 316, 508)
    , frame_index(0)
    , scroll(0) {
    std::fill(flags, flags + 8, false);
    flags[0] = true;
  }

  virtual void start() {
    full.draw(block(0), 0, 0);
    full.draw(block(1), 0, 256);
    intro->show(back);
  }

  virtual void started() {
    sound(0, 0, 0x3f00, 999, 20);
    sound(2, 0x28c00, 0x5200, 999, 40);
  }

  virtual bool frame() {
    scroll += kWidth;
    if (scroll > 0x184c0) {
      scroll = 0x18600;
    }
    intro->show(back, scroll);

    if ((frame_index & 3) == 0) {
      draw_sprites(frame_index >> 2);
    }
    return frame_index++ != 0x226;
  }

 protected:
  /* flags: 0 the boy (84), 1 the boy turns (84..87), 2 the boy (87),
     3 a bird (115..120), 4 a bird (88..94), 5 a walk (95..114),
     6 a walk back (114..96), 7 a bird (88..94). */
  void draw_sprites(int k) {
    full.draw(block(8), 0, 298);

    if (k == 10) sound(1, 0x4600, 0x700, 2, 20);
    if (k == 30) sound(1, 0x4900, 0x300, 3, 30);
    if (k == 50) sound(1, 0x4e00, 0x500, 2, 25);
    if (k == 70) sound(1, 0, 0x3f36, 1, 30);
    if (k == 90) sound(1, 0x4900, 0x300, 3, 30);
    if (k == 110) sound(1, 0x4600, 0x700, 2, 25);
    if (k == 35) {
      flags[3] = true;
      sound(3, 0x23d00, 0x2400, 999, 60);
    }
    if (k == 77) flags[4] = true;
    if (k == 91) {
      flags[4] = false;
      flags[5] = true;
      flags[0] = false;
      flags[1] = true;
    }
    if (k == 94) {
      flags[1] = false;
      flags[2] = true;
    }
    if (k == 111) {
      flags[5] = false;
      flags[6] = true;
    }
    if (k == 121) {
      flags[6] = false;
      flags[7] = true;
    }
    if (k == 142) flags[7] = false;

    clip.draw(block(20 + (k & 7)), 0, 400);
    if (flags[0]) clip.draw(cookie(84), 17, 416);
    if (flags[1]) clip.draw(cookie(84 + ((k - 91) & 3)), 17, 416);
    if (flags[2]) clip.draw(cookie(87), 17, 416);
    if (flags[3]) {
      clip.draw(cookie(115 + k % 6), 0xe4 - 2 * k,
                scene1_height(2 * k - 70) * 2 + 0x101);
    }
    if (flags[4]) {
      int q = (k - 77) / 7;
      clip.draw(cookie(88 + k % 7), 0x96 - q * 0x26, q * 4 + 0x1d1);
    }
    if (flags[5]) clip.draw(cookie(95 + (k - 91) % 20), 0x70, 0x1ca);
    if (flags[6]) clip.draw(cookie(114 - 2 * ((k - 111) % 20)), 0x70, 0x1ca);
    if (flags[7]) {
      int q = (k - 121) / 7;
      clip.draw(cookie(88 + (k - 121) % 7),
                0x96 - (q + 2) * 0x26 + 3 * (k - 121),
                q * 4 + 0x1d9 + 2 * k - 0xf2);
    }
    clip.draw(cookie(59), 0, 468);
  }
};

/* 2. The knight comes closer and goes away again, scaled
   (scene2_knight @0x10a80). */
class Scene2 : public IntroDOS::Scene {
 protected:
  IntroDOS::Bitmap back;
  IntroDOS::Bitmap knight;
  IntroDOS::View full;
  IntroDOS::View knight_view;
  int frame_index;
  unsigned int height;
  int x;
  int bottom;
  uint8_t shade;

 public:
  explicit Scene2(IntroDOS *intro)
    : Scene(intro, 1, 9)
    , back(kWidth, kHeight)
    , knight(80, 152)
    , full(&back, 0, 0, kWidth, kHeight)
    , knight_view(&knight, 0, 0, 80, 152)
    , frame_index(0)
    , height(152)
    , x(0x6a)
    , bottom(0xc7)
    , shade(0xc0) {}

  virtual void start() {
    full.draw(block(2), 0, 0);
    knight_view.draw(block(120), 0, 0);
    for (int row = 0; row < 152; row++) {
      uint8_t *dest = back.row(bottom - 152 + row) + x;
      const uint8_t *src = knight.row(row);
      for (int col = 0; col < 80; col++) {
        if (src[col] != 0) {
          dest[col] = static_cast<uint8_t>(src[col] + shade);
        }
      }
    }
    intro->show(back);
    sound(2, 0x4900, 0x300, 1, 30);
    sound(3, 0x4600, 0x700, 2, 25);
  }

  virtual void started() {
    sound(3, 0x21b00, 0x2200, 999, 50);
  }

  virtual bool frame() {
    int f = frame_index;
    if (f == 10) sound(1, 0x4600, 0x700, 2, 20);
    if (f == 30) sound(1, 0x4900, 0x300, 3, 30);
    if (f == 50) sound(1, 0x4e00, 0x500, 1, 25);
    if (f == 60) sound(3, 0x21b00, 0x2200, 999, 40);
    if (f == 70) sound(1, 0, 0x3f36, 3, 30);
    if (f == 90) sound(1, 0x4900, 0x300, 1, 30);
    if (f == 110) sound(1, 0x4600, 0x700, 2, 25);

    full.draw(block(2), 0, 0);
    full.draw(block(72 + f % 20), 174, 38);
    full.draw(block(92 + (f & 7)), 109, 96);
    full.draw(block(100 + (f & 7)), 169, 91);
    knight_view.draw(block(120 + f % 6), 0, 0);
    draw_scaled(&knight, &back, x, bottom, height, shade);

    if (f == 25) shade = 0;
    if (f < 44) {
      bottom--;
    } else if (f < 70) {
      bottom++;
    }
    if (f >= 70 && (f & 1) == 0) bottom--;
    if (f > 44) full.draw(cookie(68), 100, 154);
    if (!(f > 100 && (f & 1) == 0)) height--;

    intro->show(back);
    return frame_index++ != 0x6e;
  }
};

/* 3. The runners and the dog (scene3_runners @0x110b0); x in 1/100
   pixels (tables 0x31568, 0x31580, 0x31598). */
class Scene3 : public IntroDOS::Scene {
 protected:
  IntroDOS::Bitmap back;
  IntroDOS::View full;
  IntroDOS::View clip;
  int frame_index;
  int x[6];
  int y[6];
  int dx[6];
  bool door;
  bool window;

 public:
  explicit Scene3(IntroDOS *intro)
    : Scene(intro, 2, 7, 100)
    , back(kWidth, kHeight)
    , full(&back, 0, 0, kWidth, kHeight)
    , clip(&back, 2, 2, 316, 196)
    , frame_index(0)
    , x{-7000, -16000, -30000, -21500, -28000, 80000}
    , y{80, 90, 75, 100, 115, 5}
    , dx{426, 504, 542, 452, 416, -300}
    , door(true)
    , window(false) {}

  virtual void start() {
    full.draw(block(3), 0, 0);
    clip.draw(block(60), 69, 68);
    intro->show(back);
    sound(3, 0x4600, 0x700, 2, 20);
  }

  virtual bool frame() {
    int f = frame_index;
    if (f == 0) sound(2, 0x9c00, 0x2200, 1, 60);
    if (f == 4) sound(3, 0xbe00, 0x6800, 2, 55);
    if (f == 12) sound(1, 0x4600, 0x700, 2, 20);
    if (f == 20) sound(2, 0x12600, 0x9300, 2, 50);
    if (f == 30) sound(1, 0x4900, 0x300, 3, 30);
    if (f == 50) sound(1, 0x4e00, 0x500, 1, 25);
    if (f == 51) sound(3, 0x12600, 0x9300, 2, 55);
    if (f == 70) sound(1, 0, 0x3f36, 3, 30);
    if (f == 90) sound(1, 0x4900, 0x300, 1, 30);
    if (f == 110) sound(1, 0x4600, 0x700, 2, 25);
    if (f == 54) sound(2, 0x1b900, 0x700, 2, 40);
    if (f == 64) sound(2, 0x1c000, 0x600, 2, 40);
    if (f == 74) sound(2, 0x1c600, 0x600, 2, 40);
    if (f == 84) sound(2, 0x1c000, 0x600, 2, 40);
    if (f == 94) sound(2, 0x1b900, 0x700, 2, 40);
    if (f == 104) sound(2, 0x1c000, 0x600, 2, 40);
    if (f == 114) sound(2, 0x1c600, 0x600, 2, 40);
    if (f == 124) sound(2, 0x1c000, 0x600, 2, 40);
    if (f == 134) sound(2, 0x1c000, 0x600, 2, 40);
    if (f == 140) sound(2, 0x21b00, 0x2200, 999, 52);
    if (f == 185) sound(3, 0x20500, 0x1600, 1, 60);
    if (f == 206) sound(3, 0x1cc00, 0x300, 1, 60);
    if (f == 208) sound(3, 0x1cf00, 0x700, 1, 60);
    if (f == 10) door = false;
    if (f == 180) window = true;
    if (f == 210) window = false;

    full.draw(block(3), 0, 0);
    if (window) clip.draw(block(30 + f % 30), 157, 49);
    if (door) clip.draw(block(60 + f % 12), 69, 68);
    for (int i = 0; i < 5; i++) {
      clip.draw(cookie(f % 10 + 10 * i), x[i] / 100, y[i]);
      x[i] += dx[i];
    }
    clip.draw(cookie(78 + f % 6), x[5] / 100, y[5]);
    x[5] += dx[5];
    clip.draw(cookie(58), 0, 149);

    intro->show(back);
    return frame_index++ != 0xf0;
  }

  virtual void end() {
    sound(0, 0x1d600, 0x2f00, 1, 0);
    sound(2, 0x21b00, 0x2200, 1, 0);
  }
};

/* 4. Scene4 @0x117c0 (block2.pa from here on); the dog drawn into a small
   bitmap is copied mirrored and darker. */
class Scene4 : public IntroDOS::Scene {
 protected:
  IntroDOS::Bitmap back;
  IntroDOS::Bitmap small;
  IntroDOS::View full;
  IntroDOS::View clip;
  IntroDOS::View small_view;
  int frame_index;
  int dog_x;
  int dog_y;

 public:
  explicit Scene4(IntroDOS *intro)
    : Scene(intro, 3, 8)
    , back(kWidth, kHeight)
    , small(150, 190)
    , full(&back, 0, 0, kWidth, kHeight)
    , clip(&back, 2, 2, 316, 196)
    , small_view(&small, 0, 0, 150, 190)
    , frame_index(0)
    , dog_x(40)
    , dog_y(-45) {}

  virtual void start() {
    intro->use_second_block();
    full.draw(block(4), 0, 0);
    clip.draw(cookie(50), 171, -20);
    intro->show(back);
  }

  virtual void started() {
    sound(2, 0x21b00, 0x2200, 999, 52);
    sound(0, 0x1d600, 0x2f00, 999, 52);
  }

  virtual bool frame() {
    int f = frame_index;
    int phase = f & 7;
    if (phase == 3) sound(1, 0x2de00, 0x1300, 1, 62);

    full.draw(block(4), 0, 0);
    clip.draw(block(128 + phase), -2, 22);
    if (phase > 2) clip.draw(cookie(126 + phase), 157, 160);
    clip.draw(cookie(50 + phase), 171, -20);

    for (int row = 0; row < 42; row++) {
      std::fill(small.row(row), small.row(row) + 40, 0);
    }
    dog_x -= 2;
    small_view.draw(cookie(78 + f % 6), dog_x, dog_y);
    for (int row = 0; row < 42; row++) {
      uint8_t *dest = back.row(52 + row) + 81;
      const uint8_t *src = small.row(row);
      for (int col = 0; col < 40; col++) {
        if (src[col] != 0) {
          *(dest - col) = static_cast<uint8_t>(src[col] + 0xc0);
        }
      }
    }
    clip.draw(cookie(127), 40, 50);

    intro->show(back);
    return frame_index++ != 0x5a;
  }

  virtual void end() {
    sound(0, 0x1d600, 0x2f00, 1, 0);
    sound(2, 0x21b00, 0x2200, 1, 0);
  }
};

/* Heights of the path in scene 5 (0x315b0). */
static const int scene5_path[] = {
  157, 157, 157, 157, 157, 157, 157, 157, 157, 157, 157, 157, 157, 158,
  158, 158, 158, 158, 158, 158, 158, 158, 158, 158, 158, 158, 158, 158,
  158, 158, 158, 158, 158, 158, 158, 158, 157, 157, 157, 157, 157, 157,
  157, 157, 157, 157, 157, 157, 157, 157, 157, 157, 157, 157, 157, 157,
  157, 157, 157, 157, 157, 157, 157, 156, 156, 156, 156, 156, 156, 156,
  156, 156, 156, 156, 156, 156, 156, 156, 155, 155, 155, 155, 155, 155,
  155, 155, 155, 155, 155, 155, 154, 154, 154, 154, 154, 154, 154, 154,
  154, 154, 153, 153, 153, 153, 153, 153, 153, 153, 153, 152, 152, 152,
  152, 152, 152, 152, 152, 151, 151, 151, 151, 151, 151, 151, 151, 150,
  150, 150, 150, 150, 150, 149, 149, 149, 149, 149, 149, 148, 148, 148,
  148, 148, 147, 147, 147, 147, 147, 146, 146, 146, 146, 145, 145, 145,
  144, 144, 143, 143, 142, 142, 141, 141, 141, 140, 140, 139, 139, 139,
  138, 138, 138, 137, 137, 136, 136, 136, 135, 135, 134, 134, 134, 133,
  133, 132, 132, 132, 132, 132, 132, 131, 131, 131, 131, 131, 131, 130,
  130, 130, 130, 130, 130, 130, 130, 129, 129, 129, 129, 129, 129, 128,
  128, 128, 128, 127, 127, 127, 127, 127, 127, 126, 126, 126, 126, 125,
  125, 125, 125, 125, 125, 124, 124, 124, 124, 124, 124, 123, 123, 123,
  123, 122, 122, 122, 122, 121, 121, 121, 121, 120, 120, 120, 120, 120,
  120, 119, 119, 119, 119, 118, 118, 118, 118, 118, 118, 117, 117, 117,
  117 };

static int
scene5_height(int index) {
  const int count = sizeof(scene5_path) / sizeof(scene5_path[0]);
  return scene5_path[std::min(std::max(index, 0), count - 1)];
}

/* 5. A serf walks the path, stops, then goes on (scene5_path @0x11c50). */
class Scene5 : public IntroDOS::Scene {
 protected:
  IntroDOS::Bitmap back;
  IntroDOS::View full;
  IntroDOS::View clip;
  int frame_index;
  int x;
  int path;
  bool walk;
  bool stand;
  bool look;
  bool looked;

 public:
  explicit Scene5(IntroDOS *intro)
    : Scene(intro, 4, 7)
    , back(kWidth, kHeight)
    , full(&back, 0, 0, kWidth, kHeight)
    , clip(&back, 2, 2, 316, 196)
    , frame_index(40)
    , x(280)
    , path(40)
    , walk(true)
    , stand(false)
    , look(false)
    , looked(false) {}

  virtual void start() {
    full.draw(block(5), 0, 0);
    clip.draw(cookie(121 + frame_index % 6), x, scene5_height(path) - 26);
    path++;
    x--;
    intro->show(back);
  }

  virtual void started() {
    sound(0, 0, 0x3f00, 999, 15);
    sound(2, 0x21b00, 0x2200, 999, 52);
    sound(3, 0x28c00, 0x5200, 999, 30);
  }

  virtual bool frame() {
    int f = frame_index;
    if (f == 174) {
      walk = false;
      stand = true;
      sound(2, 0x26100, 0x2b00, 1, 60);
    }
    if (f == 184) look = true;
    if (f == 192) {
      looked = true;
      look = false;
      sound(2, 0x8f00, 0xd00, 1, 62);
    }
    if (f == 197) {
      stand = false;
      walk = true;
      sound(2, 0x21b00, 0x2200, 999, 52);
    }

    full.draw(block(5), 0, 0);
    clip.draw(cookie(70 + (f & 3)), 103, 36);
    clip.draw(cookie(74 + (f & 3)), 54, 125);
    if (look) clip.draw(cookie(60 + ((f - 184) & 7)), 72, 63);
    if (looked) clip.draw(cookie(67), 72, 63);
    if (walk) {
      clip.draw(cookie(121 + f % 6), x, scene5_height(path) - 26);
      path++;
      x--;
    }
    if (stand) clip.draw(cookie(126), x, scene5_height(path) - 26);

    intro->show(back);
    return frame_index++ != 0xe6;
  }

  virtual void end() {
    sound(2, 0x21b00, 0x2200, 1, 0);
  }
};

/* 6. The knight goes away, scaled (scene6_knight @0x12130). */
class Scene6 : public IntroDOS::Scene {
 protected:
  IntroDOS::Bitmap back;
  IntroDOS::Bitmap knight;
  IntroDOS::View full;
  IntroDOS::View knight_view;
  int frame_index;
  unsigned int height;
  int x;
  int bottom;
  uint8_t shade;

 public:
  explicit Scene6(IntroDOS *intro)
    : Scene(intro, 5, 9)
    , back(kWidth, kHeight)
    , knight(80, 152)
    , full(&back, 0, 0, kWidth, kHeight)
    , knight_view(&knight, 0, 0, 80, 152)
    , frame_index(0)
    , height(152)
    , x(0x7b)
    , bottom(0xb4)
    , shade(0) {}

  virtual void start() {
    full.draw(block(6), 0, 0);
    full.draw(cookie(128), 123, 28);
    intro->show(back);
  }

  virtual void started() {
    sound(2, 0x21b00, 0x2200, 999, 60);
  }

  virtual bool frame() {
    int f = frame_index;
    full.draw(block(6), 0, 0);
    full.draw(block(108 + f % 6), 0, 162);
    full.draw(block(114 + f % 6), 272, 150);
    if (f == 50) sound(2, 0x21b00, 0x2200, 1, 0);
    if (f == 70) sound(2, 0x21b00, 0x2200, 99, 40);

    if (f <= 50 || f >= 70) {
      knight_view.draw(block(120 + f % 6), 0, 0);
      if (f < 50) bottom--;
      if (f >= 50 && (f & 7) == 0) bottom--;
      if (!(f > 70 && (f & 3) == 0)) height--;
    } else {
      knight_view.draw(block(120), 0, 0);
    }
    draw_scaled(&knight, &back, x, bottom, height, shade);
    if (f == 46) shade = 0xc0;
    if (f == 95) shade = 0;

    intro->show(back);
    return frame_index++ != 0x69;
  }

  virtual void finished() {
    for (int channel = 0; channel < 4; channel++) {
      sound(channel, 0x21b00, 0x2200, 1, 0);
    }
  }
};

/* 7. The last picture (scene7_still @0x12670). */
class Scene7 : public IntroDOS::Scene {
 protected:
  IntroDOS::Bitmap back;
  int frame_index;

 public:
  explicit Scene7(IntroDOS *intro)
    : Scene(intro, 7, 7)
    , back(kWidth, kHeight)
    , frame_index(0) {}

  virtual void start() {
    IntroDOS::View full(&back, 0, 0, kWidth, kHeight);
    full.draw(block(9), 0, 0);
    intro->show(back);
  }

  virtual bool frame() {
    return frame_index++ != 100;
  }
};

IntroDOS::IntroDOS()
  : scene_index(0)
  , state(StateDone)
  , skip_requested(false)
  , screen(kWidth, kHeight)
  , palette(0)
  , fade(0)
  , last_time(0)
  , time_rest(0)
  , state_time(0)
  , counter(0)
  , argb(static_cast<size_t>(kWidth) * kHeight)
  , current_time(0)
  , block_index(0) {
}

IntroDOS::~IntroDOS() = default;

bool
IntroDOS::load_images(const std::string &dir, bool rle, Images *images) {
  PBuffer data = load_file(dir, (images == &cookie) ? "COOKIE.PA" :
                                (images == &blocks[0]) ? "BLOCK1.PA" :
                                                         "BLOCK2.PA");
  if (!data) {
    return false;
  }
  Reader reader(data);
  if (reader.u32() != kEntries) {
    throw ExceptionFreeserf("Intro images: wrong number of entries");
  }
  images->assign(kEntries, Image());
  for (size_t i = 0; i < kEntries; i++) {
    uint16_t type = reader.u16();
    if (type == 0) {
      continue;
    }
    if (type != 1) {
      throw ExceptionFreeserf("Intro images: unknown entry");
    }
    Image &image = (*images)[i];
    image.width = static_cast<int>(reader.u32());
    image.height = static_cast<int>(reader.u32());
    image.x = static_cast<int32_t>(reader.u32());
    image.y = static_cast<int32_t>(reader.u32());
    image.rle = rle;
    if (image.width < 0 || image.width > 640 ||
        image.height < 0 || image.height > 512) {
      throw ExceptionFreeserf("Intro images: wrong size");
    }
    size_t size = rle ? reader.u32() :
                        static_cast<size_t>(image.width) * image.height;
    const uint8_t *pixels = reader.take(size);
    image.data.assign(pixels, pixels + size);
    if (rle) {
      /* The rows must end inside the data (View::draw does not check). */
      size_t pos = 0;
      for (int row = 0; row < image.height; row++) {
        while (true) {
          if (pos + 4 > size) {
            throw ExceptionFreeserf("Intro images: wrong runs");
          }
          size_t count = image.data[pos + 2] | (image.data[pos + 3] << 8);
          pos += 4 + count;
          if (count == 0) {
            break;
          }
        }
      }
      if (pos > size) {
        throw ExceptionFreeserf("Intro images: wrong runs");
      }
    }
  }
  return true;
}

bool
IntroDOS::load(const std::string &dir) {
  try {
    if (!load_images(dir, false, &blocks[0]) ||
        !load_images(dir, false, &blocks[1]) ||
        !load_images(dir, true, &cookie)) {
      Log::Info["intro"] << "No intro in " << dir;
      return false;
    }
    PBuffer sound_data = load_file(dir, "SOUNDS.PA");
    if (sound_data) {
      const uint8_t *begin =
        reinterpret_cast<const uint8_t*>(sound_data->get_data());
      sounds.assign(begin, begin + sound_data->get_size());
    }
    for (int i = 0; i < 8; i++) {
      PBuffer pal = load_file(dir, std::to_string(i) + ".PAL");
      if (!pal) {
        if (i == 6) continue;  /* Not used. */
        Log::Info["intro"] << "No palette " << i << " of the intro";
        return false;
      }
      /* First colour, number of colours, then 6 bit RGB. */
      Reader reader(pal);
      unsigned int first = reader.u16();
      unsigned int count = reader.u16();
      if (first + count > 256) {
        throw ExceptionFreeserf("Intro palette: wrong colours");
      }
      palettes[i].assign(768, 0);
      const uint8_t *rgb = reader.take(count * 3);
      std::copy(rgb, rgb + count * 3, palettes[i].begin() + first * 3);
    }
    /* The AdLib music is in General MIDI, the MPU one is for the MT-32. */
    for (const char *name : {"ADLINTRO.XMI", "MPUINTRO.XMI"}) {
      PBuffer xmi = load_file(dir, name);
      if (xmi) {
        ConvertorXMI2MID convertor(xmi);
        music = convertor.convert();
        break;
      }
    }
  } catch (ExceptionFreeserf &e) {
    Log::Warn["intro"] << "Could not load the intro: " << e.what();
    return false;
  }

  Log::Info["intro"] << "Intro found in " << dir;
  return true;
}

const IntroDOS::Image &
IntroDOS::block(int index) const {
  return blocks[block_index][index];
}

void
IntroDOS::start(unsigned int now) {
  current_time = now;
  events.clear();
  events.push_back(Sound());
  scene_index = 0;
  skip_requested = false;
  state = StateStart;
  last_time = current_time;
  update(now);
}

void
IntroDOS::show(const Bitmap &bitmap, size_t offset) {
  const size_t size = static_cast<size_t>(kWidth) * kHeight;
  if (offset + size <= bitmap.pixels.size()) {
    std::copy(bitmap.pixels.begin() + offset,
              bitmap.pixels.begin() + offset + size, screen.pixels.begin());
  }
}

void
IntroDOS::play_sound(int channel, unsigned int offset, unsigned int length,
                  int loops, int volume) {
  /* Whole pages of 256 samples, as the mixer plays them. */
  length &= ~0xffu;
  if (length == 0 || offset + length > sounds.size()) {
    return;
  }
  uint64_t key = (static_cast<uint64_t>(offset) << 32) | length;
  PBuffer &track = sound_data[key];
  if (!track) {
    PMutableBuffer pcm =
      std::make_shared<MutableBuffer>(length * 2, Buffer::EndianessLittle);
    for (unsigned int i = 0; i < length; i++) {
      int sample = (sounds[offset + i] & 0x3f) - 32;
      pcm->push<int16_t>(static_cast<int16_t>(sample * 1024));
    }
    ConvertorPCM2WAV convertor(pcm, 1, kSoundRate);
    track = convertor.convert();
    if (!track) {
      return;
    }
  }
  /* 999 plays are for ever. */
  int more = (loops >= 999) ? -1 : std::max(loops - 1, 0);
  events.push_back(Sound(key, track, channel,
                          kChannelScale * volume / 63.f, more));
}

unsigned int
IntroDOS::elapsed_ticks() {
  unsigned int now = current_time;
  time_rest += (now - last_time) * kTicksPerSecond;
  last_time = now;
  unsigned int ticks = time_rest / 1000;
  time_rest %= 1000;
  return ticks;
}

void
IntroDOS::start_scene() {
  switch (scene_index) {
    case 0: scene.reset(new Scene1(this)); break;
    case 1: scene.reset(new Scene2(this)); break;
    case 2: scene.reset(new Scene3(this)); break;
    case 3: scene.reset(new Scene4(this)); break;
    case 4: scene.reset(new Scene5(this)); break;
    case 5: scene.reset(new Scene6(this)); break;
    case 6: scene.reset(new Scene7(this)); break;
    default:
      scene.reset();
      state = StateDone;
      return;
  }
  palette = scene->palette;
  fade = 0;
  scene->start();
  state = StateFadeIn;
  state_time = current_time;
}

void
IntroDOS::end_scene() {
  scene->end();
  state = StateFadeOut;
  state_time = current_time;
}

void
IntroDOS::update(unsigned int now) {
  current_time = now;
  int steps = static_cast<int>((now - state_time) * kRetracesPerSecond / 1000);

  switch (state) {
    case StateStart:
      start_scene();
      break;
    case StateFadeIn:
      fade = std::min(steps, kFadeSteps - 1);
      if (steps >= kFadeSteps) {
        scene->started();
        elapsed_ticks();
        time_rest = 0;
        counter = (scene->delay != 0) ? scene->delay : scene->ticks;
        state = (scene->delay != 0) ? StateDelay : StateFrames;
      }
      break;
    case StateDelay:
      counter -= static_cast<int>(elapsed_ticks());
      if (counter < 1) {
        counter = scene->ticks;
        state = StateFrames;
      }
      if (skip_requested) {
        end_scene();
      }
      break;
    case StateFrames: {
      unsigned int ticks = elapsed_ticks();
      for (unsigned int i = 0; i < ticks; i++) {
        if (--counter >= 1) {
          continue;
        }
        counter = scene->ticks;
        if (!scene->frame() || skip_requested) {
          end_scene();
          break;
        }
      }
      if (skip_requested && state == StateFrames) {
        end_scene();
      }
      break;
    }
    case StateFadeOut:
      fade = std::max(kFadeSteps - 1 - steps, 0);
      if (steps >= kFadeSteps) {
        std::fill(screen.pixels.begin(), screen.pixels.end(), 0);
        scene->finished();
        scene_index++;
        if (skip_requested) {
          scene_index = 7;
        }
        state = StateStart;
      }
      break;
    case StateDone:
      break;
  }
  render();
}


void
IntroDOS::render() {
  /* The 6 bit colours of the palette at the step of the fade, colour 0
     black (fade_in @0x10240, fade_out @0x10110). */
  uint32_t colors[256];
  const std::vector<uint8_t> &pal = palettes[palette];
  for (int i = 0; i < 256; i++) {
    uint32_t rgb = 0xff000000u;
    if (i != 0 && !pal.empty()) {
      for (int c = 0; c < 3; c++) {
        unsigned int value = pal[i * 3 + c] * fade / (kFadeSteps - 1);
        value = (value << 2) | (value >> 4);
        rgb |= value << (16 - 8 * c);
      }
    }
    colors[i] = rgb;
  }
  for (size_t i = 0; i < argb.size(); i++) {
    argb[i] = colors[screen.pixels[i]];
  }
}
