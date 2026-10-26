/*
 * test_intro.cc - Intro resources and playback protocol tests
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

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include "src/intro-amiga.h"
#include "src/intro-dos.h"
#include "src/data-source-amiga.h"
#include "src/data-source-dos.h"

namespace {
using Bytes = IntroAmiga::Bytes;

void put_word(Bytes* bytes, size_t offset, unsigned int value) {
  bytes->at(offset) = value >> 8;
  bytes->at(offset + 1) = value;
}

void put_number(Bytes* bytes, size_t offset, unsigned int value) {
  put_word(bytes, offset, value >> 16);
  put_word(bytes, offset + 2, value);
}

Bytes pack(const Bytes& bytes) {
  Bytes result{255};
  for (uint8_t value : bytes) {
    if (value == 255) {
      result.push_back(255);
      result.push_back(0);
    }
    result.push_back(value);
  }
  return result;
}

Bytes packed_picture(size_t length) {
  Bytes result;
  while (length) {
    size_t count = std::min<size_t>(length, 128);
    result.push_back(257 - count);
    result.push_back(255);
    length -= count;
  }
  return result;
}

// Synthetic planar pictures and banks, without original game resources.
class IntroFiles {
 public:
  std::vector<std::string> names;
  ~IntroFiles() {
    for (const auto& name : names) std::remove(name.c_str());
  }
  void write(const std::string& name, const Bytes& bytes) {
    std::string path = std::string(FREESERF_INTRO_TEST_DIR) + "/" + name;
    names.push_back(path);
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    ASSERT_TRUE(out.good());
  }
  void scene(const std::string& setup, const std::string& picture, int height) {
    Bytes config(112, 0);
    put_word(&config, 0, 2);
    put_word(&config, 6, 40);
    put_word(&config, 8, height);
    put_word(&config, 10, 320);
    put_word(&config, 12, 256);
    put_word(&config, 18, 5);
    put_word(&config, 22, 46);
    for (size_t i = 48; i < 112; i += 2) put_word(&config, i, 4095);
    write(setup, pack(config));
    write(picture, packed_picture(40 * height * 5));
  }
  void create() {
    Bytes script(27800, 255);
    // Two overlapping sounds: the second must preserve the looping ambience.
    for (size_t pos : {4306u, 4314u}) {
      put_word(&script, pos, pos == 4306 ? 0 : 1);
      put_word(&script, pos + 2, 1);
      put_word(&script, pos + 4, 63);
      put_word(&script, pos + 6, pos == 4306 ? 65535 : 1);
    }
    write("sd00", pack(script));
    scene("us00", "pic0", 512);
    scene("us06", "pic6", 256);
    const size_t count = 92;
    const size_t directory = (count + 1) * 4;
    Bytes bank(directory + count * 4096, 0);
    put_number(&bank, 0, bank.size());
    for (size_t i = 0; i < count; i++)
      put_number(&bank, (i + 1) * 4, directory + i * 4096);
    write("ga00", pack(bank));
    write("musi", pack(Bytes{0, 1, 128, 255}));

    Bytes sample(52, 0);
    std::copy_n("FORM", 4, sample.begin());
    put_number(&sample, 4, 44);
    std::copy_n("8SVXVHDR", 8, sample.begin() + 8);
    put_number(&sample, 16, 20);
    put_word(&sample, 32, 8000);
    std::copy_n("BODY", 4, sample.begin() + 40);
    put_number(&sample, 44, 4);
    sample[48] = 128;
    sample[49] = 255;
    sample[51] = 127;
    Bytes samples(12, 0);
    put_number(&samples, 0, 12 + sample.size());
    put_number(&samples, 4, 12);
    put_number(&samples, 8, 12 + sample.size());
    samples.insert(samples.end(), sample.begin(), sample.end());
    write("smp0", pack(samples));
  }
};
}  // namespace

TEST(IntroAmiga, MarkerRunsAndEscapes) {
  EXPECT_EQ((Bytes{1, 7, 7, 7, 250, 2}),
            IntroAmiga::unpack({250, 1, 250, 2, 7, 250, 0, 250, 2}, 6));
  EXPECT_THROW(IntroAmiga::unpack({}, 20), std::runtime_error);
  EXPECT_THROW(IntroAmiga::unpack({250, 250}, 20), std::runtime_error);
  EXPECT_THROW(IntroAmiga::unpack({250, 250, 2}, 20), std::runtime_error);
  EXPECT_THROW(IntroAmiga::unpack({250, 250, 2, 7}, 2), std::runtime_error);
}

TEST(IntroAmiga, ByteRunPictures) {
  EXPECT_EQ((Bytes{1, 2, 3, 7, 7, 7}),
            IntroAmiga::unpack_picture({128, 2, 1, 2, 3, 254, 7}, 6));
  // Original pictures can contain padding after the requested display area.
  EXPECT_EQ((Bytes{9, 9}), IntroAmiga::unpack_picture({254, 9, 128}, 2));
  EXPECT_THROW(IntroAmiga::unpack_picture({2, 1, 2}, 3), std::runtime_error);
  EXPECT_THROW(IntroAmiga::unpack_picture({254}, 3), std::runtime_error);
  EXPECT_THROW(IntroAmiga::unpack_picture({128}, 1), std::runtime_error);
  EXPECT_THROW(IntroAmiga::unpack_picture({}, 0), std::runtime_error);
  EXPECT_THROW(IntroAmiga::unpack_picture({}, 17000000), std::runtime_error);
}

TEST(IntroAmiga, InterleavedPlanesAndWordPadding) {
  auto image = IntroAmiga::decode_bitmap({128, 0, 64, 0, 0, 0, 128, 0},
                                        2, 2, 2);
  EXPECT_EQ(2, image.width);
  EXPECT_EQ(2, image.height);
  EXPECT_EQ((Bytes{1, 2, 2, 0}), image.pixels);
  EXPECT_EQ((Bytes{1, 0}),
            IntroAmiga::decode_bitmap({128}, 2, 1, 1, 1).pixels);
  EXPECT_THROW(IntroAmiga::decode_bitmap({128}, 2, 1, 1), std::runtime_error);
  EXPECT_THROW(IntroAmiga::decode_bitmap({}, -1, 1, 1), std::runtime_error);
  EXPECT_THROW(IntroAmiga::decode_bitmap({}, 1, 1, 7), std::runtime_error);
}

TEST(IntroAmiga, DeltaWritesAllPlanesAndChecksBounds) {
  Bytes target(40, 0);
  Bytes delta(28, 255);
  put_number(&delta, 0, 2);
  for (size_t i = 0; i < 20; i++) delta[4 + i] = i + 1;
  IntroAmiga::apply_delta(&target, delta, 8);
  for (size_t plane = 0; plane < 5; plane++) {
    EXPECT_EQ(0, target[plane * 8]);
    for (size_t col = 0; col < 4; col++)
      EXPECT_EQ(plane * 4 + col + 1, target[plane * 8 + 2 + col]);
  }
  // Delta values replace the old bits, rather than toggling them.
  Bytes previous = target;
  IntroAmiga::apply_delta(&target, delta, 8);
  EXPECT_EQ(previous, target);
  EXPECT_THROW(IntroAmiga::apply_delta(&target, delta, 0), std::runtime_error);
  put_number(&delta, 0, 38);
  EXPECT_THROW(IntroAmiga::apply_delta(&target, delta, 8), std::runtime_error);
  EXPECT_THROW(IntroAmiga::apply_delta(&target, {0, 0, 0, 0}, 8),
               std::runtime_error);
  EXPECT_THROW(IntroAmiga::apply_delta(&target, {}, 8), std::runtime_error);
}

TEST(IntroAmiga, LoadsLowercaseResourcesAndAdvancesAndSkips) {
  IntroFiles files;
  files.create();
  IntroAmiga player;
  ASSERT_TRUE(player.load({FREESERF_INTRO_TEST_DIR}));
  ASSERT_TRUE(player.get_music());
  ASSERT_EQ(4u, player.get_music()->get_size());
  auto module = player.get_music();
  const auto* music = static_cast<const uint8_t*>(module->get_data());
  EXPECT_EQ(128, music[2]);
  EXPECT_EQ(255, music[3]);
  auto wav = player.get_sound("SMP0", 1);
  ASSERT_TRUE(wav);
  ASSERT_EQ(52u, wav->get_size());
  const auto* data = static_cast<const uint8_t*>(wav->get_data());
  EXPECT_EQ(0, data[44]);
  EXPECT_EQ(128, data[45]);  // -128 becomes -32768 in signed 16-bit PCM.
  EXPECT_EQ(0, data[46]);
  EXPECT_EQ(255, data[47]);
  EXPECT_EQ(0, data[48]);
  EXPECT_EQ(0, data[49]);
  EXPECT_EQ(0, data[50]);
  EXPECT_EQ(127, data[51]);
  EXPECT_FALSE(player.get_sound("SMP0", 0));
  EXPECT_FALSE(player.get_sound("SMP0", 3));
  EXPECT_FALSE(player.get_sound("absent", 1));

  const unsigned int origin = std::numeric_limits<unsigned int>::max() - 300;
  player.start(origin);
  for (unsigned int t = 20; t <= 1000; t += 20) player.update(origin + t);
  EXPECT_FALSE(player.is_done());
  EXPECT_EQ(0, player.get_scene());
  ASSERT_EQ(3u, player.get_sounds().size());
  EXPECT_EQ(IntroPlayer::Sound::StopAll, player.get_sounds()[0].type);
  EXPECT_EQ(0, player.get_sounds()[1].channel);
  EXPECT_EQ(-1, player.get_sounds()[1].loops);
  EXPECT_EQ(1, player.get_sounds()[2].channel);
  EXPECT_EQ(320u * 256, player.get_pixels().size());
  EXPECT_NE(4278190080u, player.get_pixels()[0]);
  // Input remains pressed across multiple GUI updates while fading out.
  for (unsigned int t = 1020; t <= 2000; t += 20) {
    player.skip();
    player.update(origin + t);
  }
  EXPECT_TRUE(player.is_done());

  player.start(0);
  for (unsigned int t = 20; t <= 19000; t += 20) {
    player.update(t);
    player.clear_sounds();
  }
  EXPECT_EQ(6, player.get_scene());  // Missing second-disk scenes are skipped.
  EXPECT_FALSE(player.is_done());
  for (unsigned int t = 19020; t <= 36000; t += 20) player.update(t);
  EXPECT_TRUE(player.is_done());
  EXPECT_EQ(7, player.get_scene());
  EXPECT_FALSE(player.load({std::string(FREESERF_INTRO_TEST_DIR) + "/absent"}));
  EXPECT_TRUE(player.is_done());
  files.write("us00", pack(Bytes(2, 0)));
  EXPECT_FALSE(player.load({FREESERF_INTRO_TEST_DIR}));
  files.scene("us00", "pic0", 512);
  files.write("ga00", pack(Bytes{0, 0, 0, 8, 0, 0, 0, 8}));
  EXPECT_FALSE(player.load({FREESERF_INTRO_TEST_DIR}));
}

TEST(IntroProtocol, DOSFramesSoundsClockAndSkip) {
  IntroFiles files;
  Bytes images;
  auto word = [&](unsigned int value) {
    images.push_back(value);
    images.push_back(value >> 8);
  };
  auto number = [&](unsigned int value) {
    word(value);
    word(value >> 16);
  };
  number(150);
  for (int i = 0; i < 150; i++) {
    word(i < 2 ? 1 : 0);
    if (i >= 2) continue;
    number(320);
    number(256);
    number(0);
    number(0);
    images.insert(images.end(), 320 * 256, 1);
  }
  files.write("BLOCK1.PA", images);
  files.write("BLOCK2.PA", images);
  Bytes cookies(304, 0);
  cookies[0] = 150;
  files.write("COOKIE.PA", cookies);
  Bytes palette(772, 0);
  palette[3] = 1;  // 256 colours, starting at index zero.
  palette[7] = 63;
  palette[8] = 31;
  palette[9] = 15;
  for (int i = 0; i < 8; i++)
    files.write(std::to_string(i) + ".PAL", palette);
  Bytes samples(196608, 32);
  samples[0] = 0;
  samples[1] = 63;
  files.write("SOUNDS.PA", samples);

  DataSourceDOS source(std::string(FREESERF_INTRO_TEST_DIR) + "/SPAE.PA");
  Data::PIntro player = source.get_intro();
  ASSERT_TRUE(player);
  EXPECT_EQ(320, player->get_width());
  EXPECT_EQ(200, player->get_height());
  EXPECT_FALSE(player->get_music());
  const unsigned int origin = std::numeric_limits<unsigned int>::max() - 300;
  player->start(origin);
  ASSERT_EQ(1u, player->get_sounds().size());
  EXPECT_EQ(IntroPlayer::Sound::StopAll, player->get_sounds()[0].type);
  player->clear_sounds();
  player->update(origin + 600);
  ASSERT_EQ(320u * 200, player->get_pixels().size());
  EXPECT_EQ(4294933820u, player->get_pixels()[0]);
  ASSERT_EQ(2u, player->get_sounds().size());
  const auto& sound = player->get_sounds()[0];
  EXPECT_EQ(IntroPlayer::Sound::Play, sound.type);
  EXPECT_EQ(0, sound.channel);
  EXPECT_EQ(-1, sound.loops);
  EXPECT_FLOAT_EQ(0.25f * 20 / 63, sound.volume);
  ASSERT_TRUE(sound.data);
  ASSERT_EQ(44u + 16128 * 2, sound.data->get_size());
  const auto* pcm = static_cast<const uint8_t*>(sound.data->get_data());
  EXPECT_EQ(0, pcm[44]);
  EXPECT_EQ(128, pcm[45]);
  EXPECT_EQ(0, pcm[46]);
  EXPECT_EQ(124, pcm[47]);
  player->clear_sounds();
  player->skip();
  for (unsigned int t = 620; t < 1800 && !player->is_done(); t += 20)
    player->update(origin + t);
  EXPECT_TRUE(player->is_done());
  EXPECT_EQ(4278190080u, player->get_pixels()[0]);
}

TEST(IntroProtocol, AmigaSourceSuppliesIndependentPlayersFromSearchPaths) {
  IntroFiles files;
  files.create();
  DataSourceAmiga source("unused", {FREESERF_INTRO_TEST_DIR});
  Data::PIntro first = source.get_intro();
  Data::PIntro second = source.get_intro();
  ASSERT_TRUE(first);
  ASSERT_TRUE(second);
  EXPECT_NE(first, second);
  EXPECT_EQ(320, first->get_width());
  EXPECT_EQ(256, first->get_height());
  ASSERT_TRUE(first->get_music());
  EXPECT_EQ(4u, first->get_music()->get_size());
  first->start(0);
  first->skip();
  first->update(1000);
  EXPECT_TRUE(first->is_done());
  second->start(0);
  EXPECT_FALSE(second->is_done());
}
