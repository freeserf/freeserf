/*
 * interface.cc - Top-level GUI interface
 *
 * Copyright (C) 2013-2018  Jon Lund Steffensen <jonlst@gmail.com>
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

#include "src/interface.h"

#include <algorithm>
#include <vector>
#include <iostream>
#include <fstream>
#include <memory>
#include <string>
#include <utility>

#include "src/misc.h"
#include "src/human-controller.h"
#include "src/debug.h"
#include "src/data.h"
#include "src/audio.h"
#include "src/freeserf_endian.h"
#include "src/freeserf.h"
#include "src/popup.h"
#include "src/game-init.h"
#include "src/intro.h"
#include "src/advanced-box.h"
#include "src/settings.h"
#include "src/data-source-mixed.h"
#include "src/viewport.h"
#include "src/notification.h"
#include "src/panel.h"
#include "src/savegame.h"
#include "src/translation.h"

// Interval between automatic save games

Interface::Interface()
  : building_road_valid_dir(0)
  , return_pos(0) {
  displayed = true;

  game = nullptr;

  map_cursor_pos = 0;
  map_cursor_type = (CursorType)0;
  build_possibility = BuildPossibilityNone;

  player = nullptr;

  /* Settings */
  message_level = 3;
  message_waiting = false;
  message_opened = false;
  return_arrow = false;
  invert_scrolling = false;
  large_numbers = false;
  stock_box_occupied = false;
  autosave_minutes = 0;
  autosave_last_ticks = 0;
  autosave_last_game_tick = 0;
  return_timeout = 0;

  selected_stat_scale = StatScale30Min;
  selected_stat_aspect = StatAspectAll;
  selected_stat_resource = Resource::Type::TypePlank;

  map_cursor_sprites[0].sprite = 32;
  map_cursor_sprites[1].sprite = 33;
  map_cursor_sprites[2].sprite = 33;
  map_cursor_sprites[3].sprite = 33;
  map_cursor_sprites[4].sprite = 33;
  map_cursor_sprites[5].sprite = 33;
  map_cursor_sprites[6].sprite = 33;

  last_const_tick = 0;

  show_fps = false;
  fps = 0;
  fps_frames = 0;
  fps_start = 0;

  viewport = nullptr;
  panel = nullptr;
  popup = nullptr;
  init_box = nullptr;
  intro = nullptr;
  advanced_box = nullptr;
  notification_box = nullptr;

  GameManager::get_instance().add_handler(this);
  set_game(GameManager::get_instance().get_current_game());
}

Interface::~Interface() {
  GameManager::get_instance().del_handler(this);
  set_game(nullptr);

  delete viewport;
  delete panel;
  delete popup;
  delete init_box;
  delete intro;
  delete advanced_box;
  delete notification_box;
}

Viewport *
Interface::get_viewport() {
  return viewport;
}

PanelBar *
Interface::get_panel_bar() {
  return panel;
}

PopupBox *
Interface::get_popup_box() {
  return popup;
}

/* Open popup box */
void
Interface::open_popup(int box) {
  if (popup == nullptr) {
    popup = new PopupBox(this);
    add_float(popup, 0, 0);
  }
  layout();
  popup->show((PopupBox::Type)box);
  if (panel != nullptr) {
    panel->update();
  }
}

/* Close the current popup. */
void
Interface::close_popup() {
  if (popup == nullptr) {
    return;
  }
  popup->hide();
  del_float(popup);
  delete popup;
  popup = nullptr;
  update_map_cursor_pos(map_cursor_pos);
  if (panel != nullptr) {
    panel->update();
  }
}

/* Open box for starting a new game */
void
Interface::open_game_init() {
  if (init_box == nullptr) {
    init_box = new GameInitBox(this);
    add_float(init_box, 0, 0);
  }
  init_box->set_displayed(true);
  init_box->set_enabled(true);
  if (panel != nullptr) {
    panel->set_displayed(false);
  }
  viewport->set_enabled(false);
  layout();
}

void
Interface::apply_settings() {
  Settings &settings = Settings::get_instance();

  Audio &audio = Audio::get_instance();
  Audio::PPlayer music = audio.get_music_player();
  /* Without a setting the current state stays. */
  if (music) {
    music->enable(settings.get("options", "music", music->is_enabled()));
  }
  Audio::PPlayer sound = audio.get_sound_player();
  if (sound) {
    sound->enable(settings.get("options", "sound", sound->is_enabled()));
  }
  Audio::VolumeController *volume = audio.get_volume_controller();
  if (volume != nullptr) {
    int current = static_cast<int>(volume->get_volume() * 100.f + 0.5f);
    volume->set_volume(settings.get("options", "volume", current) / 100.f);
  }

  /* Messages: 3 all, 2 most, 1 few, 0 none. */
  message_level = std::max(0, std::min(3, settings.get("options", "messages",
                                                       message_level)));

  invert_scrolling = settings.get("advanced", "invert_scrolling", false);
  large_numbers = settings.get("advanced", "large_numbers", false);
  stock_box_occupied = settings.get("advanced", "stock_box_occupied", false);
  autosave_minutes = settings.get("advanced", "autosave", 0u);
  Translation::get_instance().set_language(
    settings.get("advanced", "language", std::string()));

  /* Original special click: right button held while left is clicked. */
  SpecialClickMode special_click_mode = SpecialClickMode::CombinedButtons;
  if (settings.get("advanced", "special_click", std::string()) ==
      "right_only") {
    special_click_mode = SpecialClickMode::RightButtonOnly;
  }
  EventLoop::get_instance().set_special_click_mode(special_click_mode);

  /* Data source of each category, by name (DOS, Amiga, Custom). */
  static const char *data_keys[] = { "graphics", "sound", "music" };
  for (int cat = 0; cat < DataSourceMixed::CategoryCount; cat++) {
    std::string name = settings.get("data", data_keys[cat], std::string());
    DataSourceMixed::Kind kind =
      DataSourceMixed::get_kind_from_name(name);
    if (kind != DataSourceMixed::KindCount) {
      select_data_source(cat, kind);
    }
  }
}

void
Interface::store_settings() {
  Settings &settings = Settings::get_instance();

  Audio &audio = Audio::get_instance();
  Audio::PPlayer music = audio.get_music_player();
  if (music) settings.set("options", "music", music->is_enabled());
  Audio::PPlayer sound = audio.get_sound_player();
  if (sound) settings.set("options", "sound", sound->is_enabled());
  Audio::VolumeController *volume = audio.get_volume_controller();
  if (volume != nullptr) {
    settings.set("options", "volume",
                 static_cast<int>(volume->get_volume() * 100.f + 0.5f));
  }
  settings.set("options", "fullscreen",
               Graphics::get_instance().is_fullscreen());

  settings.set("options", "messages", message_level);

  settings.set("advanced", "invert_scrolling", invert_scrolling);
  settings.set("advanced", "large_numbers", large_numbers);
  settings.set("advanced", "stock_box_occupied", stock_box_occupied);
  settings.set("advanced", "autosave", autosave_minutes);
  settings.set("advanced", "language",
               Translation::get_instance().get_language());
  std::string special_click = "combined";
  if (EventLoop::get_instance().get_special_click_mode() ==
      SpecialClickMode::RightButtonOnly) {
    special_click = "right_only";
  }
  settings.set("advanced", "special_click", special_click);
  if (Data::get_instance().get_mixed_source()) {
    settings.set("data", "graphics", get_data_source_name(0));
    settings.set("data", "sound", get_data_source_name(1));
    settings.set("data", "music", get_data_source_name(2));
  }

  settings.save();
}

void
Interface::open_advanced() {
  if (advanced_box == nullptr) {
    advanced_box = new AdvancedBox(this);
    add_float(advanced_box, 0, 0);
  }
  advanced_box->set_displayed(true);
  advanced_box->set_enabled(true);
  if (panel != nullptr) {
    panel->set_enabled(false);
  }
  viewport->set_enabled(false);
  layout();
}

void
Interface::close_advanced() {
  if (advanced_box != nullptr) {
    advanced_box->set_displayed(false);
    del_float(advanced_box);
    delete advanced_box;
    advanced_box = nullptr;
  }
  if (panel != nullptr) {
    panel->set_enabled(true);
  }
  viewport->set_enabled(true);
  close_popup();
  layout();
  store_settings();
}

bool
Interface::open_intro() {
  Intro *new_intro = new Intro();
  if (!new_intro->load()) {
    delete new_intro;
    return false;
  }
  intro = new_intro;
  add_float(intro, 0, 0);
  intro->set_displayed(true);
  intro->set_enabled(true);
  if (panel != nullptr) {
    panel->set_displayed(false);
  }
  viewport->set_enabled(false);
  layout();
  intro->start();
  return true;
}

void
Interface::close_intro() {
  if (intro == nullptr) {
    return;
  }
  /* The game music again, before the music of the intro is freed. */
  Audio::PPlayer player = Audio::get_instance().get_music_player();
  if (player) {
    player->play_track(Audio::TypeMidiTrack0);
  }
  intro->set_displayed(false);
  del_float(intro);
  delete intro;
  intro = nullptr;
  if (panel != nullptr) {
    panel->set_displayed(true);
    panel->set_enabled(true);
  }
  viewport->set_enabled(true);
  layout();
}

void
Interface::close_game_init() {
  if (init_box != nullptr) {
    init_box->set_displayed(false);
    del_float(init_box);
    delete init_box;
    init_box = nullptr;
  }
  if (panel != nullptr) {
    panel->set_displayed(true);
    panel->set_enabled(true);
  }
  viewport->set_enabled(true);
  layout();

  update_map_cursor_pos(map_cursor_pos);
}

/* Open box for next message in the message queue */
void
Interface::open_message() {
  if (!player->has_notification()) {
    play_sound(Audio::TypeSfxClick);
    return;
  } else if (!return_arrow) {
    return_arrow = true;
    MapPos pos = viewport->get_current_map_pos();
    return_pos = pos;
  }

  Message message = player->pop_notification();

  if (message.type == Message::TypeCallToMenu) {
    /* TODO */
  }

  if (notification_box == nullptr) {
    notification_box = new NotificationBox(this);
    add_float(notification_box, 0, 0);
  }
  notification_box->show(message);
  layout();

  if (BIT_TEST(0x8f3fe, message.type)) {
    /* Move screen to new position */
    viewport->move_to_map_pos(message.pos);
    update_map_cursor_pos(message.pos);
  }

  message_opened = true;
  return_timeout = 60*TICKS_PER_SEC;
  play_sound(Audio::TypeSfxClick);
}

/* Whether a message of the type is shown at the message level: some
   always, the others from all (3), most (2) or few (1) messages. */
bool
Interface::shows_message(Message::Type type) const {
  /* The least level that shows the type, 0 always (the config bits of the
     original, 3 to 5, for the levels 3 to 1). */
  const int least_level[] = {
    4, 1, 1, 1, 2, 0, 2, 3, 2, 1,
    1, 1, 2, 2, 2, 2, 0, 0, 0, 0
  };
  return message_level >= least_level[type];
}

void
Interface::return_from_message() {
  if (return_arrow) {
    return_arrow = false;

    return_timeout = 0;
    viewport->move_to_map_pos(return_pos);

    if ((popup != nullptr) && (popup->get_box() == PopupBox::TypeMessage)) {
      close_popup();
    }
    play_sound(Audio::TypeSfxClick);
  }
}

void
Interface::close_message() {
  if (notification_box == nullptr) {
    return;
  }

  notification_box->set_displayed(false);
  del_float(notification_box);
  delete notification_box;
  notification_box = nullptr;
  layout();
}

/* Return the cursor type and various related values of a MapPos. */
void
Interface::get_map_cursor_type(const Player *player_, MapPos pos,
                               BuildPossibility *bld_possibility,
                               CursorType *cursor_type) {
  PMap map = game->get_map();
  if (player_ == nullptr) {
    *bld_possibility = BuildPossibilityNone;
    *cursor_type = CursorTypeClear;
    return;
  }

  if (game->can_build_castle(pos, player_)) {
    *bld_possibility = BuildPossibilityCastle;
  } else if (game->can_player_build(pos, player_) &&
       Map::map_space_from_obj[map->get_obj(pos)] ==
         Map::SpaceOpen &&
       (game->can_build_flag(map->move_down_right(pos), player_) ||
         map->has_flag(map->move_down_right(pos)))) {
    if (game->can_build_mine(pos)) {
      *bld_possibility = BuildPossibilityMine;
    } else if (game->can_build_large(pos)) {
      *bld_possibility = BuildPossibilityLarge;
    } else if (game->can_build_small(pos)) {
      *bld_possibility = BuildPossibilitySmall;
    } else if (game->can_build_flag(pos, player_)) {
      *bld_possibility = BuildPossibilityFlag;
    } else {
      *bld_possibility = BuildPossibilityNone;
    }
  } else if (game->can_build_flag(pos, player_)) {
    *bld_possibility = BuildPossibilityFlag;
  } else {
    *bld_possibility = BuildPossibilityNone;
  }

  if (map->get_obj(pos) == Map::ObjectFlag &&
    map->get_owner(pos) == player_->get_index()) {
    if (game->can_demolish_flag(pos, player_)) {
      *cursor_type = CursorTypeRemovableFlag;
    } else {
      *cursor_type = CursorTypeFlag;
    }
  } else if (!map->has_building(pos) &&
             !map->has_flag(pos)) {
    int paths = map->paths(pos);
    if (paths == 0) {
      if (map->get_obj(map->move_down_right(pos)) ==
          Map::ObjectFlag) {
        *cursor_type = CursorTypeClearByFlag;
      } else if (map->paths(map->move_down_right(pos)) == 0) {
        *cursor_type = CursorTypeClear;
      } else {
        *cursor_type = CursorTypeClearByPath;
      }
    } else if (map->get_owner(pos) == player_->get_index()) {
      *cursor_type = CursorTypePath;
    } else {
      *cursor_type = CursorTypeNone;
    }
  } else if ((map->get_obj(pos) == Map::ObjectSmallBuilding ||
              map->get_obj(pos) == Map::ObjectLargeBuilding) &&
             map->get_owner(pos) == player_->get_index()) {
    Building *bld = game->get_building_at_pos(pos);
    if (!bld->is_burning()) {
      *cursor_type = CursorTypeBuilding;
      /* The build button offers the site's size for replacing the
         building by a special click (as in the original game). */
      switch (game->get_replace_site_class(pos, player_)) {
        case 0: *bld_possibility = BuildPossibilityMine; break;
        case 1: *bld_possibility = BuildPossibilitySmall; break;
        case 2: *bld_possibility = BuildPossibilityLarge; break;
        default: break;
      }
    } else {
      *cursor_type = CursorTypeNone;
    }
  } else {
    *cursor_type = CursorTypeNone;
  }
}

/* Update the interface_t object with the information returned
   in get_map_cursor_type(). */
void
Interface::determine_map_cursor_type() {
  get_map_cursor_type(player, map_cursor_pos, &build_possibility,
                      &map_cursor_type);
}

/* Update the interface_t object with the information returned
   in get_map_cursor_type(). This is sets the appropriate values
   when the player interface is in road construction mode. */
void
Interface::determine_map_cursor_type_road() {
  PMap map = game->get_map();
  MapPos pos = map_cursor_pos;
  int h = map->get_height(pos);
  int valid_dir = 0;

  for (Direction d : cycle_directions_cw()) {
    int sprite = 0;

    if (building_road.is_undo(d)) {
      sprite = 45; /* undo */
      valid_dir |= BIT(d);
    } else if (map->is_road_segment_valid(pos, d)) {
      if (building_road.is_valid_extension(map.get(), d)) {
        int h_diff = map->get_height(map->move(pos, d)) - h;
        sprite = 39 + h_diff; /* height indicators */
        valid_dir |= BIT(d);
      } else {
        sprite = 44;
      }
    } else if (game->can_join_road(pos, d, player) &&
               building_road.is_valid_extension(map.get(), d)) {
      /* An existing road can be joined by a special click. */
      int h_diff = map->get_height(map->move(pos, d)) - h;
      sprite = 39 + h_diff;
      valid_dir |= BIT(d);
    } else {
      sprite = 44; /* striped */
    }
    map_cursor_sprites[d+1].sprite = sprite;
  }

  building_road_valid_dir = valid_dir;
}

/* Set the appropriate sprites for the panel buttons and the map cursor. */
void
Interface::update_interface() {
  if (!building_road.is_valid()) {
    switch (map_cursor_type) {
    case CursorTypeNone:
      map_cursor_sprites[0].sprite = 32;
      map_cursor_sprites[2].sprite = 33;
      break;
    case CursorTypeFlag:
      map_cursor_sprites[0].sprite = 51;
      map_cursor_sprites[2].sprite = 33;
      break;
    case CursorTypeRemovableFlag:
      map_cursor_sprites[0].sprite = 51;
      map_cursor_sprites[2].sprite = 33;
      break;
    case CursorTypeBuilding:
      map_cursor_sprites[0].sprite = 32;
      map_cursor_sprites[2].sprite = 33;
      break;
    case CursorTypePath:
      map_cursor_sprites[0].sprite = 52;
      map_cursor_sprites[2].sprite = 33;
      if (build_possibility != BuildPossibilityNone) {
        map_cursor_sprites[0].sprite = 47;
      }
      break;
    case CursorTypeClearByFlag:
      if (build_possibility < BuildPossibilityMine) {
        map_cursor_sprites[0].sprite = 32;
        map_cursor_sprites[2].sprite = 33;
      } else {
        map_cursor_sprites[0].sprite = 46 + build_possibility;
        map_cursor_sprites[2].sprite = 33;
      }
      break;
    case CursorTypeClearByPath:
      if (build_possibility != BuildPossibilityNone) {
        map_cursor_sprites[0].sprite = 46 + build_possibility;
        if (build_possibility == BuildPossibilityFlag) {
          map_cursor_sprites[2].sprite = 33;
        } else {
          map_cursor_sprites[2].sprite = 47;
        }
      } else {
        map_cursor_sprites[0].sprite = 32;
        map_cursor_sprites[2].sprite = 33;
      }
      break;
    case CursorTypeClear:
      if (build_possibility) {
        if (build_possibility == BuildPossibilityCastle) {
          map_cursor_sprites[0].sprite = 50;
        } else {
          map_cursor_sprites[0].sprite = 46 + build_possibility;
        }
        if (build_possibility == BuildPossibilityFlag) {
          map_cursor_sprites[2].sprite = 33;
        } else {
          map_cursor_sprites[2].sprite = 47;
        }
      } else {
        map_cursor_sprites[0].sprite = 32;
        map_cursor_sprites[2].sprite = 33;
      }
      break;
    default:
      NOT_REACHED();
      break;
    }
  }

  if (panel != nullptr) {
    panel->update();
  }
}

void
Interface::set_game(PGame new_game) {
  if (viewport != nullptr) {
    del_float(viewport);
    delete viewport;
    viewport = nullptr;
  }

  human_controller.reset();
  player = nullptr;
  game = std::move(new_game);
  autosave_last_ticks = EventLoop::get_instance().get_ticks();
  autosave_last_game_tick = 0;

  if (game) {
    viewport = new Viewport(this, game->get_map());
    viewport->set_displayed(true);
    add_float(viewport, 0, 0);
  }

  layout();

  set_player(0);
}

/* Move the view and the map cursor to the player's castle (special click
   on the map button, as viewport_move_to_castle of the original). */
void
Interface::move_to_castle() {
  if (!game || (player == nullptr)) {
    return;
  }

  for (Building *building : game->get_player_buildings(player)) {
    if (building->get_type() == Building::TypeCastle) {
      update_map_cursor_pos(building->get_position());
      viewport->move_to_map_pos(map_cursor_pos);
      return;
    }
  }
}

void
Interface::set_player(unsigned int player_index) {
  /* Nothing to do for the current player (checked before the panel is
     removed, or it would not be created again). */
  if (game && (player != nullptr) && (panel != nullptr) &&
      (player_index == player->get_index())) {
    return;
  }

  if (panel != nullptr) {
    del_float(panel);
    delete panel;
    panel = nullptr;
  }

  if (!game) {
    human_controller.reset();
    player = nullptr;
    return;
  }

  player = game->get_player(player_index);
  human_controller.reset(player ? new HumanController(game.get(), *player)
                                : nullptr);

  /* Move viewport to initial position */
  MapPos init_pos = game->get_map()->pos(0, 0);

  if (player != NULL) {
    panel = new PanelBar(this);
    panel->set_displayed(true);
    add_float(panel, 0, 0);
    layout();

    for (Building *building : game->get_player_buildings(player)) {
      if (building->get_type() == Building::TypeCastle) {
        init_pos = building->get_position();
      }
    }
  }

  update_map_cursor_pos(init_pos);
  viewport->move_to_map_pos(map_cursor_pos);
}

Color
Interface::get_player_color(unsigned int player_index) {
  Player::Color player_color = game->get_player(player_index)->get_color();
  Color color(player_color.red, player_color.green, player_color.blue);
  return color;
}

void
Interface::update_map_cursor_pos(MapPos pos) {
  map_cursor_pos = pos;
  if (building_road.is_valid()) {
    determine_map_cursor_type_road();
  } else {
    determine_map_cursor_type();
  }
  update_interface();
}

/* Start road construction mode for player interface. */
void
Interface::build_road_begin() {
  determine_map_cursor_type();

  if (map_cursor_type != CursorTypeFlag &&
      map_cursor_type != CursorTypeRemovableFlag) {
    update_interface();
    return;
  }

  building_road.invalidate();
  building_road.start(map_cursor_pos);
  update_map_cursor_pos(map_cursor_pos);

  panel->update();
}

/* End road construction mode for player interface. */
void
Interface::build_road_end() {
  map_cursor_sprites[1].sprite = 33;
  map_cursor_sprites[2].sprite = 33;
  map_cursor_sprites[3].sprite = 33;
  map_cursor_sprites[4].sprite = 33;
  map_cursor_sprites[5].sprite = 33;
  map_cursor_sprites[6].sprite = 33;

  building_road.invalidate();
  update_map_cursor_pos(map_cursor_pos);

  panel->update();
}

/* Build a single road segment. Return -1 on fail, 0 on successful
   construction, and 1 if this segment completed the path. */
int
Interface::build_road_segment(Direction dir, bool special) {
  if (!building_road.is_extendable()) {
    /* Max length reached */
    return -1;
  }

  /* A step onto an existing road (paths, no flag) joins it with a special
     click, as in the original game: a flag is built there, which splits
     that road, and the new road ends at it. A normal click is refused. */
  PMap map = game->get_map();
  MapPos target = map->move(map_cursor_pos, dir);
  if (map->paths(target) != 0 && !map->has_flag(target)) {
    if (!special || !game->can_join_road(map_cursor_pos, dir, player)) {
      return -1;
    }
    if (!get_actions().build_flag(target)) {
      return -1;
    }
  }

  building_road.extend(dir);

  MapPos dest;
  int r = game->can_build_road(building_road, player, &dest, NULL);
  if (r <= 0) {
    /* Invalid construction, undo. */
    return remove_road_segment();
  }

  if (game->get_map()->get_obj(dest) == Map::ObjectFlag) {
    /* Existing flag at destination, try to connect. */
    if (!get_actions().build_road(building_road)) {
      build_road_end();
      return -1;
    } else {
      build_road_end();
      update_map_cursor_pos(dest);
      return 1;
    }
  } else if (game->get_map()->paths(dest) == 0) {
    /* No existing paths at destination, build segment. A special click
       also builds a flag there and finishes the road. */
    if (special && game->can_build_flag(dest, player) &&
        get_actions().build_flag(dest)) {
      bool built = get_actions().build_road(building_road);
      build_road_end();
      update_map_cursor_pos(dest);
      return built ? 1 : -1;
    }

    update_map_cursor_pos(dest);

    /* TODO Pathway scrolling */
  } else {
    return -1;
  }

  return 0;
}

int
Interface::remove_road_segment() {
  MapPos dest = building_road.get_source();
  int res = 0;
  building_road.undo();
  if (building_road.get_length() == 0 ||
      game->can_build_road(building_road, player, &dest, NULL) == 0) {
    /* Road construction is no longer valid, abort. */
    build_road_end();
    res = -1;
  }

  update_map_cursor_pos(dest);

  /* TODO Pathway scrolling */

  return res;
}

/* Extend currently constructed road with an array of directions. */
int
Interface::extend_road(const Road &road) {
  Road old_road = building_road;
  for (const Direction dir : road.get_dirs()) {
    int r = build_road_segment(dir);
    if (r < 0) {
      building_road = old_road;
      return -1;
    } else if (r == 1) {
      building_road.invalidate();
      return 1;
    }
  }

  return 0;
}

void
Interface::demolish_object() {
  determine_map_cursor_type();

  if (map_cursor_type == CursorTypeRemovableFlag) {
    play_sound(Audio::TypeSfxClick);
    get_actions().demolish_flag(map_cursor_pos);
  } else if (map_cursor_type == CursorTypeBuilding) {
    Building *building = game->get_building_at_pos(map_cursor_pos);

    if (building->is_done() &&
        (building->get_type() == Building::TypeHut ||
         building->get_type() == Building::TypeTower ||
         building->get_type() == Building::TypeFortress)) {
      /* TODO */
    }

    play_sound(Audio::TypeSfxAhhh);
    get_actions().demolish_building(map_cursor_pos);
  } else {
    play_sound(Audio::TypeSfxNotAccepted);
    update_interface();
  }
}

/* Build new flag. */
void
Interface::build_flag() {
  if (!get_actions().build_flag(map_cursor_pos)) {
    play_sound(Audio::TypeSfxNotAccepted);
    return;
  }

  update_map_cursor_pos(map_cursor_pos);
}

/* Build a new building. */
void
Interface::build_building(Building::Type type, bool special) {
  if (map_cursor_type == CursorTypeBuilding) {
    /* Only a special click replaces the building at the cursor. */
    if (!special) {
      return;
    }
    if (!get_actions().replace_building(map_cursor_pos, type)) {
      play_sound(Audio::TypeSfxNotAccepted);
      return;
    }
    play_sound(Audio::TypeSfxAccepted);
    close_popup();
    determine_map_cursor_type();
    return;
  }

  if (!get_actions().build_building(map_cursor_pos, type)) {
    play_sound(Audio::TypeSfxNotAccepted);
    return;
  }

  play_sound(Audio::TypeSfxAccepted);
  close_popup();

  /* Move cursor to flag. */
  MapPos flag_pos = game->get_map()->move_down_right(map_cursor_pos);
  update_map_cursor_pos(flag_pos);
}

/* Build castle. */
void
Interface::build_castle() {
  if (!get_actions().build_castle(map_cursor_pos)) {
    play_sound(Audio::TypeSfxNotAccepted);
    return;
  }

  play_sound(Audio::TypeSfxAccepted);
  update_map_cursor_pos(map_cursor_pos);
}

void
Interface::build_road() {
  bool r = get_actions().build_road(building_road);
  if (!r) {
    play_sound(Audio::TypeSfxNotAccepted);
    get_actions().demolish_flag(map_cursor_pos);
  } else {
    play_sound(Audio::TypeSfxAccepted);
    build_road_end();
  }
}

void
Interface::update_map_height(MapPos pos, void *data) {
  Interface *interface = reinterpret_cast<Interface*>(data);
  interface->viewport->redraw_map_pos(pos);
}

void
Interface::internal_draw() {
}

void
Interface::layout() {
  int panel_x = 0;
  int panel_y = height;

  if (panel != nullptr) {
    int panel_width = 352;
    int panel_height = 40;
    panel_x = (width - panel_width) / 2;
    panel_y = height - panel_height;
    panel->move_to(panel_x, panel_y);
    panel->set_size(panel_width, panel_height);
  }

  if (popup != nullptr) {
    int popup_width = 144;
    int popup_height = 160;
    int popup_x = (width - popup_width) / 2;
    int popup_y = (height - popup_height) / 2;
    popup->move_to(popup_x, popup_y);
    popup->set_size(popup_width, popup_height);
  }

  if (intro != nullptr) {
    intro->move_to(0, 0);
    intro->set_size(width, height);
  }

  if (init_box != nullptr) {
    int init_box_width = 360;
    int init_box_height = 256;
    int init_box_x = (width - init_box_width) / 2;
    int init_box_y = (height - init_box_height) / 2;
    init_box->move_to(init_box_x, init_box_y);
    init_box->set_size(init_box_width, init_box_height);
  }

  if (advanced_box != nullptr) {
    advanced_box->move_to((width - AdvancedBox::kWidth) / 2,
                          (height - AdvancedBox::kHeight) / 2);
  }

  if (notification_box != nullptr) {
    int notification_box_width = 200;
    int notification_box_height = 88;
    int notification_box_x = panel_x + 40;
    int notification_box_y = panel_y - notification_box_height;
    notification_box->move_to(notification_box_x, notification_box_y);
    notification_box->set_size(notification_box_width, notification_box_height);
  }

  if (viewport != nullptr) {
    /* The map view is magnified further than the panel and the boxes. */
    float map_zoom = Graphics::get_instance().get_map_zoom();
    viewport->set_zoom(map_zoom);
    viewport->set_size(
      static_cast<int>(static_cast<float>(width) / map_zoom + 0.5f),
      static_cast<int>(static_cast<float>(height) / map_zoom + 0.5f));
  }

  set_redraw();
}

/* Random ambient sounds: birds by the trees in view, waves louder with
   more water in view and a faint wind (Amiga play_ambient_sounds
   @0xa494). */
void
Interface::play_ambient_sounds() {
  if (viewport == nullptr) {
    return;
  }

  Audio &audio = Audio::get_instance();
  int r = random.random();

  int trees = viewport->get_trees_in_view();
  if (trees != 0 && (r & 0x3ff) <= trees) {
    audio.enqueue_sfx(Audio::TypeSfxBirdChirp0 + (r & 0xc));
  }

  int water = viewport->get_water_in_view();
  if (water != 0 && (r & 0xf00) == 0) {
    audio.set_sfx_volume(Audio::TypeSfxWaves, std::min(water >> 2, 30) + 2);
    audio.enqueue_sfx(Audio::TypeSfxWaves);
  }

  if ((r & 0x3000) == 0) {
    audio.set_sfx_volume(Audio::TypeSfxWind, (r & 1) + 1);
    audio.enqueue_sfx(Audio::TypeSfxWind);
  }
}

/* Whether a source has data of the category: custom data often has no
   sounds and no music. */
static bool
source_has(const DataSourceMixed &mixed, DataSourceMixed::Category category,
           DataSourceMixed::Kind kind) {
  Data::PSource source = mixed.get_source(kind);
  if (!source) return false;
  switch (category) {
    case DataSourceMixed::CategorySound:
      return source->get_sound(Audio::TypeSfxClick) != nullptr;
    case DataSourceMixed::CategoryMusic:
      return source->get_music_format() != Data::MusicFormatNone;
    default:
      return true;
  }
}

std::string
Interface::get_data_source_name(int category) const {
  std::shared_ptr<DataSourceMixed> mixed =
                                     Data::get_instance().get_mixed_source();
  if (!mixed) return std::string();
  return DataSourceMixed::get_kind_name(
    mixed->get_selected(static_cast<DataSourceMixed::Category>(category)));
}

/* Use another source for a category at once: the images and sounds of the
   old one are forgotten and everything is drawn again. */
void
Interface::select_data_source(int category, int kind) {
  std::shared_ptr<DataSourceMixed> mixed =
                                     Data::get_instance().get_mixed_source();
  DataSourceMixed::Category cat = static_cast<DataSourceMixed::Category>(
                                                                    category);
  DataSourceMixed::Kind k = static_cast<DataSourceMixed::Kind>(kind);
  if (!mixed || mixed->get_selected(cat) == k || !source_has(*mixed, cat, k) ||
      !mixed->select(cat, k)) {
    return;
  }
  Log::Info["interface"] << "Using the " << DataSourceMixed::get_kind_name(k)
                         << " data for category " << category;
  switch (cat) {
    case DataSourceMixed::CategoryGraphics:
      Graphics::get_instance().data_changed();
      invalidate();
      break;
    case DataSourceMixed::CategorySound:
      Audio::get_instance().data_changed(true, false);
      break;
    case DataSourceMixed::CategoryMusic:
      Audio::get_instance().data_changed(false, true);
      break;
    default:
      break;
  }
}

/* The next source that has data of the category. */
void
Interface::next_data_source(int category) {
  std::shared_ptr<DataSourceMixed> mixed =
                                     Data::get_instance().get_mixed_source();
  if (!mixed) return;
  DataSourceMixed::Category cat = static_cast<DataSourceMixed::Category>(
                                                                    category);
  int current = mixed->get_selected(cat);
  for (int i = 1; i < DataSourceMixed::KindCount; i++) {
    int kind = (current + i) % DataSourceMixed::KindCount;
    if (source_has(*mixed, cat, static_cast<DataSourceMixed::Kind>(kind))) {
      select_data_source(category, kind);
      return;
    }
  }
}

/* Advanced option: off, then every 10, 20, 30 or 60 minutes. */
void
Interface::next_language() {
  Translation &translation = Translation::get_instance();
  std::vector<std::string> languages = translation.get_languages();
  std::sort(languages.begin(), languages.end());
  languages.insert(languages.begin(), std::string());
  auto it = std::find(languages.begin(), languages.end(),
                      translation.get_language());
  size_t next = (it == languages.end()) ? 0 :
                (static_cast<size_t>(it - languages.begin()) + 1) %
                languages.size();
  translation.set_language(languages[next]);
  /* All the texts again. */
  invalidate();
}

void
Interface::next_autosave_interval() {
  static const unsigned int intervals[] = { 0, 10, 20, 30, 60 };
  const size_t count = sizeof(intervals) / sizeof(intervals[0]);
  size_t i = 0;
  while (i < count && intervals[i] != autosave_minutes) i++;
  autosave_minutes = intervals[(i + 1) % count];
  autosave_last_ticks = EventLoop::get_instance().get_ticks();
}

/* Save the game into autosave.save of the save folder when the interval
   has passed (in real time), unless nothing happened since the last
   save: the game was paused or the game init box is open. */
void
Interface::autosave() {
  if (autosave_minutes == 0) return;
  unsigned int now = EventLoop::get_instance().get_ticks();
  if (now - autosave_last_ticks < autosave_minutes * 60 * 1000) return;
  autosave_last_ticks = now;

  if (init_box != nullptr || game->get_tick() == autosave_last_game_tick) {
    return;
  }
  autosave_last_game_tick = game->get_tick();

  GameStore &store = GameStore::get_instance();
  std::string path = store.get_folder_path() + "/autosave.save";
  if (store.save(path, game.get())) {
    Log::Info["interface"] << "Game saved to " << path;
  }
}

/* Count the drawn frames and show the rate of the last second in the top
   left corner of the screen. */
void
Interface::draw_fps(Frame *frame) {
  if (!show_fps) {
    return;
  }

  fps_frames++;
  unsigned int now = EventLoop::get_instance().get_ticks();
  unsigned int elapsed = now - fps_start;
  if (elapsed >= 1000) {
    fps = static_cast<unsigned int>(fps_frames * 1000 / elapsed);
    fps_frames = 0;
    fps_start = now;
  }

  frame->draw_string(4, 4, "FPS " + std::to_string(fps), Color::black);
}

/* Called periodically when the game progresses. */
void
Interface::update() {
  /* The game waits for the intro. */
  if (intro != nullptr) {
    intro->update();
    if (intro->is_done()) {
      close_intro();
    }
    return;
  }

  Audio::get_instance().update_sfx();

  if (!game) {
    return;
  }

  game->update();
  play_ambient_sounds();
  autosave();

  /* Show the end of the game, unless a file, quit or options box is open
     (Amiga clear_serf_request_failure @0xa3aa). */
  if (game->is_game_end_pending()) {
    int box = 0;
    if ((popup != nullptr) && popup->is_displayed()) {
      box = popup->get_box();
    }
    if (!((box >= PopupBox::TypeLoadArchive &&
           box <= PopupBox::TypeDiskMsg) ||
          box == PopupBox::TypeQuitConfirm ||
          box == PopupBox::TypeNoSaveQuitConfirm ||
          box == PopupBox::TypeOptions)) {
      game->clear_game_end_pending();
      if (!game->is_paused()) {
        game->pause();
      }
      open_popup(PopupBox::TypeGameEnd);
    }
  }

  int tick_diff = game->get_const_tick() - last_const_tick;
  last_const_tick = game->get_const_tick();

  /* Clear return arrow after a timeout */
  if (return_timeout < tick_diff) {
    return_arrow = false;
    return_timeout = 0;
  } else {
    return_timeout -= tick_diff;
  }

  /* Handle newly enqueued messages */
  if ((player != nullptr) && player->has_message()) {
    player->drop_message();
    while (player->has_notification()) {
      Message message = player->peek_notification();
      if (shows_message(message.type)) {
        play_sound(Audio::TypeSfxMessage);
        message_waiting = true;
        break;
      }
      player->pop_notification();
    }
  }

  if ((player != nullptr) && message_opened) {
    message_opened = false;
    while (1) {
      if (!player->has_notification()) {
        message_waiting = false;
        break;
      }

      Message message = player->peek_notification();
      if (shows_message(message.type)) break;
      player->pop_notification();
    }
  }

  viewport->update();
  set_redraw();
}

bool
Interface::handle_key_pressed(char key, int modifier) {
  switch (key) {
    /* Interface control */
    case '\t': {
      if (modifier & 2) {
        return_from_message();
      } else {
        open_message();
      }
      break;
    }
    case 27: {
      if ((notification_box != nullptr) && notification_box->is_displayed()) {
        close_message();
      } else if ((popup != nullptr) && popup->is_displayed()) {
        close_popup();
      } else if (building_road.is_valid()) {
        build_road_end();
      }
      break;
    }

    case 'f': {
      if ((modifier & 3) == 3) {  /* Ctrl+Shift+F */
        show_fps = !show_fps;
        fps_frames = 0;
        fps_start = EventLoop::get_instance().get_ticks();
      }
      break;
    }

    /* Game speed */
    case '+': {
      game->speed_increase();
      break;
    }
    case '-': {
      game->speed_decrease();
      break;
    }
    case '0': {
      game->speed_reset();
      break;
    }
    case 'p': {
      game->pause();
      break;
    }

    /* Audio */
    case 's': {
      Audio &audio = Audio::get_instance();
      Audio::PPlayer splayer = audio.get_sound_player();
      if (splayer) {
        splayer->enable(!splayer->is_enabled());
      }
      break;
    }
    case 'm': {
      Audio &audio = Audio::get_instance();
      Audio::PPlayer splayer = audio.get_music_player();
      if (splayer) {
        splayer->enable(!splayer->is_enabled());
      }
      break;
    }

    /* Debug */
    case 'g': {
      viewport->switch_layer(Viewport::LayerGrid);
      break;
    }

    /* Game control */
    case 'b': {
      viewport->switch_layer(Viewport::LayerBuilds);
      break;
    }
    case 'j': {
      unsigned int index = game->get_next_player(player)->get_index();
      set_player(index);
      Log::Debug["main"] << "Switched to player #" << index;
      break;
    }
    case 'z':
      if (modifier & 1) {
        GameStore::get_instance().quick_save("quicksave", game.get());
      }
      break;
    case 'n':
      if (modifier & 1) {
        open_game_init();
      }
      break;
    case 'c':
      if (modifier & 1) {
        open_popup(PopupBox::TypeQuitConfirm);
      }
      break;

    default:
      return false;
  }

  return true;
}

bool
Interface::handle_event(const Event *event) {
  switch (event->type) {
    case Event::TypeResize:
      set_size(event->dx, event->dy);
      break;
    case Event::TypeUpdate:
      update();
      break;
    case Event::TypeDraw:
      draw(reinterpret_cast<Frame*>(event->object));
      draw_fps(reinterpret_cast<Frame*>(event->object));
      break;
    case Event::TypeInvalidate:
      invalidate();
      break;

    default:
      return GuiObject::handle_event(event);
      break;
  }

  return true;
}

void
Interface::on_new_game(PGame new_game) {
  set_game(new_game);
}

void
Interface::on_end_game(PGame /*game*/) {
  set_game(nullptr);
}

PlayerActions&
Interface::get_actions() const {
  return human_controller->get_actions();
}

unsigned int
Interface::get_selected_object() const {
  return human_controller->selected_object;
}

void
Interface::set_selected_object(unsigned int object) {
  human_controller->selected_object = object;
}

unsigned int
Interface::get_attack_target() const {
  return human_controller->attack_selection.target;
}

void
Interface::set_attack_target(unsigned int target) {
  human_controller->attack_selection.target = target;
}

void
Interface::prepare_attack(unsigned int target, int max_knights) {
  int knights = human_controller->prepare_attack(target);
  human_controller->attack_selection.knights = std::min(knights, max_knights);
}

const AttackOptions&
Interface::get_attack_options() const {
  return human_controller->attack_selection.options;
}

int
Interface::get_attacking_knights() const {
  return human_controller->attack_selection.knights;
}

void
Interface::change_attacking_knights(int delta) {
  auto& selection = human_controller->attack_selection;
  // Selecting a distance can exceed 100; only the increase button caps it.
  if (delta < 0) {
    selection.knights = std::max(selection.knights + delta, 0);
  } else {
    selection.knights =
        std::min(selection.knights + delta,
                 std::min(selection.options.total_knights, 100));
  }
}

void
Interface::select_attacking_knights(unsigned int distance) {
  if (distance >= 4) return;
  auto& selection = human_controller->attack_selection;
  selection.knights = 0;
  for (unsigned int i = 0; i <= distance; i++) {
    selection.knights += selection.options.knights[i];
  }
}

bool
Interface::start_attack() {
  return human_controller->start_attack();
}
