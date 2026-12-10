/*
 * interface.h - Top-level GUI interface
 *
 * Copyright (C) 2013  Jon Lund Steffensen <jonlst@gmail.com>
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

#ifndef SRC_INTERFACE_H_
#define SRC_INTERFACE_H_

#include <memory>
#include <string>

#include "src/misc.h"
#include "src/random.h"
#include "src/map.h"
#include "src/player.h"
#include "src/building.h"
#include "src/gui.h"
#include "src/game-manager.h"

static const unsigned int map_building_sprite[] = {
  0, 0xa7, 0xa8, 0xae, 0xa9,
  0xa3, 0xa4, 0xa5, 0xa6,
  0xaa, 0xc0, 0xab, 0x9a, 0x9c, 0x9b, 0xbc,
  0xa2, 0xa0, 0xa1, 0x99, 0x9d, 0x9e, 0x98, 0x9f, 0xb2
};

class HumanController;
class PlayerActions;
class Viewport;
class PanelBar;
class PopupBox;
class GameInitBox;
class Intro;
class AdvancedBox;
class NotificationBox;

class Interface : public GuiObject, public GameManager::Handler {
 public:
  typedef enum CursorType {
    CursorTypeNone = 0,
    CursorTypeFlag,
    CursorTypeRemovableFlag,
    CursorTypeBuilding,
    CursorTypePath,
    CursorTypeClearByFlag,
    CursorTypeClearByPath,
    CursorTypeClear
  } CursorType;

  typedef enum BuildPossibility {
    BuildPossibilityNone = 0,
    BuildPossibilityFlag,
    BuildPossibilityMine,
    BuildPossibilitySmall,
    BuildPossibilityLarge,
    BuildPossibilityCastle,
  } BuildPossibility;

  typedef enum StatAspect {
    StatAspectAll = 0,
    StatAspectLand,
    StatAspectBuildings,
    StatAspectMilitary
  } StatAspect;

  typedef enum StatScale {
    StatScale30Min = 0,
    StatScale60Min,
    StatScale600Min,
    StatScale3000Min
  } StatScale;

 protected:
  typedef struct SpriteLoc {
    int sprite;
    int x, y;
  } SpriteLoc;

 protected:
  PGame game;
  std::unique_ptr<HumanController> human_controller;

  Random random;

  Viewport *viewport;
  PanelBar *panel;
  PopupBox *popup;
  GameInitBox *init_box;
  Intro *intro;
  AdvancedBox *advanced_box;
  NotificationBox *notification_box;

  MapPos map_cursor_pos;
  CursorType map_cursor_type;
  BuildPossibility build_possibility;

  unsigned int last_const_tick;

  Road building_road;
  int building_road_valid_dir;

  Player *player;
  /* The messages shown: 3 all, 2 most, 1 few, 0 none (config bits 3, 4
     and 5 of the original). */
  int message_level;
  bool message_waiting;   /* A message to show in the queue. */
  bool message_opened;    /* A message was opened: skip the hidden ones. */
  bool return_arrow;      /* The arrow back from the message is shown. */
  /* Advanced options (not in the original game). */
  bool invert_scrolling;
  bool large_numbers;
  bool stock_box_occupied;
  unsigned int autosave_minutes;  // 0: off
  unsigned int autosave_last_ticks;
  unsigned int autosave_last_game_tick;

  SpriteLoc map_cursor_sprites[7];

  StatScale selected_stat_scale;
  StatAspect selected_stat_aspect;
  Resource::Type selected_stat_resource;

  int return_timeout;
  int return_pos;

  /* Frames per second display (Ctrl+Shift+F). */
  bool show_fps;
  unsigned int fps;
  unsigned int fps_frames;
  unsigned int fps_start;

 public:
  Interface();
  virtual ~Interface();

  void draw_fps(Frame *frame);
  void autosave();

  PGame get_game() { return game; }
  void set_game(PGame game);

  Color get_player_color(unsigned int player_index);

  Viewport *get_viewport();
  PanelBar *get_panel_bar();
  PopupBox *get_popup_box();
  NotificationBox *get_notification_box() { return notification_box; }

  int get_message_level() const { return message_level; }
  /* All, most, few, none, all again. */
  void next_message_level() {
    message_level = (message_level == 0) ? 3 : message_level - 1; }
  /* Mouse dragging moves the map vertically the other way. */
  bool get_invert_scrolling() const { return invert_scrolling; }
  void switch_invert_scrolling() { invert_scrolling = !invert_scrolling; }
  /* Counts over 999 in the boxes shortened (15K, .2M) instead of >999. */
  bool get_large_numbers() const { return large_numbers; }
  void switch_large_numbers() { large_numbers = !large_numbers; }
  /* A new stock opens its building box until its serf has arrived, not
     the inventory box. */
  bool get_stock_box_occupied() const { return stock_box_occupied; }
  void switch_stock_box_occupied() {
    stock_box_occupied = !stock_box_occupied; }
  /* Data source of the graphics, the sounds and the music (when the data
     of several versions is installed, see DataSourceMixed). */
  std::string get_data_source_name(int category) const;
  void next_graphics_source() { next_data_source(0); }
  void next_sound_source() { next_data_source(1); }
  void next_music_source() { next_data_source(2); }
  void select_data_source(int category, int kind);
  void next_data_source(int category);

  /* Save the game every few minutes into one file (0: off). */
  unsigned int get_autosave_minutes() const { return autosave_minutes; }
  void next_autosave_interval();
  /* The next language with a translation, then the original English. */
  void next_language();
  SpecialClickMode get_special_click_mode() const {
    return EventLoop::get_instance().get_special_click_mode();
  }
  void next_special_click_mode() {
    EventLoop &event_loop = EventLoop::get_instance();
    SpecialClickMode mode = event_loop.get_special_click_mode();
    event_loop.set_special_click_mode(
      (mode == SpecialClickMode::CombinedButtons) ?
        SpecialClickMode::RightButtonOnly : SpecialClickMode::CombinedButtons);
  }

  /* Settings kept between the runs (Settings): the options of the options
     and advanced boxes. */
  void apply_settings();
  void store_settings();

  MapPos get_map_cursor_pos() const { return map_cursor_pos; }
  CursorType get_map_cursor_type() const { return map_cursor_type; }
  int get_map_cursor_sprite(int i) const {
    return map_cursor_sprites[i].sprite; }

  Random *get_random() { return &random; }

  bool has_return_arrow() const { return return_arrow; }
  bool shows_message(Message::Type type) const;

  StatScale get_selected_stat_scale() const { return selected_stat_scale; }
  void set_selected_stat_scale(StatScale scale) { selected_stat_scale = scale; }
  StatAspect get_selected_stat_aspect() const {
    return selected_stat_aspect;
  }
  void set_selected_stat_aspect(StatAspect aspect) {
    selected_stat_aspect = aspect;
  }
  Resource::Type get_selected_stat_resource() const {
      return selected_stat_resource;
  }
  void set_selected_stat_resource(Resource::Type item) {
      selected_stat_resource = item;
  }

  BuildPossibility get_build_possibility() const { return build_possibility; }

  void open_popup(int box);
  void close_popup();

  void open_game_init();
  void close_game_init();
  /* Intro before the first campaign mission; gameplay resumes afterwards.
     False when no intro resources are available. */
  bool open_intro();
  void close_intro();
  /* Box of the advanced options; closing it closes the options too. */
  void open_advanced();
  void close_advanced();

  void open_message();
  void return_from_message();
  void close_message();

  Player*
  get_player() const {
    return player;
  }
  unsigned int get_selected_object() const;
  void set_selected_object(unsigned int object);
  unsigned int get_attack_target() const;
  void set_attack_target(unsigned int target);
  void prepare_attack(unsigned int target, int max_knights);
  const AttackOptions& get_attack_options() const;
  int get_attacking_knights() const;
  void change_attacking_knights(int delta);
  void select_attacking_knights(unsigned int distance);
  bool start_attack();
  PlayerActions& get_actions() const;
  void set_player(unsigned int player);
  void update_map_cursor_pos(MapPos pos);
  void move_to_castle();

  bool is_building_road() const { return building_road.is_valid(); }
  const Road &get_building_road() const { return building_road; }
  void build_road_begin();
  void build_road_end();
  void build_road_reset() { build_road_end(); build_road_begin(); }
  int build_road_segment(Direction dir, bool special = false);
  int remove_road_segment();
  int extend_road(const Road &road);
  bool build_road_is_valid_dir(Direction dir) {
    return (BIT_TEST(building_road_valid_dir, dir) != 0); }

  void demolish_object();

  void build_flag();
  void build_building(Building::Type type, bool special = false);
  void build_castle();
  void build_road();

  void update();
  void play_ambient_sounds();

  virtual bool handle_event(const Event *event);

 protected:
  void get_map_cursor_type(const Player *player, MapPos pos,
                           BuildPossibility *bld_possibility,
                           CursorType *cursor_type);
  void determine_map_cursor_type();
  void determine_map_cursor_type_road();
  void update_interface();
  static void update_map_height(MapPos pos, void *data);

  virtual void internal_draw();
  virtual void layout();
  virtual bool handle_key_pressed(char key, int modifier);

  // GameManager::Handler implementation
 public:
  virtual void on_new_game(PGame game);
  virtual void on_end_game(PGame game);
};

#endif  // SRC_INTERFACE_H_
