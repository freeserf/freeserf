/*
 * audio-sdlmixer.h - Music and sound effects playback using SDL_mixer.
 *
 * Copyright (C) 2015-2017  Wicked_Digger <wicked_digger@mail.ru>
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


#ifndef SRC_AUDIO_SDLMIXER_H_
#define SRC_AUDIO_SDLMIXER_H_

#include <SDL3_mixer/SDL_mixer.h>

#include <string>

#include "src/audio.h"

#include "src/event_loop.h"
#include "src/buffer.h"

class ExceptionSDLmixer : public ExceptionAudio {
 protected:
  std::string sdl_error;

 public:
  explicit ExceptionSDLmixer(const std::string &description);
  virtual ~ExceptionSDLmixer() {}

  virtual std::string get_platform() const { return "SDL_mixer"; }
};

class AudioSDL : public Audio, public Audio::VolumeController {
 protected:
  class TrackSFX : public Audio::Track {
   protected:
    MIX_Audio *chunk;

   public:
    explicit TrackSFX(MIX_Audio *chunk);
    virtual ~TrackSFX();

    virtual void play();
    virtual void play_on_channel(int channel, float volume, float ratio,
                                 int loops = 0);
  };

  class PlayerSFX : public Audio::Player,
                    public Audio::VolumeController,
                    public std::enable_shared_from_this<PlayerSFX> {
   protected:
    float volume;

   public:
    PlayerSFX();

    virtual void enable(bool enable);
    virtual Audio::PVolumeController get_volume_controller() {
      return shared_from_this();
    }
    virtual Audio::PTrack load_track(PBuffer data);
    virtual void stop();

   protected:
    virtual Audio::PTrack create_track(int track_id);

   public:
    virtual float get_volume();
    virtual void set_volume(float volume);
    virtual void volume_up();
    virtual void volume_down();
  };

  class TrackMIDI : public Audio::Track {
   protected:
    PBuffer data;
    MIX_Audio *chunk;

   public:
    explicit TrackMIDI(PBuffer data, MIX_Audio *chunk);
    virtual ~TrackMIDI();

    virtual void play();
  };

  class PlayerMIDI : public Audio::Player,
                     public Audio::VolumeController,
                     public std::enable_shared_from_this<PlayerMIDI> {
   protected:
    TypeMidi current_track;

   public:
    PlayerMIDI();
    virtual ~PlayerMIDI();

    virtual Audio::PTrack play_track(int track_id);
    virtual void enable(bool enable);
    virtual Audio::PVolumeController get_volume_controller() {
      return shared_from_this();
    }
    /* Play the current track again from the new data. */
    virtual void clear_cache();
    virtual Audio::PTrack load_track(PBuffer data);
    virtual void stop();

   protected:
    virtual Audio::PTrack create_track(int track_id);

   public:
    virtual float get_volume();
    virtual void set_volume(float volume);
    virtual void volume_up();
    virtual void volume_down();

   protected:
    static PlayerMIDI *current_midi_player;
    static void SDLCALL music_finished_hook(void *userdata, MIX_Track *track);
    void music_finished();

    friend class TrackMIDI;
  };

 protected:
  Audio::PPlayer sfx_player;
  Audio::PPlayer midi_player;

  void init_mixer();

 public:
  /* Common audio. */
  AudioSDL();
  virtual ~AudioSDL();

  virtual Audio::VolumeController *get_volume_controller() { return this; }
  virtual Audio::PPlayer get_sound_player() { return sfx_player; }
  virtual Audio::PPlayer get_music_player() { return midi_player; }
  virtual void data_changed(bool sounds, bool music);

 public:
  virtual float get_volume();
  virtual void set_volume(float volume);
  virtual void volume_up();
  virtual void volume_down();
};

#endif  // SRC_AUDIO_SDLMIXER_H_
