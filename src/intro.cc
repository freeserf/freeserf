/*
 * intro.cc - Intro screen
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

#include "src/intro.h"

#include <algorithm>

#include "src/event_loop.h"
#include "src/gfx.h"

Intro::Intro() : canvas(nullptr) {}

Intro::~Intro() {
  delete canvas;
  auto sound_player = Audio::get_instance().get_sound_player();
  if (sound_player) sound_player->stop();
}

bool
Intro::load() {
  auto source = Data::get_instance().get_data_source();
  player = source ? source->get_intro() : nullptr;
  return player != nullptr;
}

void
Intro::start() {
  if (!player) return;
  auto music_player = Audio::get_instance().get_music_player();
  PBuffer music = player->get_music();
  if (music && music_player && music_player->is_enabled()) {
    music_track = music_player->load_track(music);
    if (music_track) music_track->play();
  }
  player->start(EventLoop::get_instance().get_ticks());
  play_sounds();
  set_redraw();
}

void
Intro::play_sounds() {
  auto sound_player = Audio::get_instance().get_sound_player();
  if (sound_player && sound_player->is_enabled()) {
    for (const auto& sound : player->get_sounds()) {
      if (sound.type == IntroPlayer::Sound::StopAll) {
        sound_player->stop();
        continue;
      }
      Audio::PTrack& track = sound_tracks[sound.id];
      if (!track) track = sound_player->load_track(sound.data);
      if (track) track->play_on_channel(sound.channel, sound.volume, 1.f,
                                        sound.loops);
    }
  }
  player->clear_sounds();
}

void
Intro::update() {
  if (!player) return;
  player->update(EventLoop::get_instance().get_ticks());
  play_sounds();
  set_redraw();
}

void
Intro::invalidate() {
  delete canvas;
  canvas = nullptr;
  GuiObject::invalidate();
}

void
Intro::internal_draw() {
  frame->fill_rect(0, 0, width, height, Color(0, 0, 0));
  if (!player) return;
  int image_width = player->get_width();
  int image_height = player->get_height();
  if (!canvas)
    canvas = Graphics::get_instance().create_frame(image_width, image_height);
  canvas->draw_pixels(0, 0, image_width, image_height,
                      const_cast<uint32_t*>(player->get_pixels().data()));
  int draw_height = std::min(height, width * 3 / 4);
  int draw_width = draw_height * 4 / 3;
  frame->draw_frame_scaled((width - draw_width) / 2,
                           (height - draw_height) / 2,
                           draw_width, draw_height, canvas, image_width,
                           image_height);
}

bool
Intro::handle_click_left(int /*x*/, int /*y*/) {
  if (player) player->skip();
  return true;
}

bool
Intro::handle_click_right(int /*x*/, int /*y*/) {
  return true;
}

bool
Intro::handle_dbl_click(int /*x*/, int /*y*/, Event::Button /*button*/) {
  return true;
}

bool
Intro::handle_key_pressed(char /*key*/, int /*modifier*/) {
  if (player) player->skip();
  return true;
}
