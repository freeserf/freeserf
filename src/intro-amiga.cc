/*
 * intro-amiga.cc - The intro of the Amiga game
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


#include "src/intro-amiga.h"

#include <algorithm>
#include <cctype>
#include <limits>
#include <list>
#include <string>
#include <vector>
#include <memory>
#include <stdexcept>
#include <utility>

#include "src/debug.h"
#include "src/log.h"
#include "src/pcm2wav.h"

namespace {
constexpr size_t kMaxFileSize = 16 * 1024 * 1024;
constexpr int kWidth = 320;
constexpr int kHeight = 256;

PBuffer buffer_of(const IntroAmiga::Bytes& bytes) {
  auto result = std::make_shared<MutableBuffer>(Buffer::EndianessBig);
  result->push(static_cast<const void*>(bytes.data()), bytes.size());
  return result;
}
}  // namespace

uint16_t
IntroAmiga::word(const Bytes& data, size_t offset) {
  if (offset > data.size() || data.size() - offset < 2)
    throw std::runtime_error("Truncated Amiga intro word");
  return (data[offset] << 8) | data[offset + 1];
}

uint32_t
IntroAmiga::number(const Bytes& data, size_t offset) {
  return (static_cast<uint32_t>(word(data, offset)) << 16) |
         word(data, offset + 2);
}

int
IntroAmiga::signed_word(const Bytes& data, size_t offset) {
  int result = word(data, offset);
  return result < 32768 ? result : result - 65536;
}

IntroAmiga::Bytes
IntroAmiga::unpack(const Bytes& data, size_t limit) {
  if (data.empty() || limit > kMaxFileSize)
    throw std::runtime_error("Invalid Amiga intro packed data");
  Bytes result;
  for (size_t i = 1; i < data.size();) {
    uint8_t value = data[i++];
    size_t count = 1;
    if (value == data[0]) {
      if (data.size() - i < 2)
        throw std::runtime_error("Truncated Amiga intro run");
      count = data[i++] + 1;
      value = data[i++];
    }
    if (count > limit - result.size())
      throw std::runtime_error("Amiga intro run exceeds size limit");
    result.insert(result.end(), count, value);
  }
  return result;
}

IntroAmiga::Bytes
IntroAmiga::unpack_picture(const Bytes& data, size_t expected) {
  if (expected == 0 || expected > kMaxFileSize)
    throw std::runtime_error("Invalid Amiga intro picture size");
  Bytes result;
  for (size_t i = 0; i < data.size() && result.size() < expected;) {
    int count = data[i++];
    if (count == 128) continue;
    if (count < 128) {
      size_t length = count + 1;
      if (data.size() - i < length)
        throw std::runtime_error("Truncated Amiga intro picture literal");
      size_t copy = std::min(length, expected - result.size());
      result.insert(result.end(), data.begin() + i, data.begin() + i + copy);
      i += length;
    } else {
      if (i == data.size())
        throw std::runtime_error("Truncated Amiga intro picture repeat");
      size_t copy = std::min<size_t>(257 - count, expected - result.size());
      result.insert(result.end(), copy, data[i++]);
    }
  }
  if (result.size() != expected)
    throw std::runtime_error("Truncated Amiga intro picture");
  return result;
}

IntroAmiga::Bitmap
IntroAmiga::decode_bitmap(const Bytes& data, int width, int height,
                           int planes, int row_bytes) {
  if (width <= 0 || width > 2048 || height <= 0 || height > 2048 ||
      planes < 1 || planes > 6)
    throw std::runtime_error("Invalid Amiga intro bitplanes");
  if (row_bytes == 0) row_bytes = ((width + 15) / 16) * 2;
  if (row_bytes < (width + 7) / 8 || row_bytes > 4096 ||
      static_cast<size_t>(row_bytes) * height * planes > data.size())
    throw std::runtime_error("Truncated Amiga intro bitplanes");
  Bitmap result;
  result.width = width;
  result.height = height;
  result.pixels.resize(static_cast<size_t>(width) * height);
  for (int y = 0; y < height; y++) {
    for (int x = 0; x < width; x++) {
      unsigned int value = 0;
      for (int plane = 0; plane < planes; plane++) {
        size_t offset = (static_cast<size_t>(y) * planes + plane) * row_bytes;
        value |= ((data[offset + x / 8] >> (7 - x % 8)) & 1) << plane;
      }
      result.pixels[static_cast<size_t>(y) * width + x] = value;
    }
  }
  return result;
}

IntroAmiga::Bytes
IntroAmiga::read_file(const std::list<std::string>& paths,
                       const std::string& name) {
  std::string lower = name;
  std::transform(lower.begin(), lower.end(), lower.begin(),
                 [](unsigned char c) { return std::tolower(c); });
  for (const std::string& path : paths) {
    for (const std::string& candidate : {name, lower}) {
      try {
        Buffer data(path + "/" + candidate);
        if (data.get_size() > kMaxFileSize)
          throw std::runtime_error("Amiga intro file exceeds size limit");
        const auto* begin = static_cast<const uint8_t*>(data.get_data());
        return Bytes(begin, begin + data.get_size());
      } catch (const ExceptionFreeserf&) {
        // Missing files are expected while searching data directories.
      }
    }
  }
  return {};
}

std::vector<IntroAmiga::Bytes>
IntroAmiga::read_bank(const Bytes& data) {
  size_t end = number(data, 0);
  size_t first = number(data, 4);
  if (end != data.size() || first < 8 || first > end || first % 4 != 0)
    throw std::runtime_error("Invalid Amiga intro resource directory");
  std::vector<Bytes> result;
  for (size_t entry = 4; entry < first; entry += 4) {
    size_t start = number(data, entry);
    size_t next = entry + 4 == first ? end : number(data, entry + 4);
    if (start < first || next < start || next > end)
      throw std::runtime_error("Invalid Amiga intro resource offset");
    result.emplace_back(data.begin() + start, data.begin() + next);
  }
  return result;
}

void
IntroAmiga::load_scene(int index, const std::string& setup,
                        const std::string& picture) {
  if (!files.count(setup) || !files.count(picture)) return;
  const Bytes& config = files.at(setup);
  size_t descriptor = word(config, 0);
  int row = word(config, descriptor + 4);
  int height = word(config, descriptor + 6);
  int width = word(config, descriptor + 8);
  int planes = word(config, descriptor + 16);
  if (row != 40 || width != 320 ||
      height != (index == 0 ? 512 : 256) || planes != 5)
    throw std::runtime_error("Invalid Amiga intro display descriptor");
  Bytes planar = unpack_picture(files.at(picture),
                                 static_cast<size_t>(row) * height * planes);
  scenes[index].background = decode_bitmap(planar, width, height, planes, row);
  files[picture + ".planar"] = std::move(planar);
  size_t palette = descriptor + word(config, descriptor + 20);
  const Bytes& colors = index == 6 ? script : config;
  if (index == 6) palette = 26466;  // SD00 supplies the final picture palette.
  for (int i = 0; i < 32; i++) {
    unsigned int rgb = word(colors, palette + i * 2);
    unsigned int color = 4278190080u | (((rgb >> 8) & 15) * 17 << 16) |
                         (((rgb >> 4) & 15) * 17 << 8) | ((rgb & 15) * 17);
    scenes[index].palette.push_back(color);
  }
  scenes[index].available = true;
}

bool
IntroAmiga::load(const std::list<std::string>& paths) {
  *this = IntroAmiga();
  try {
    std::list<std::string> roots;
    for (const std::string& path : paths) {
      roots.push_back(path);
      roots.push_back(path + "/intro");
      roots.push_back(path + "/Intro");
    }
    // PIC files use ByteRun1; the other resources use the marker-byte packer.
    for (const char* name : {"SD00", "US00", "US02", "US03", "US04", "US06",
         "GA00", "GA01", "GA02", "GAB2", "GAC2", "GA03", "GA04",
         "SMP0", "SMP2", "SML2", "SMP3", "SMP4", "SMP5", "MUSI",
         "PIB1", "PIB5", "KPIC", "KMSK"}) {
      Bytes data = read_file(roots, name);
      if (data.empty()) continue;
      files[name] = unpack(data, kMaxFileSize);
    }
    for (const char* name : {"PIC0", "PIC2", "PIC3", "PIC4", "PIC6"}) {
      Bytes data = read_file(roots, name);
      if (!data.empty()) files[name] = std::move(data);
    }
    if (!files.count("SD00") || !files.count("US00") || !files.count("PIC0") ||
        !files.count("GA00")) return false;
    script = files.at("SD00");
    if (script.size() < 27800)
      throw std::runtime_error("Truncated Amiga intro scene data");
    for (const auto& file : files) {
      if (file.first.substr(0, 2) == "GA" || file.first.substr(0, 2) == "SM")
        banks[file.first] = read_bank(file.second);
    }
    scenes.resize(7);
    load_scene(0, "US00", "PIC0");
    load_scene(2, "US02", "PIC2");
    load_scene(3, "US03", "PIC3");
    load_scene(4, "US04", "PIC4");
    load_scene(6, "US06", "PIC6");
    for (int i : {1, 5}) {
      std::string background = i == 1 ? "PIB1" : "PIB5";
      if (!files.count(background) || !banks.count("GA01")) continue;
      scenes[i].background = decode_bitmap(files.at(background), 320, 256, 6);
      for (int c = 0; c < 32; c++) {
        unsigned int rgb = word(script, 8778 + c * 2);
        uint32_t color = 4278190080u | (((rgb >> 8) & 15) * 17 << 16) |
                         (((rgb >> 4) & 15) * 17 << 8) | ((rgb & 15) * 17);
        scenes[i].palette.push_back(color);
      }
      for (int c = 0; c < 32; c++)
        scenes[i].palette.push_back(4278190080u |
                                  ((scenes[i].palette[c] >> 1) & 8355711));
      scenes[i].available = true;
    }
    if (files.count("MUSI")) music = files.at("MUSI");
    pixels.assign(kWidth * kHeight, 4278190080u);
    if (!scenes[0].available) return false;
    render();  // Validate the first scene before replacing the main menu.
    return true;
  } catch (const std::exception& error) {
    Log::Warn["intro"] << "Could not load Amiga intro: " << error.what();
    *this = IntroAmiga();
    return false;
  }
}

PBuffer
IntroAmiga::get_music() const {
  return music.empty() ? nullptr : buffer_of(music);
}

PBuffer
IntroAmiga::get_sound(const std::string& bank, int sample) const {
  auto found = banks.find(bank);
  if (found == banks.end() || sample < 1 ||
      static_cast<size_t>(sample) > found->second.size()) return nullptr;
  const Bytes& data = found->second[sample - 1];
  if (data.size() < 12 || number(data, 0) != 1179603533 ||
      number(data, 8) != 944985688) return nullptr;  // FORM / 8SVX
  unsigned int rate = 0;
  Bytes body;
  size_t end = std::min<size_t>(data.size(), number(data, 4) + 8ull);
  for (size_t pos = 12; pos + 8 <= end;) {
    size_t length = number(data, pos + 4);
    if (length > end - pos - 8) return nullptr;
    if (number(data, pos) == 1447576658 && length >= 20) {  // VHDR
      rate = word(data, pos + 20);
      if (data[pos + 23] != 0) return nullptr;
    } else if (number(data, pos) == 1112491097) {  // BODY
      body.assign(data.begin() + pos + 8, data.begin() + pos + 8 + length);
    }
    pos += 8 + length + (length & 1);
  }
  if (rate == 0 || body.empty()) return nullptr;
  auto pcm = std::make_shared<MutableBuffer>(Buffer::EndianessLittle);
  for (unsigned int value : body) {
    int sample = value < 128 ? value : static_cast<int>(value) - 256;
    pcm->push<int16_t>(static_cast<int16_t>(sample * 256));
  }
  return ConvertorPCM2WAV(pcm, 1, rate).convert();
}

void
IntroAmiga::blit(const Bitmap& source, int x, int y, bool transparent) {
  for (int row = std::max(-y, 0); row < source.height; row++) {
    if (y + row >= canvas.height) break;
    for (int col = std::max(-x, 0); col < source.width; col++) {
      if (x + col >= canvas.width) break;
      size_t source_offset = static_cast<size_t>(row) * source.width + col;
      uint8_t value = source.pixels[source_offset];
      if (!transparent || value != 255)
        canvas.pixels[(row + y) * canvas.width + x + col] = value;
    }
  }
}

void
IntroAmiga::draw(int bank_frame, const std::string& bank, int width, int height,
                  int x, int y, bool masked, int planes) {
  blit(image(bank_frame, bank, width, height, masked, planes), x, y, masked);
}

const IntroAmiga::Bitmap&
IntroAmiga::image(int bank_frame, const std::string& bank, int width,
                   int height, bool masked, int planes) {
  auto found = banks.find(bank);
  if (found == banks.end() || bank_frame < 0 ||
      static_cast<size_t>(bank_frame + (masked ? 1 : 0)) >=
          found->second.size())
    throw std::runtime_error("Missing Amiga intro animation frame");
  std::string key = bank + ":" + std::to_string(bank_frame) + ":" +
                    std::to_string(width) + ":" + std::to_string(height) + ":" +
                    std::to_string(planes) + (masked ? ":mask" : ":opaque");
  auto cached = images.find(key);
  if (cached == images.end()) {
    // Directory entries are starting offsets, not allocation boundaries:
    // a few original masks share their last row with the following entry.
    auto plane_data = [&](int index, int depth) {
      size_t needed =
          static_cast<size_t>((width + 15) / 16 * 2) * height * depth;
      if (needed > kMaxFileSize)
        throw std::runtime_error("Amiga intro frame exceeds size limit");
      Bytes bytes;
      for (size_t i = index; i < found->second.size() && bytes.size() < needed;
           i++) {
        const Bytes& part = found->second[i];
        size_t count = std::min(part.size(), needed - bytes.size());
        bytes.insert(bytes.end(), part.begin(), part.begin() + count);
      }
      return decode_bitmap(bytes, width, height, depth);
    };
    Bitmap image = plane_data(bank_frame, planes);
    if (masked) {
      Bitmap mask = plane_data(bank_frame + 1, 1);
      for (size_t i = 0; i < image.pixels.size(); i++)
        if (mask.pixels[i] == 0) image.pixels[i] = 255;
    }
    cached = images.emplace(key, std::move(image)).first;
  }
  return cached->second;
}

void
IntroAmiga::queue_sound(const std::string& bank, int sample, int channel,
                         int volume, int loops) {
  uint32_t bank_id = 0;
  for (unsigned char c : bank) bank_id = (bank_id << 8) | c;
  uint64_t id = (static_cast<uint64_t>(bank_id) << 32) | sample;
  PBuffer wav = get_sound(bank, sample);
  if (wav) sounds.push_back(Sound(id, wav, channel, volume / 63.f,
                                  loops < 0 ? -1 : std::max(loops - 1, 0)));
}

void
IntroAmiga::sound_table(size_t offset, const std::string& bank, int at) {
  for (size_t pos = offset; pos + 8 <= script.size(); pos += 8) {
    int when = signed_word(script, pos);
    if (when < 0 || when > at) return;
    if (when == at) {
      int channel = 0;
      while (channel < 3 && channel_until[channel] > frame) channel++;
      if (channel == 3) continue;
      int sample = word(script, pos + 2);
      int loops = signed_word(script, pos + 6);
      PBuffer wav = get_sound(bank, sample);
      if (!wav || wav->get_size() < 44) continue;
      const auto* bytes = static_cast<const uint8_t*>(wav->get_data());
      unsigned int rate = bytes[24] | (bytes[25] << 8) |
                          (bytes[26] << 16) | (bytes[27] << 24);
      if (!rate) continue;
      size_t ticks = ((wav->get_size() - 44) / 2 * 50 + rate - 1) / rate;
      channel_until[channel] = loops < 0 ? std::numeric_limits<int>::max() :
          frame + std::min<size_t>(ticks * std::max(loops, 1), 1000000);
      queue_sound(bank, sample, channel, word(script, pos + 4), loops);
    }
  }
}


/* GA03 and GA04 change the background in four-pixel columns. Each record
   is an offset followed by a longword for each of the five bitplanes;
   a negative offset terminates the list (SD00 apply_changes @0x6076). */
void
IntroAmiga::apply_delta(Bytes* target, const Bytes& delta, int row_bytes) {
  if (row_bytes <= 0 || row_bytes > 4096)
    throw std::runtime_error("Invalid Amiga intro delta stride");
  for (size_t pos = 0; pos + 4 <= delta.size();) {
    uint32_t offset = number(delta, pos);
    pos += 4;
    if (offset >= 2147483648u) return;
    if (delta.size() - pos < 20)
      throw std::runtime_error("Truncated Amiga intro delta");
    for (size_t plane = 0; plane < 5; plane++) {
      size_t dest = static_cast<size_t>(offset) + plane * row_bytes;
      if (dest > target->size() || target->size() - dest < 4)
        throw std::runtime_error("Amiga intro delta outside picture");
      std::copy_n(delta.begin() + pos, 4, target->begin() + dest);
      pos += 4;
    }
  }
  throw std::runtime_error("Missing Amiga intro delta terminator");
}

void
IntroAmiga::scale(const Bitmap& source, int x, int bottom, int width,
                   int height, int shade, bool mirror) {
  if (width <= 0 || height <= 0 || width > 2048 || height > 2048) return;
  for (int row = 0; row < height; row++) {
    int y = bottom - height + row;
    if (y < 0 || y >= canvas.height) continue;
    for (int col = 0; col < width; col++) {
      int px = mirror ? x - col : x + col;
      if (px < 0 || px >= canvas.width) continue;
      int sx = col * source.width / width;
      int sy = row * source.height / height;
      unsigned int value = source.pixels[sy * source.width + sx];
      if (value != 255)
        canvas.pixels[y * canvas.width + px] = value | shade;
    }
  }
}

bool
IntroAmiga::next_scene() {
  do {
    scene++;
  } while (scene < 7 && !scenes[scene].available);
  if (scene == 7) {
    done = true;
    return false;
  }
  frame = 0;
  hold = 0;
  phase = 0;
  fade = 0;
  sprite_frame = -1;
  std::fill_n(channel_until, 3, 0);
  canvas = scenes[scene].background;
  sounds.clear();
  sounds.push_back(Sound());
  render();
  return true;
}

void
IntroAmiga::start(unsigned int now) {
  if (scenes.empty()) return;
  done = false;
  skipping = false;
  scene = -1;
  last_time = now;
  time_rest = 0;
  try {
    next_scene();
  } catch (const std::exception& error) {
    Log::Warn["intro"] << "Could not start Amiga intro: " << error.what();
    done = true;
  }
}

void
IntroAmiga::skip() {
  if (done || skipping) return;
  skipping = true;
  phase = 2;
  hold = 0;
}

void
IntroAmiga::update(unsigned int now) {
  if (done) return;
  unsigned int elapsed = std::min(now - last_time, 5000u);
  last_time = now;
  time_rest += elapsed * 50;
  try {
    while (time_rest >= 1000 && !done) {
      time_rest -= 1000;
      tick();
    }
  } catch (const std::exception& error) {
    Log::Warn["intro"] << "Could not play Amiga intro: " << error.what();
    done = true;
  }
}

void
IntroAmiga::tick() {
  if (phase == 0) {
    if (++hold % 2 == 0) fade++;
    if (fade == 15) {
      phase = 1;
      hold = 0;
    }
  } else if (phase == 1) {
    static const int durations[] = {820, 840, 1662, 595, 1236, 750, 750};
    if (++frame >= durations[scene]) {
      phase = 2;
      hold = 0;
    }
    int logical_frame = frame / (scene == 3 ? 7 : 6);
    if (logical_frame != sprite_frame) {
      static const size_t sound_tables[] = {
        4306, 7132, 21038, 23946, 25096, 14260, 0};
      static const char* sound_banks[] = {
        "SMP0", "SMP0", "SMP2", "SMP3", "SMP4", "SMP5", ""};
      sprite_frame = logical_frame;
      if (scene == 2 && logical_frame >= 150) {
        if (logical_frame == 150) {
          queue_sound("SML2", 1, 0, 30, -1);
          std::fill_n(channel_until, 3, 0);
          channel_until[0] = std::numeric_limits<int>::max();
        }
      } else if (sound_tables[scene]) {
        sound_table(sound_tables[scene], sound_banks[scene], logical_frame);
      }
    }
  } else {
    if (++hold % 2 == 0 && fade > 0) fade--;
    if (fade == 0) {
      if (skipping) done = true;
      else next_scene();
      return;
    }
  }
  render();
}

void
IntroAmiga::render() {
  canvas = scenes[scene].background;
  switch (scene) {
    case 0: forest(); break;
    case 1: knight(); break;
    case 2: runners(); break;
    case 3: dog(); break;
    case 4: fight(); break;
    case 5: caravan(); break;
    default: break;
  }
  const auto& palette = scenes[scene].palette;
  // PIC0 scrolls through a 320x512 picture; animations occupy its bottom.
  int view_x = 0;
  int view_y = scene == 0 ? std::min(std::max(frame - 80, 0), 256) : 0;
  int view_width = canvas.width;
  int view_height = scene == 0 ? 256 : canvas.height;
  for (int y = 0; y < kHeight; y++) {
    for (int x = 0; x < kWidth; x++) {
      size_t offset = static_cast<size_t>(view_y + y * view_height / kHeight) *
                      canvas.width + view_x + x * view_width / kWidth;
      unsigned int color = canvas.pixels.at(offset);
      uint32_t rgb = color < palette.size() ? palette[color] : 4278190080u;
      pixels[y * kWidth + x] = 4278190080u |
        (((rgb >> 16) & 255) * fade / 15 << 16) |
        (((rgb >> 8) & 255) * fade / 15 << 8) | ((rgb & 255) * fade / 15);
    }
  }
}

void
IntroAmiga::forest() {
  int elapsed = std::max(frame - 80, 0);
  int f = elapsed / 6;
  int knight = std::max((elapsed - 128) / 6, 0);
  draw(f % 8, "GA00", 68, 22, 0, 441);
  draw(8 + f % 8, "GA00", 56, 53, 111, 402);
  int look = 3 - std::min(std::max(knight - 29, 0), 3);
  draw(84 + look * 2, "GA00", 32, 22, 23, 422, true);
  if (knight > 0 && knight <= 100) {
    int y = signed_word(script, 4618 + knight * 4) - 15 + 352;
    draw(70 + (knight % 6) * 2, "GA00", 80, 80,
         120 - knight * 2, y, true);
  }
  int bird = knight - 35;
  if (bird >= 0 && bird < 80) {
    int start_x = 135;
    int pos = 0;
    for (int step = 0; step < bird && pos < 80; step++) {
      if (signed_word(script, 6048 + pos * 2) < 0) {
        start_x -= 30;
        pos++;
      }
      pos++;
    }
    int id = signed_word(script, 6048 + pos * 2);
    if (id >= 0 && id < 27) {
      int height = signed_word(script, 6210 + pos * 2);
      int y = 497 - height + signed_word(script, 6372 + pos * 2);
      int x = start_x + signed_word(script, 6534 + pos * 2);
      if (height > 0) draw(16 + id * 2, "GA00", 32, height, x, y, true);
    }
  }
  draw(82, "GA00", 80, 42, 0, 470, true);
}

void
IntroAmiga::knight() {
  int f = frame / 6;
  draw(f % 8, "GA01", 25, 25, 109, 107, false, 6);
  draw(8 + f % 8, "GA01", 18, 8, 164, 61, false, 6);
  draw(16 + f % 8, "GA01", 26, 36, 148, 88, false, 6);
  draw(24 + f % 8, "GA01", 42, 35, 136, 6, false, 6);
  int table = 0;
  int rate = 3;
  int width = 80;
  int rest = 0;
  int bottom = 249;
  for (int step = 0; step <= f && table < 200; step++, table++) {
    int value = signed_word(script, 8190 + table * 2);
    if (value < 0) {
      rate = signed_word(script, 8192 + table * 2);
      if (rate < 0) break;
      table += 2;
      value = signed_word(script, 8190 + table * 2);
    }
    bottom = value;
    if (++rest >= std::max(rate, 1)) {
      rest = 0;
      width = std::max(width - 1, 10);
    }
  }
  const Bitmap& figure = image(34 + (f % 6) * 2, "GA01", 80, 150, true);
  int height = width * 150 / 83;
  scale(figure, 152 - width / 2, bottom, width, height, f < 30 ? 32 : 0);
  if (f >= 82) draw(32, "GA01", 64, 50, 112, 166, true, 6);
}

void
IntroAmiga::runners() {
  int f = frame / 6;
  if (!banks.count("GA02") || !banks.count("GAB2")) return;
  // The original uses a 480-pixel buffer, with the picture at x=160.
  static const int starts[] = {-80, -145, -235, -290, -230};
  static const int speeds[] = {380928, 348160, 393216, 397312, 65536};
  static const int phases[] = {2, 5, 7, 3, 0};
  for (int i = 0; i < 5; i++) {
    int x = starts[i] + static_cast<int>(static_cast<int64_t>(speeds[i]) * f /
                                        65536) - 160;
    if (i == 4) x += ((f + phases[i]) / 10) * 40;
    int y = word(script, 21664 + i * 2);
    int height = word(script, 21674 + i * 2);
    draw(i * 20 + ((f + phases[i]) % 10) * 2, "GAB2", 80, height, x, y, true);
  }
  // The door latch cycles before the door opens for the running villagers.
  if (f < 29) {
    int latch = word(script, 22196 + (f % 12) * 2);
    draw(latch, "GA02", 32, 20, 69, 114);
  } else if (f < 41) {
    draw(4 + f - 29, "GA02", 48, 31, 72, 110);
  }
  if (f >= 174) {
    int look = std::min(f - 174, 101);
    int id = word(script, 22462 + look * 2);
    draw(16 + id, "GA02", 39, 37, 165, 92);
  }
  if (f >= 150 && banks.count("GAC2")) {
    int x = 320 - 3 * (f - 150);
    draw((f % 6) * 2, "GAC2", 160, 189, x, 50, true);
  }
  // Fence posts and the lower-left foreground stay in front of the dog.
  draw(48, "GA02", 42, 67, 0, 187, true);
  for (int y = 50; y < 242; y += 32) {
    draw(50, "GA02", 16, 32, 0, y, true);
    draw(52, "GA02", 16, 32, 304, y, true);
  }
}

void
IntroAmiga::dog() {
  int f = frame / 7;
  auto bank = banks.find("GA03");
  if (bank != banks.end() && bank->second.size() >= 11) {
    Bytes& planar = files.at("PIC3.planar");
    apply_delta(&planar, bank->second[f % 8], 40);
    canvas = decode_bitmap(planar, 320, 256, 5);
    draw(10, "GA03", 46, 42, 40, 97);
  }
  // KPIC contains three horizontal strips of the knight passing the window.
  // Crop the moving 46x42 section, then restore the foreground window frame.
  if (f < 80 && files.count("KPIC") && files.count("KMSK")) {
    Bitmap figure = decode_bitmap(files.at("KPIC"), 208, 126, 5);
    Bitmap mask = decode_bitmap(files.at("KMSK"), 208, 126, 1);
    int left = 162 - 2 * (f + 1);
    int top = ((f + 1) % 3) * 42;
    for (int y = 0; y < 42; y++) {
      for (int x = 0; x < 46; x++) {
        size_t source = (top + y) * figure.width + left + x;
        if (mask.pixels[source])
          canvas.pixels[(97 + y) * canvas.width + 40 + x] =
              figure.pixels[source];
      }
    }
    draw(8, "GA03", 46, 42, 40, 97, true);
  }
}

void
IntroAmiga::fight() {
  int f = frame / 6;
  auto bank = banks.find("GA04");
  if (bank == banks.end() || bank->second.size() < 32) return;
  Bytes& planar = files.at("PIC4.planar");
  apply_delta(&planar, bank->second[f % 4], 40);
  canvas = decode_bitmap(planar, 320, 256, 5);
  int path = std::min(f - (f >= 140 ? std::min(f - 140, 36) : 0), 203);
  int y = signed_word(script, 25600 + std::max(path, 0) * 2) - 8;
  int x = 283 - path;
  int walk = f % 6;
  Bitmap walker = image(4 + walk, "GA04", 37, 47, false);
  const Bitmap& walker_mask = image(10 + walk, "GA04", 37, 47, false, 1);
  for (size_t i = 0; i < walker.pixels.size(); i++)
    if (walker_mask.pixels[i] == 0) walker.pixels[i] = 255;
  blit(walker, x, y, true);
  if (f >= 158) {
    int look = std::min((f - 158) / 2, 7);
    const Bitmap& face = image(16 + look, "GA04", 96, 98, false);
    Bitmap mask = image(24 + look, "GA04", 96, 98, false, 1);
    Bitmap visible = face;
    for (size_t i = 0; i < visible.pixels.size(); i++)
      if (mask.pixels[i] == 0) visible.pixels[i] = 255;
    blit(visible, 75, 91, true);
  }
}

void
IntroAmiga::caravan() {
  int f = frame / 6;
  draw(46 + f % 6, "GA01", 48, 26, 0, 206, false, 6);
  draw(52 + f % 6, "GA01", 48, 36, 272, 190, false, 6);
  int width = std::max(80 - f / 2, 10);
  int height = width * 150 / 83;
  const Bitmap& figure = image(34 + (f % 6) * 2, "GA01", 80, 150, true);
  scale(figure, 184 - width / 2, 220 - f / 2, width, height,
         f >= 46 && f < 95 ? 32 : 0);
}
