#include <pebble.h>
#include <stdarg.h>

#define MAX_EXERCISES 15
#define MAX_SETS_PER_EX 8

// Semantic platform-aware colors (identical on color platforms, high-contrast B/W on flint)
#define COLOR_HEADER_BG  PBL_IF_COLOR_ELSE(GColorCobaltBlue, GColorBlack)
#define COLOR_ACCENT     PBL_IF_COLOR_ELSE(GColorCobaltBlue, GColorBlack)
#define COLOR_MUTED      PBL_IF_COLOR_ELSE(GColorDarkGray, GColorBlack)
#define COLOR_COMPLETED  PBL_IF_COLOR_ELSE(GColorDarkGreen, GColorBlack)
#define COLOR_ALERT      PBL_IF_COLOR_ELSE(GColorRed, GColorBlack)

// Weight unit types
#define UNIT_KG 0
#define UNIT_LBS 1

// Language configurations
typedef enum {
  LANG_DE = 0,
  LANG_EN = 1
} AppLanguage;

#define PERSIST_KEY_LANGUAGE 100
#define PERSIST_KEY_SHOW_BUTTON_HINTS 101
static AppLanguage s_language = LANG_DE;
static bool s_show_button_hints = true;
static bool s_explicit_activation_requested = false;

static const char* translate(const char* de, const char* en) {
  return (s_language == LANG_EN) ? en : de;
}

// Edit modes
typedef enum {
  EDIT_NONE = 0,
  EDIT_WEIGHT,
  EDIT_REPS
} EditMode;

// Set data structure
typedef struct {
  int index;
  int reps;
  int weight; // weight * 100 (integer)
  int prev_reps;
  int prev_weight; // weight * 100 (integer)
  int logged_reps;
  int logged_weight; // weight * 100 (integer)
  bool completed;
  bool skipped;
  bool is_timed;
  int target_duration; // in seconds
} SetData;

// Exercise data structure
typedef struct {
  int index;
  char name[32];
  int set_count;
  SetData sets[MAX_SETS_PER_EX];
} ExerciseData;

// Global State
#define MAX_ROUTINES 10

typedef struct {
  char id[64];
  char name[32];
} RoutineHeader;

static RoutineHeader s_routines[MAX_ROUTINES];
static int s_routine_count = 0;
static char s_active_routine_id[64] = "";

static ExerciseData s_exercises[MAX_EXERCISES];
static int s_exercise_count = 0;
static int s_expected_exercise_count = 0;
static int s_current_exercise_idx = 0;
static int s_current_set_idx = 0;

#define PERSIST_KEY_WORKOUT_STATE 1990
#define PERSIST_KEY_EXERCISE_BASE 2000

typedef struct __attribute__((__packed__)) {
  int32_t weight;
  int16_t reps;
  int32_t logged_weight;
  int16_t logged_reps;
  int16_t target_duration;
  uint8_t completed;
  uint8_t skipped;
  uint8_t is_timed;
} PersistSetData;

typedef struct __attribute__((__packed__)) {
  PersistSetData sets[MAX_SETS_PER_EX];
} PersistExerciseData;

typedef struct __attribute__((__packed__)) {
  uint8_t in_progress;
  char active_routine_id[64];
  int16_t current_ex_idx;
  int16_t current_set_idx;
} PersistWorkoutState;

static bool s_workout_in_progress = false;
static bool s_restoring_persisted_workout = false;


static void save_workout_state() {
  if (!s_workout_in_progress) return;
  
  PersistWorkoutState state;
  memset(&state, 0, sizeof(state));
  state.in_progress = 1;
  snprintf(state.active_routine_id, sizeof(state.active_routine_id), "%s", s_active_routine_id);
  state.current_ex_idx = s_current_exercise_idx;
  state.current_set_idx = s_current_set_idx;
  int res1 = persist_write_data(PERSIST_KEY_WORKOUT_STATE, &state, sizeof(state));
  if (res1 < 0) APP_LOG(APP_LOG_LEVEL_ERROR, "PebbleGym: Failed to persist state (err %d)", res1);
  
  PersistExerciseData ex_data;
  memset(&ex_data, 0, sizeof(ex_data));
  for (int i = 0; i < MAX_SETS_PER_EX; i++) {
    ex_data.sets[i].weight = s_exercises[s_current_exercise_idx].sets[i].weight;
    ex_data.sets[i].reps = s_exercises[s_current_exercise_idx].sets[i].reps;
    ex_data.sets[i].logged_weight = s_exercises[s_current_exercise_idx].sets[i].logged_weight;
    ex_data.sets[i].logged_reps = s_exercises[s_current_exercise_idx].sets[i].logged_reps;
    ex_data.sets[i].target_duration = s_exercises[s_current_exercise_idx].sets[i].target_duration;
    ex_data.sets[i].completed = s_exercises[s_current_exercise_idx].sets[i].completed;
    ex_data.sets[i].skipped = s_exercises[s_current_exercise_idx].sets[i].skipped;
    ex_data.sets[i].is_timed = s_exercises[s_current_exercise_idx].sets[i].is_timed;
  }
  int res2 = persist_write_data(PERSIST_KEY_EXERCISE_BASE + s_current_exercise_idx, &ex_data, sizeof(ex_data));
  if (res2 < 0) APP_LOG(APP_LOG_LEVEL_ERROR, "PebbleGym: Failed to persist ex %d (err %d)", s_current_exercise_idx, res2);
}

static void clear_workout_state() {
  PersistWorkoutState state;
  memset(&state, 0, sizeof(state));
  state.in_progress = 0;
  persist_write_data(PERSIST_KEY_WORKOUT_STATE, &state, sizeof(state));
}

static void init_workout_state() {
  s_workout_in_progress = true;
  PersistWorkoutState state;
  memset(&state, 0, sizeof(state));
  state.in_progress = 1;
  snprintf(state.active_routine_id, sizeof(state.active_routine_id), "%s", s_active_routine_id);
  state.current_ex_idx = s_current_exercise_idx;
  state.current_set_idx = s_current_set_idx;
  persist_write_data(PERSIST_KEY_WORKOUT_STATE, &state, sizeof(state));
  
  for (int i = 0; i < MAX_EXERCISES; i++) {
    persist_delete(PERSIST_KEY_EXERCISE_BASE + i);
  }
}

static void restore_workout_progress_from_persist() {
  PersistWorkoutState state;
  memset(&state, 0, sizeof(state));
  if (persist_exists(PERSIST_KEY_WORKOUT_STATE)) {
    persist_read_data(PERSIST_KEY_WORKOUT_STATE, &state, sizeof(state));
    s_current_exercise_idx = state.current_ex_idx;
    s_current_set_idx = state.current_set_idx;
    
    for (int i = 0; i < s_exercise_count; i++) {
      if (persist_exists(PERSIST_KEY_EXERCISE_BASE + i)) {
        PersistExerciseData ex_data;
        memset(&ex_data, 0, sizeof(ex_data));
        persist_read_data(PERSIST_KEY_EXERCISE_BASE + i, &ex_data, sizeof(ex_data));
        for (int j = 0; j < s_exercises[i].set_count; j++) {
          s_exercises[i].sets[j].weight = ex_data.sets[j].weight;
          s_exercises[i].sets[j].reps = ex_data.sets[j].reps;
          s_exercises[i].sets[j].logged_weight = ex_data.sets[j].logged_weight;
          s_exercises[i].sets[j].logged_reps = ex_data.sets[j].logged_reps;
          s_exercises[i].sets[j].target_duration = ex_data.sets[j].target_duration;
          s_exercises[i].sets[j].completed = ex_data.sets[j].completed;
          s_exercises[i].sets[j].skipped = ex_data.sets[j].skipped;
          s_exercises[i].sets[j].is_timed = ex_data.sets[j].is_timed;
        }
      }
    }
  }
}
#if defined(PBL_HEALTH)
static int s_current_heart_rate = 0;
#endif
static char s_pending_routine_id_to_activate[64] = "";
static bool s_has_resumable_workout = false;
static char s_resumable_routine_id[64] = "";
static char s_resumable_routine_name[64] = "";
static char s_routine_to_overwrite_with[64] = "";
static int s_weight_unit = UNIT_KG;
static int s_rest_seconds = 90;
static int s_rest_seconds_left = 0;
static AppTimer *s_rest_timer = NULL;

static int s_active_timer_seconds_left = 0;
static AppTimer *s_active_set_timer = NULL;

// Inline editor state
static EditMode s_edit_mode = EDIT_NONE;
static int s_edit_weight = 0;
static int s_edit_reps = 0;

// UI Windows & Layers
static Window *s_sync_window;
static Layer *s_sync_layer;

static Window *s_workout_window;
static Layer *s_workout_layer;

static Window *s_exercise_menu_window;
static MenuLayer *s_exercise_menu_layer;

static Window *s_routine_menu_window = NULL;
static MenuLayer *s_routine_menu_layer = NULL;

static Window *s_confirm_window = NULL;
static MenuLayer *s_confirm_menu_layer = NULL;
static int s_pending_action = 0;

// Fonts
static GFont s_title_font;
static GFont s_main_font;
static GFont s_label_font;

// Prototypes
static void sync_window_load(Window *window);
static void sync_window_unload(Window *window);
static void workout_window_load(Window *window);
static void workout_window_unload(Window *window);
static void exercise_menu_window_load(Window *window);
static void exercise_menu_window_unload(Window *window);
static void routine_menu_window_load(Window *window);
static void routine_menu_window_unload(Window *window);
static void timer_callback(void *data);
static void workout_click_config_provider(void *context);
static void edit_click_config_provider(void *context);

// Send set logging data back to phone JS
static void send_logged_set(int ex_idx, int set_idx, int reps, int weight, bool completed) {
  DictionaryIterator *iter;
  app_message_outbox_begin(&iter);
  if (iter) {
    dict_write_uint8(iter, MESSAGE_KEY_LOG_EXERCISE_INDEX, ex_idx);
    dict_write_uint8(iter, MESSAGE_KEY_LOG_SET_INDEX, set_idx);
    dict_write_uint16(iter, MESSAGE_KEY_LOG_REPS, reps);
    dict_write_uint32(iter, MESSAGE_KEY_LOG_WEIGHT, weight);
    dict_write_uint8(iter, MESSAGE_KEY_LOG_STATUS, completed ? 1 : 0);
    app_message_outbox_send();
  }
}

// Send workout action (1 = Finish, 2 = Cancel)
static void send_workout_action(int action) {
  DictionaryIterator *iter;
  app_message_outbox_begin(&iter);
  if (iter) {
    dict_write_uint8(iter, MESSAGE_KEY_WORKOUT_ACTION, action);
    app_message_outbox_send();
  }
}

// Request routine sync from phone
static void send_request_sync() {
  DictionaryIterator *iter;
  app_message_outbox_begin(&iter);
  if (iter) {
    dict_write_uint8(iter, MESSAGE_KEY_WORKOUT_ACTION, 0); // 0 = SYNC/REQUEST
    app_message_outbox_send();
  }
}

static void sync_window_appear(Window *window);

static void sync_window_appear_retry_callback(void *data) {
  sync_window_appear((Window *)data);
}

static void sync_window_appear(Window *window) {
  if (s_pending_routine_id_to_activate[0] != '\0') {
    DictionaryIterator *iter;
    AppMessageResult result = app_message_outbox_begin(&iter);
    if (result == APP_MSG_OK && iter) {
      uint8_t action = s_restoring_persisted_workout ? 5 : 3; // 5 = RESUME, 3 = ACTIVATE
      dict_write_uint8(iter, MESSAGE_KEY_WORKOUT_ACTION, action);
      dict_write_cstring(iter, MESSAGE_KEY_ACTIVE_ROUTINE_ID, s_pending_routine_id_to_activate);
      AppMessageResult send_res = app_message_outbox_send();
      if (send_res == APP_MSG_OK) {
        APP_LOG(APP_LOG_LEVEL_INFO, "PebbleGym: Sent activate/resume request for routine: %s", s_pending_routine_id_to_activate);
      } else {
        APP_LOG(APP_LOG_LEVEL_WARNING, "PebbleGym: Outbox send failed (%d), retrying in 100ms...", send_res);
        app_timer_register(100, sync_window_appear_retry_callback, window);
      }
    } else {
      APP_LOG(APP_LOG_LEVEL_WARNING, "PebbleGym: Outbox busy on appear (%d), retrying in 100ms...", result);
      app_timer_register(100, sync_window_appear_retry_callback, window);
    }
  }
}

// Format weight values (kg or lbs)
static void format_weight(char *buf, size_t buf_len, int weight, int unit) {
  int whole = weight / 100;
  int fraction = weight % 100;
  char *unit_str = (unit == UNIT_LBS) ? "lbs" : "kg";
  
  if (fraction == 0) {
    snprintf(buf, buf_len, "%d %s", whole, unit_str);
  } else {
    snprintf(buf, buf_len, "%d.%02d %s", whole, fraction, unit_str);
  }
}

// Timer tick callback
static void timer_callback(void *data) {
  if (s_rest_seconds_left > 0) {
    s_rest_seconds_left--;
    layer_mark_dirty(s_workout_layer);
    s_rest_timer = app_timer_register(1000, timer_callback, NULL);
  } else {
    s_rest_timer = NULL;
    // Notify user rest is over with a double pulse haptic alert
    vibes_double_pulse();
  }
}

static void log_current_set(void);

// Active set timer tick callback
static void active_set_timer_callback(void *data) {
  if (s_active_timer_seconds_left > 0) {
    s_active_timer_seconds_left--;
    layer_mark_dirty(s_workout_layer);
    s_active_set_timer = app_timer_register(1000, active_set_timer_callback, NULL);
  } else {
    s_active_set_timer = NULL;
    // Notify user timed set is completed with a long haptic vibration
    vibes_long_pulse();
    log_current_set();
  }
}

// Sync window drawing proc (waiting for routine sync)
static void sync_layer_update_proc(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);
  #if defined(PBL_ROUND)
  bool is_gabbro = (bounds.size.h >= 240);
  #else
  bool is_gabbro = false;
  #endif
  
  // Background
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);
  
  graphics_context_set_text_color(ctx, GColorBlack);
  
  if (s_expected_exercise_count > 0) {
    // Syncing in progress
    static char sync_buf[48];
    int progress = (s_exercise_count * 100) / s_expected_exercise_count;
    snprintf(sync_buf, sizeof(sync_buf), translate("Lade Plan...\n%d%%", "Loading Routine...\n%d%%"), progress);
    
    if (is_gabbro) {
      graphics_draw_text(ctx, sync_buf, s_main_font,
                         GRect(30, bounds.size.h / 2 - 30, bounds.size.w - 60, 64),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    } else {
      graphics_draw_text(ctx, sync_buf, s_main_font,
                         GRect(10, bounds.size.h / 2 - 30, bounds.size.w - 20, 60),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    }
  } else {
    // Idle/Waiting
    bool is_compact = (bounds.size.w <= 150);
    if (is_gabbro) {
      graphics_draw_text(ctx, "PebbleGym", s_title_font,
                         GRect(44, 34, bounds.size.w - 88, 34),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
                         
      graphics_context_set_text_color(ctx, COLOR_MUTED);
      graphics_draw_text(ctx, translate("Wähle einen Plan mit SELECT oder starte ein Workout auf dem Handy.", "Select a routine with SELECT or start a workout on your phone."), s_label_font,
                         GRect(24, 82, bounds.size.w - 48, 92),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
                         
      graphics_draw_text(ctx, translate("SEL: Pläne | UP: Sync anfordern", "SEL: Routines | UP: Request Sync"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(46, bounds.size.h - 62, bounds.size.w - 92, 34),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    } else if (is_compact) {
      graphics_draw_text(ctx, "PebbleGym", s_title_font,
                         GRect(6, 14, bounds.size.w - 12, 30),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
                         
      graphics_context_set_text_color(ctx, COLOR_MUTED);
      graphics_draw_text(ctx, translate("Wähle einen Plan mit SELECT oder starte ein Workout auf dem Handy.", "Select a routine with SELECT or start a workout on your phone."), s_label_font,
                         GRect(8, 48, bounds.size.w - 16, 78),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
                         
      graphics_draw_text(ctx, translate("SEL: Pläne | UP: Sync anfordern", "SEL: Routines | UP: Request Sync"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(4, bounds.size.h - 32, bounds.size.w - 8, 30),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    } else {
      graphics_draw_text(ctx, "PebbleGym", s_title_font,
                         GRect(10, 20, bounds.size.w - 20, 30),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
                         
      graphics_context_set_text_color(ctx, COLOR_MUTED);
      graphics_draw_text(ctx, translate("Wähle einen Plan mit SELECT oder starte ein Workout auf dem Handy.", "Select a routine with SELECT or start a workout on your phone."), s_label_font,
                         GRect(10, bounds.size.h / 2 - 30, bounds.size.w - 20, 70),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
                         
      graphics_draw_text(ctx, translate("SEL: Pläne | UP: Sync anfordern", "SEL: Routines | UP: Request Sync"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(10, bounds.size.h - 25, bounds.size.w - 20, 20),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    }
  }
}

// Main workout tracking window drawing proc
static void workout_layer_update_proc(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);
  
  // Clean background: White background
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);
  
  if (s_exercise_count == 0) return;
  
  ExerciseData *active_ex = &s_exercises[s_current_exercise_idx];
  SetData *active_set = &active_ex->sets[s_current_set_idx];
  
  // 1. Header Area (Exercise Title) - High contrast header
  #if defined(PBL_ROUND)
  bool is_gabbro = (bounds.size.h >= 240);
  bool is_chalk = (bounds.size.h < 240);
  #else
  bool is_gabbro = false;
  bool is_chalk = false;
  #endif
  bool is_compact = (bounds.size.w <= 150);
  int header_h = is_gabbro ? 46 : (is_compact ? 28 : 34);
  graphics_context_set_fill_color(ctx, COLOR_HEADER_BG);
  graphics_fill_rect(ctx, GRect(0, 0, bounds.size.w, header_h), 0, GCornerNone);
  graphics_context_set_stroke_color(ctx, GColorBlack);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_draw_line(ctx, GPoint(0, header_h - 1), GPoint(bounds.size.w, header_h - 1));
  
  graphics_context_set_text_color(ctx, GColorWhite);
  if (is_gabbro) {
    graphics_draw_text(ctx, active_ex->name, s_label_font,
                       GRect(58, 20, bounds.size.w - 116, 22),
                       GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
  } else if (is_chalk) {
    graphics_draw_text(ctx, active_ex->name, s_label_font,
                       GRect(34, 10, bounds.size.w - 68, 22),
                       GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
  } else {
    graphics_draw_text(ctx, active_ex->name, s_label_font,
                       GRect(4, is_compact ? 2 : 4, bounds.size.w - 8, header_h - (is_compact ? 4 : 8)),
                       GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
  }
                     
  // 2. Edit Mode drawing overlay
  if (s_edit_mode != EDIT_NONE) {
    graphics_context_set_text_color(ctx, COLOR_ACCENT);
    const char *edit_title = "";
    if (s_edit_mode == EDIT_WEIGHT) {
      edit_title = translate("GEWICHT ÄNDERN", "EDIT WEIGHT");
    } else {
      edit_title = active_set->is_timed ? translate("DAUER ÄNDERN", "EDIT DURATION") : translate("WIEDERHOLUNGEN", "REPETITIONS");
    }
    if (is_gabbro) {
      graphics_draw_text(ctx, edit_title, s_label_font,
                         GRect(34, header_h + 18, bounds.size.w - 68, 24),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    } else if (is_chalk) {
      graphics_draw_text(ctx, edit_title, s_label_font,
                         GRect(24, header_h + 10, bounds.size.w - 48, 20),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    } else {
      graphics_draw_text(ctx, edit_title, s_label_font,
                         GRect(10, header_h + 10, bounds.size.w - 20, 20),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    }
                       
    static char val_buf[24];
    if (s_edit_mode == EDIT_WEIGHT) {
      format_weight(val_buf, sizeof(val_buf), s_edit_weight, s_weight_unit);
    } else {
      if (active_set->is_timed) {
        int mins = s_edit_reps / 60;
        int secs = s_edit_reps % 60;
        snprintf(val_buf, sizeof(val_buf), "%02d:%02d", mins, secs);
      } else {
        snprintf(val_buf, sizeof(val_buf), translate("%d Wdh.", "%d Reps"), s_edit_reps);
      }
    }
    
    graphics_context_set_text_color(ctx, GColorBlack);
    if (is_gabbro) {
      graphics_draw_text(ctx, val_buf, s_main_font,
                         GRect(20, header_h + 54, bounds.size.w - 40, 40),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    } else if (is_chalk) {
      graphics_draw_text(ctx, val_buf, s_main_font,
                         GRect(14, header_h + 36, bounds.size.w - 28, 36),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    } else {
      graphics_draw_text(ctx, val_buf, s_main_font,
                         GRect(10, header_h + 35, bounds.size.w - 20, 36),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    }
                       
    graphics_context_set_text_color(ctx, COLOR_MUTED);
    if (is_gabbro) {
      graphics_draw_text(ctx, translate("UP/DN: Wert | SEL: Sichern", "UP/DN: Value | SEL: Save"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(34, bounds.size.h - 62, bounds.size.w - 68, 18),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
      graphics_draw_text(ctx, translate("BACK: Abbrechen", "BACK: Cancel"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(50, bounds.size.h - 42, bounds.size.w - 100, 18),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    } else if (is_chalk) {
      graphics_draw_text(ctx, translate("UP/DN: +/- | SEL: OK", "UP/DN: +/- | SEL: Save"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(24, bounds.size.h - 42, bounds.size.w - 48, 15),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
      graphics_draw_text(ctx, translate("BACK: Abbrechen", "BACK: Cancel"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(38, bounds.size.h - 26, bounds.size.w - 76, 15),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    } else if (is_compact) {
      graphics_draw_text(ctx, translate("UP/DN: +/- | SEL: OK", "UP/DN: +/- | SEL: Save"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(4, bounds.size.h - 34, bounds.size.w - 8, 16),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
      graphics_draw_text(ctx, translate("BACK: Abbrechen", "BACK: Cancel"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(4, bounds.size.h - 18, bounds.size.w - 8, 16),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    } else {
      graphics_draw_text(ctx, translate("UP/DN: Wert | SEL: Sichern", "UP/DN: Value | SEL: Save"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(10, bounds.size.h - 32, bounds.size.w - 20, 16),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
      graphics_draw_text(ctx, translate("BACK: Abbrechen", "BACK: Cancel"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(10, bounds.size.h - 18, bounds.size.w - 20, 16),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    }
    return;
  }
  
  // 3. Normal Mode drawing
  // Draw current time, set index, and optional heart rate in sub-header
  static char time_buf[8];
  clock_copy_time_string(time_buf, sizeof(time_buf));
  static char set_idx_buf[16];
  snprintf(set_idx_buf, sizeof(set_idx_buf), translate("Satz %d/%d", "Set %d/%d"), s_current_set_idx + 1, active_ex->set_count);

  if (is_gabbro) {
    graphics_context_set_text_color(ctx, COLOR_MUTED);
    graphics_draw_text(ctx, time_buf, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD),
                       GRect(34, header_h + 4, 48, 22),
                       GTextOverflowModeWordWrap, GTextAlignmentLeft, NULL);

    graphics_context_set_text_color(ctx, COLOR_MUTED);
    graphics_draw_text(ctx, set_idx_buf, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD),
                       GRect(84, header_h + 4, bounds.size.w - 168, 22),
                       GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);

    #if defined(PBL_HEALTH)
    if (s_current_heart_rate > 0) {
      static char hr_buf[16];
      snprintf(hr_buf, sizeof(hr_buf), "%d bpm", s_current_heart_rate);
      graphics_context_set_text_color(ctx, COLOR_ALERT);
      graphics_draw_text(ctx, hr_buf, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
                         GRect(bounds.size.w - 86, header_h + 6, 52, 18),
                         GTextOverflowModeWordWrap, GTextAlignmentRight, NULL);
    }
    #endif
  } else if (is_chalk) {
    graphics_context_set_text_color(ctx, COLOR_MUTED);
    graphics_draw_text(ctx, time_buf, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
                       GRect(24, header_h + 2, 40, 18),
                       GTextOverflowModeWordWrap, GTextAlignmentLeft, NULL);
    graphics_draw_text(ctx, set_idx_buf, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
                       GRect(64, header_h + 2, bounds.size.w - 88, 18),
                       GTextOverflowModeWordWrap, GTextAlignmentRight, NULL);
  } else if (is_compact) {
    graphics_context_set_text_color(ctx, COLOR_MUTED);
    graphics_draw_text(ctx, time_buf, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
                       GRect(4, header_h + 2, 38, 18),
                       GTextOverflowModeWordWrap, GTextAlignmentLeft, NULL);

    bool show_hr = false;
    #if defined(PBL_HEALTH)
    show_hr = (s_current_heart_rate > 0);
    #endif

    if (show_hr) {
      graphics_draw_text(ctx, set_idx_buf, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
                         GRect(40, header_h + 2, bounds.size.w - 84, 18),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
      #if defined(PBL_HEALTH)
      static char hr_buf[16];
      snprintf(hr_buf, sizeof(hr_buf), "%d bpm", s_current_heart_rate);
      graphics_context_set_text_color(ctx, COLOR_ALERT);
      graphics_draw_text(ctx, hr_buf, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
                         GRect(bounds.size.w - 44, header_h + 2, 40, 18),
                         GTextOverflowModeWordWrap, GTextAlignmentRight, NULL);
      #endif
    } else {
      graphics_draw_text(ctx, set_idx_buf, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
                         GRect(46, header_h + 2, bounds.size.w - 50, 18),
                         GTextOverflowModeWordWrap, GTextAlignmentRight, NULL);
    }
  } else {
    graphics_context_set_text_color(ctx, COLOR_MUTED);
    graphics_draw_text(ctx, time_buf, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD),
                       GRect(4, header_h + 2, 44, 24),
                       GTextOverflowModeWordWrap, GTextAlignmentLeft, NULL);

    graphics_context_set_text_color(ctx, COLOR_MUTED);
    graphics_draw_text(ctx, set_idx_buf, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD),
                       GRect(48, header_h + 2, bounds.size.w - 96, 24),
                       GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
                       
    #if defined(PBL_HEALTH)
    // Draw Heart Rate on the right side if available
    if (s_current_heart_rate > 0) {
      static char hr_buf[16];
      snprintf(hr_buf, sizeof(hr_buf), "%d bpm", s_current_heart_rate);
      graphics_context_set_text_color(ctx, COLOR_ALERT);
      graphics_draw_text(ctx, hr_buf, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
                         GRect(bounds.size.w - 49, header_h + 4, 45, 18),
                         GTextOverflowModeWordWrap, GTextAlignmentRight, NULL);
    }
    #endif
  }
                      
  // Determine screen-specific scaling offsets (Pebble best practice)
  int screen_h = bounds.size.h;
  
  // Calculate dynamic vertical offset for taller screens (e.g. Emery has 228px height, so vertical_diff = 60px)
  int vertical_diff = screen_h - 168;
  int y_scale_offset = (vertical_diff > 0) ? (vertical_diff / 3) : 0; // 20px on Emery, 0px on Basalt
  
  // Pebble Time Round specific centering adjustments
  int round_offset = 0;
  #if defined(PBL_ROUND)
  round_offset = 6;
  #endif

  // Determine layout geometry dynamically based on rest timer & helper footer
  int reps_val_y, reps_lbl_y, divider_y1, divider_y2, prev_stats_y, progress_dot_y, dot_r;
  
  if (is_gabbro) {
    if (s_rest_seconds_left > 0) {
      reps_val_y = 74;
      reps_lbl_y = 118;
      divider_y1 = 80;
      divider_y2 = 116;
      prev_stats_y = 0;
      progress_dot_y = 148;
      dot_r = 7;
    } else if (s_show_button_hints) {
      reps_val_y = 78;
      reps_lbl_y = 122;
      divider_y1 = 84;
      divider_y2 = 120;
      prev_stats_y = 146;
      progress_dot_y = 182;
      dot_r = 7;
    } else {
      reps_val_y = 84;
      reps_lbl_y = 128;
      divider_y1 = 90;
      divider_y2 = 126;
      prev_stats_y = 154;
      progress_dot_y = 196;
      dot_r = 8;
    }
  } else if (is_chalk) {
    if (s_rest_seconds_left > 0) {
      reps_val_y = 46;
      reps_lbl_y = 88;
      divider_y1 = 52;
      divider_y2 = 86;
      prev_stats_y = 0;
      progress_dot_y = 112;
      dot_r = 5;
    } else if (s_show_button_hints) {
      reps_val_y = 48;
      reps_lbl_y = 90;
      divider_y1 = 54;
      divider_y2 = 88;
      prev_stats_y = 106;
      progress_dot_y = 132;
      dot_r = 5;
    } else {
      reps_val_y = 54;
      reps_lbl_y = 96;
      divider_y1 = 60;
      divider_y2 = 94;
      prev_stats_y = 114;
      progress_dot_y = 144;
      dot_r = 6;
    }
  } else if (is_compact) {
    if (s_rest_seconds_left > 0) {
      reps_val_y = 40;
      reps_lbl_y = 84;
      divider_y1 = 48;
      divider_y2 = 82;
      prev_stats_y = 0;
      progress_dot_y = 105;
      dot_r = 5;
    } else if (s_show_button_hints) {
      reps_val_y = 40;
      reps_lbl_y = 84;
      divider_y1 = 48;
      divider_y2 = 82;
      prev_stats_y = 100;
      progress_dot_y = 127;
      dot_r = 5;
    } else {
      reps_val_y = 46;
      reps_lbl_y = 90;
      divider_y1 = 54;
      divider_y2 = 88;
      prev_stats_y = 108;
      progress_dot_y = 138;
      dot_r = 6;
    }
  } else if (s_rest_seconds_left > 0) {
    // Rest Timer Active Layout (compact top section, rest timer below)
    reps_val_y = header_h + 12 + y_scale_offset + round_offset;
    reps_lbl_y = header_h + 52 + y_scale_offset + round_offset;
    divider_y1 = header_h + 16 + y_scale_offset + round_offset;
    divider_y2 = header_h + 50 + y_scale_offset + round_offset;
    prev_stats_y = 0; // Hide previous stats during rest to avoid overlap
    progress_dot_y = header_h + 74 + (int)(y_scale_offset * 1.2) + round_offset;
    dot_r = 6;
  } else if (s_show_button_hints) {
    // Standard layout with helper footer
    reps_val_y = header_h + 12 + y_scale_offset + round_offset;
    reps_lbl_y = header_h + 54 + y_scale_offset + round_offset;
    divider_y1 = header_h + 16 + y_scale_offset + round_offset;
    divider_y2 = header_h + 50 + y_scale_offset + round_offset;
    prev_stats_y = header_h + 68 + (int)(y_scale_offset * 1.5) + round_offset;
    progress_dot_y = header_h + 98 + (int)(y_scale_offset * 1.5) + round_offset;
    dot_r = 6;
  } else {
    // Expanded layout without helper footer
    reps_val_y = header_h + 16 + y_scale_offset + round_offset;
    reps_lbl_y = header_h + 58 + y_scale_offset + round_offset;
    divider_y1 = header_h + 20 + y_scale_offset + round_offset;
    divider_y2 = header_h + 54 + y_scale_offset + round_offset;
    prev_stats_y = header_h + 74 + (int)(y_scale_offset * 1.5) + round_offset;
    progress_dot_y = header_h + 110 + (int)(y_scale_offset * 1.8) + round_offset;
    dot_r = 7;
  }
  
  // Custom font size for large numbers
  GFont numbers_font = fonts_get_system_font(FONT_KEY_BITHAM_42_MEDIUM_NUMBERS);
  GFont labels_font = fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
  
  GColor text_color;
  if (active_set->is_timed && s_active_set_timer) {
    text_color = COLOR_ALERT; // Red/running state
  } else {
    text_color = active_set->completed ? COLOR_COMPLETED : GColorBlack;
  }
  graphics_context_set_text_color(ctx, text_color);
  
  if (active_set->is_timed) {
    // 1. Draw Centered Timed Exercises Layout
    static char timer_buf[24];
    int display_seconds = (s_active_timer_seconds_left > 0 || s_active_set_timer) ? s_active_timer_seconds_left : active_set->target_duration;
    int mins = display_seconds / 60;
    int secs = display_seconds % 60;
    snprintf(timer_buf, sizeof(timer_buf), "%02d:%02d", mins, secs);
    
    // Draw centered timer
    int timed_pad = is_gabbro ? 24 : 10;
    graphics_draw_text(ctx, timer_buf, numbers_font,
                       GRect(timed_pad, reps_val_y, bounds.size.w - (timed_pad * 2), 42),
                       GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
                       
    // Draw label below
    graphics_context_set_text_color(ctx, COLOR_MUTED);
    graphics_draw_text(ctx, translate("DAUER", "TIMER"), labels_font,
                       GRect(timed_pad, reps_lbl_y, bounds.size.w - (timed_pad * 2), 14),
                       GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
  } else {
    // 2. Draw Side-by-Side Dashboard Layout (Reps & Weight)
    int side_pad = is_gabbro ? 20 : (is_chalk ? 14 : 0);
    
    // Left Column: Reps
    static char reps_buf[12];
    snprintf(reps_buf, sizeof(reps_buf), "%d", active_set->reps);
    graphics_draw_text(ctx, reps_buf, numbers_font,
                       GRect(side_pad, reps_val_y, (bounds.size.w / 2) - side_pad - 2, 42),
                       GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
                       
    graphics_context_set_text_color(ctx, COLOR_MUTED);
    graphics_draw_text(ctx, translate("WDH.", "REPS"), labels_font,
                       GRect(side_pad, reps_lbl_y, (bounds.size.w / 2) - side_pad - 2, 14),
                       GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
                       
    // Right Column: Weight
    static char weight_val_buf[16];
    int whole = active_set->weight / 100;
    int fraction = active_set->weight % 100;
    if (fraction == 0) {
      snprintf(weight_val_buf, sizeof(weight_val_buf), "%d", whole);
    } else {
      if (fraction % 10 == 0) {
        snprintf(weight_val_buf, sizeof(weight_val_buf), "%d.%d", whole, fraction / 10);
      } else {
        snprintf(weight_val_buf, sizeof(weight_val_buf), "%d.%02d", whole, fraction);
      }
    }
    
    graphics_context_set_text_color(ctx, text_color);
    graphics_draw_text(ctx, weight_val_buf, numbers_font,
                       GRect((bounds.size.w / 2) + 2, reps_val_y, (bounds.size.w / 2) - side_pad - 2, 42),
                       GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
                       
    graphics_context_set_text_color(ctx, COLOR_MUTED);
    const char *unit_label = (s_weight_unit == UNIT_LBS) ? "lbs" : "kg";
    graphics_draw_text(ctx, unit_label, labels_font,
                       GRect((bounds.size.w / 2) + 2, reps_lbl_y, (bounds.size.w / 2) - side_pad - 2, 14),
                       GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
                       
    // Draw vertical divider line
    graphics_context_set_stroke_color(ctx, COLOR_MUTED);
    graphics_context_set_stroke_width(ctx, 1);
    graphics_draw_line(ctx, GPoint(bounds.size.w / 2, divider_y1), GPoint(bounds.size.w / 2, divider_y2));
  }
  
  // 3. Draw Previous Stats (e.g. "Letztes Mal: 10 x 75 kg")
  if (prev_stats_y > 0 && active_set->prev_reps > 0 && !active_set->is_timed) {
    static char prev_buf[48];
    static char prev_weight_str[16];
    format_weight(prev_weight_str, sizeof(prev_weight_str), active_set->prev_weight, s_weight_unit);
    snprintf(prev_buf, sizeof(prev_buf), translate("Letztes Mal: %d x %s", "Last time: %d x %s"), active_set->prev_reps, prev_weight_str);
    
    int prev_pad = (is_gabbro || is_chalk) ? 18 : 2;
    graphics_context_set_text_color(ctx, COLOR_MUTED);
    graphics_draw_text(ctx, prev_buf, fonts_get_system_font((is_compact || is_chalk) ? FONT_KEY_GOTHIC_14_BOLD : FONT_KEY_GOTHIC_18_BOLD),
                       GRect(prev_pad, prev_stats_y, bounds.size.w - (prev_pad * 2), (is_compact || is_chalk) ? 18 : 24),
                       GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
  }
  
  // 4. Draw Progress dots (larger and spaced out)
  int gap = 9;
  int total_dots_w = (active_ex->set_count * (dot_r * 2)) + ((active_ex->set_count - 1) * gap);
  int start_x = (bounds.size.w - total_dots_w) / 2;
  
  for (int d = 0; d < active_ex->set_count; d++) {
    int cx = start_x + d * (dot_r * 2 + gap) + dot_r;
    
    if (d == s_current_set_idx) {
      graphics_context_set_stroke_width(ctx, 2);
      graphics_context_set_stroke_color(ctx, COLOR_ACCENT);
      graphics_draw_circle(ctx, GPoint(cx, progress_dot_y), dot_r + 2);
    } else {
      graphics_context_set_stroke_width(ctx, 1);
    }
    
    if (active_ex->sets[d].completed) {
      graphics_context_set_fill_color(ctx, COLOR_COMPLETED);
      graphics_fill_circle(ctx, GPoint(cx, progress_dot_y), dot_r);
    } else if (active_ex->sets[d].skipped) {
      #if defined(PBL_COLOR)
      graphics_context_set_fill_color(ctx, COLOR_ALERT);
      graphics_fill_circle(ctx, GPoint(cx, progress_dot_y), dot_r);
      #else
      graphics_context_set_stroke_color(ctx, GColorBlack);
      graphics_draw_circle(ctx, GPoint(cx, progress_dot_y), dot_r);
      int cross = dot_r - 2;
      graphics_draw_line(ctx, GPoint(cx - cross, progress_dot_y - cross), GPoint(cx + cross, progress_dot_y + cross));
      graphics_draw_line(ctx, GPoint(cx - cross, progress_dot_y + cross), GPoint(cx + cross, progress_dot_y - cross));
      #endif
    } else {
      graphics_context_set_stroke_color(ctx, COLOR_MUTED);
      graphics_draw_circle(ctx, GPoint(cx, progress_dot_y), dot_r);
    }
  }

  // 5. Draw Rest Timer Overlay if active
  if (s_rest_seconds_left > 0) {
    int timer_h = is_gabbro ? 92 : (is_compact ? 52 : 56);
    int timer_y = bounds.size.h - timer_h;
    
    // Background bar: Solid white to hide background elements
    graphics_context_set_fill_color(ctx, GColorWhite);
    graphics_fill_rect(ctx, GRect(0, timer_y, bounds.size.w, timer_h), 0, GCornerNone);
    
    // Draw accent progress bar at the very top of timer box
    if (is_gabbro) {
      int bar_x = 14;
      int bar_max_w = bounds.size.w - 28;
      int bar_w = (s_rest_seconds_left * bar_max_w) / s_rest_seconds;
      graphics_context_set_fill_color(ctx, COLOR_ACCENT);
      graphics_fill_rect(ctx, GRect(bar_x, timer_y, bar_w, 5), 0, GCornerNone);
    } else if (is_chalk) {
      int bar_x = 12;
      int bar_max_w = bounds.size.w - 24;
      int bar_w = (s_rest_seconds_left * bar_max_w) / s_rest_seconds;
      graphics_context_set_fill_color(ctx, COLOR_ACCENT);
      graphics_fill_rect(ctx, GRect(bar_x, timer_y, bar_w, 4), 0, GCornerNone);
    } else {
      int bar_w = (s_rest_seconds_left * bounds.size.w) / s_rest_seconds;
      graphics_context_set_fill_color(ctx, COLOR_ACCENT);
      graphics_fill_rect(ctx, GRect(0, timer_y, bar_w, 4), 0, GCornerNone);
    }
    
    // Timer Text
    static char timer_buf[24];
    snprintf(timer_buf, sizeof(timer_buf), translate("PAUSE: %d s", "REST: %d s"), s_rest_seconds_left);
    graphics_context_set_text_color(ctx, COLOR_ACCENT);
    if (is_gabbro) {
      graphics_draw_text(ctx, timer_buf, fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD),
                         GRect(26, timer_y + 10, bounds.size.w - 52, 28),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
                         
      // Hint to dismiss timer
      graphics_context_set_text_color(ctx, COLOR_MUTED);
      graphics_draw_text(ctx, translate("BACK: Pause überspringen", "BACK: Skip Rest"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(46, timer_y + 44, bounds.size.w - 92, 18),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    } else if (is_chalk) {
      graphics_draw_text(ctx, timer_buf, fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD),
                         GRect(20, timer_y + 4, bounds.size.w - 40, 26),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
                         
      // Hint to dismiss timer
      graphics_context_set_text_color(ctx, COLOR_MUTED);
      graphics_draw_text(ctx, translate("BACK: Pause überspringen", "BACK: Skip Rest"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(34, timer_y + 32, bounds.size.w - 68, 16),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    } else {
      graphics_draw_text(ctx, timer_buf, fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD),
                         GRect(10, timer_y + (is_compact ? 4 : 6), bounds.size.w - 20, 28),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
                         
      // Hint to dismiss timer
      graphics_context_set_text_color(ctx, COLOR_MUTED);
      graphics_draw_text(ctx, translate("BACK: Pause überspringen", "BACK: Skip Rest"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(10, timer_y + (is_compact ? 33 : 36), bounds.size.w - 20, 16),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    }
  } else if (s_show_button_hints) {
    // Normal instructions footer
    graphics_context_set_text_color(ctx, COLOR_MUTED);
    if (is_gabbro) {
      graphics_draw_text(ctx, translate("SEL(H): Log | SEL: Übungen", "SEL(H): Log | SEL: Exercises"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(30, 200, bounds.size.w - 60, 16),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
      graphics_draw_text(ctx, translate("UP/DN(H): Gew./Wdh.", "UP/DN(H): Edit Wt/Rep"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(46, 217, bounds.size.w - 92, 16),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    } else if (is_chalk) {
      graphics_draw_text(ctx, translate("SEL(H): Log | SEL: Menü", "SEL(H): Log | SEL: Menu"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(20, 141, bounds.size.w - 40, 14),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
      graphics_draw_text(ctx, translate("UP/DN(H): Ändern", "UP/DN(H): Edit"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(34, 155, bounds.size.w - 68, 14),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    } else if (is_compact) {
      graphics_draw_text(ctx, translate("SEL(H): Log | SEL: Menü", "SEL(H): Log | SEL: Menu"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(2, bounds.size.h - 30, bounds.size.w - 4, 15),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
      graphics_draw_text(ctx, translate("UP/DN(H): Gew./Wdh.", "UP/DN(H): Edit Wt/Rep"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(2, bounds.size.h - 16, bounds.size.w - 4, 15),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    } else {
      graphics_draw_text(ctx, translate("SEL (Halten): Log Satz | SEL: Übungen", "SEL (Hold): Log Set | SEL: Exercises"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(6, bounds.size.h - 30, bounds.size.w - 12, 14),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
      graphics_draw_text(ctx, translate("UP/DN (Halten): Ändern Wds./Gew.", "UP/DN (Hold): Edit Reps/Weight"), fonts_get_system_font(FONT_KEY_GOTHIC_14),
                         GRect(6, bounds.size.h - 16, bounds.size.w - 12, 14),
                         GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    }
  }
}

// Workout click handler
static void workout_up_click_handler(ClickRecognizerRef recognizer, void *context) {
  if (s_edit_mode == EDIT_WEIGHT) {
    s_edit_weight += 100; // +1.0 kg/lbs
    layer_mark_dirty(s_workout_layer);
  } else if (s_edit_mode == EDIT_REPS) {
    SetData *active_set = &s_exercises[s_current_exercise_idx].sets[s_current_set_idx];
    if (active_set->is_timed) {
      s_edit_reps += 5; // +5 seconds
    } else {
      s_edit_reps += 1; // +1 rep
    }
    layer_mark_dirty(s_workout_layer);
  } else {
    // Scroll sets up
    if (s_current_set_idx > 0) {
      s_current_set_idx--;
      layer_mark_dirty(s_workout_layer);
      save_workout_state();
    }
  }
}

static void workout_down_click_handler(ClickRecognizerRef recognizer, void *context) {
  if (s_edit_mode == EDIT_WEIGHT) {
    if (s_edit_weight >= 100) s_edit_weight -= 100; // -1.0 kg/lbs
    layer_mark_dirty(s_workout_layer);
  } else if (s_edit_mode == EDIT_REPS) {
    SetData *active_set = &s_exercises[s_current_exercise_idx].sets[s_current_set_idx];
    if (active_set->is_timed) {
      if (s_edit_reps > 5) s_edit_reps -= 5; // -5 seconds, min 5s
    } else {
      if (s_edit_reps > 0) s_edit_reps -= 1; // -1 rep
    }
    layer_mark_dirty(s_workout_layer);
  } else {
    // Scroll sets down
    ExerciseData *active_ex = &s_exercises[s_current_exercise_idx];
    if (s_current_set_idx < active_ex->set_count - 1) {
      s_current_set_idx++;
      layer_mark_dirty(s_workout_layer);
      save_workout_state();
    }
  }
}

static void workout_select_click_handler(ClickRecognizerRef recognizer, void *context) {
  if (s_edit_mode != EDIT_NONE) {
    // Confirm edit
    ExerciseData *active_ex = &s_exercises[s_current_exercise_idx];
    SetData *active_set = &active_ex->sets[s_current_set_idx];
    
    if (s_edit_mode == EDIT_WEIGHT) {
      active_set->weight = s_edit_weight;
    } else if (s_edit_mode == EDIT_REPS) {
      if (active_set->is_timed) {
        active_set->target_duration = s_edit_reps;
      } else {
        active_set->reps = s_edit_reps;
      }
    }
    s_edit_mode = EDIT_NONE;
    save_workout_state();
    window_set_click_config_provider(s_workout_window, workout_click_config_provider);
    layer_mark_dirty(s_workout_layer);
    vibes_short_pulse();
  } else {
    // Open Quick Exercise Menu
    if (!s_exercise_menu_window) {
      s_exercise_menu_window = window_create();
      window_set_window_handlers(s_exercise_menu_window, (WindowHandlers) {
        .load = exercise_menu_window_load,
        .unload = exercise_menu_window_unload
      });
    }
    window_stack_push(s_exercise_menu_window, true);
  }
}

static void log_current_set(void) {
  ExerciseData *active_ex = &s_exercises[s_current_exercise_idx];
  SetData *active_set = &active_ex->sets[s_current_set_idx];
  
  active_set->completed = true;
  active_set->skipped = false;
  active_set->logged_reps = active_set->reps;
  active_set->logged_weight = active_set->weight;
  
  if (s_active_set_timer) {
    app_timer_cancel(s_active_set_timer);
    s_active_set_timer = NULL;
  }
  s_active_timer_seconds_left = 0;
  
  // Log immediately to phone
  send_logged_set(s_current_exercise_idx, s_current_set_idx, active_set->logged_reps, active_set->logged_weight, true);
  
  // Short haptic confirm
  vibes_short_pulse();
  
  // Reset and start pause/rest timer
  if (s_rest_seconds > 0) {
    s_rest_seconds_left = s_rest_seconds;
    if (s_rest_timer) {
      app_timer_cancel(s_rest_timer);
    }
    s_rest_timer = app_timer_register(1000, timer_callback, NULL);
  }
  
  // Increment set index
  if (s_current_set_idx < active_ex->set_count - 1) {
    s_current_set_idx++;
  }
  save_workout_state();
  
  layer_mark_dirty(s_workout_layer);
}

static void workout_select_long_click_handler(ClickRecognizerRef recognizer, void *context) {
  if (s_edit_mode != EDIT_NONE) return;
  
  ExerciseData *active_ex = &s_exercises[s_current_exercise_idx];
  SetData *active_set = &active_ex->sets[s_current_set_idx];
  
  if (active_set->is_timed) {
    if (s_active_set_timer) {
      // Pause active set timer
      app_timer_cancel(s_active_set_timer);
      s_active_set_timer = NULL;
      vibes_short_pulse();
    } else {
      // Start or resume active set timer
      if (s_active_timer_seconds_left <= 0) {
        s_active_timer_seconds_left = active_set->target_duration;
      }
      s_active_set_timer = app_timer_register(1000, active_set_timer_callback, NULL);
      vibes_short_pulse();
    }
    layer_mark_dirty(s_workout_layer);
  } else {
    log_current_set();
  }
}

static void workout_up_long_click_handler(ClickRecognizerRef recognizer, void *context) {
  if (s_edit_mode != EDIT_NONE) return;
  
  SetData *active_set = &s_exercises[s_current_exercise_idx].sets[s_current_set_idx];
  if (active_set->is_timed) {
    s_edit_mode = EDIT_REPS;
    s_edit_reps = active_set->target_duration;
  } else {
    s_edit_mode = EDIT_WEIGHT;
    s_edit_weight = active_set->weight;
  }
  window_set_click_config_provider(s_workout_window, edit_click_config_provider);
  layer_mark_dirty(s_workout_layer);
  vibes_short_pulse();
}

static void workout_down_long_click_handler(ClickRecognizerRef recognizer, void *context) {
  if (s_edit_mode != EDIT_NONE) return;
  
  SetData *active_set = &s_exercises[s_current_exercise_idx].sets[s_current_set_idx];
  if (active_set->is_timed) {
    s_edit_mode = EDIT_REPS;
    s_edit_reps = active_set->target_duration;
  } else {
    s_edit_mode = EDIT_REPS;
    s_edit_reps = active_set->reps;
  }
  window_set_click_config_provider(s_workout_window, edit_click_config_provider);
  layer_mark_dirty(s_workout_layer);
  vibes_short_pulse();
}

static void workout_back_click_handler(ClickRecognizerRef recognizer, void *context) {
  if (s_edit_mode != EDIT_NONE) {
    // Cancel editing
    s_edit_mode = EDIT_NONE;
    window_set_click_config_provider(s_workout_window, workout_click_config_provider);
    layer_mark_dirty(s_workout_layer);
    vibes_short_pulse();
  } else if (s_rest_seconds_left > 0) {
    // Dismiss active rest timer
    if (s_rest_timer) {
      app_timer_cancel(s_rest_timer);
      s_rest_timer = NULL;
    }
    s_rest_seconds_left = 0;
    layer_mark_dirty(s_workout_layer);
    vibes_short_pulse();
  } else {
    // Open Quick Exercise Menu to force user to choose Finish or Cancel, or select exercise
    if (!s_exercise_menu_window) {
      s_exercise_menu_window = window_create();
      window_set_window_handlers(s_exercise_menu_window, (WindowHandlers) {
        .load = exercise_menu_window_load,
        .unload = exercise_menu_window_unload
      });
    }
    window_stack_push(s_exercise_menu_window, true);
  }
}

// Click config provider for workout
static void workout_click_config_provider(void *context) {
  window_single_click_subscribe(BUTTON_ID_UP, workout_up_click_handler);
  window_single_click_subscribe(BUTTON_ID_DOWN, workout_down_click_handler);
  window_single_click_subscribe(BUTTON_ID_SELECT, workout_select_click_handler);
  window_single_click_subscribe(BUTTON_ID_BACK, workout_back_click_handler);
  
  window_long_click_subscribe(BUTTON_ID_SELECT, 500, workout_select_long_click_handler, NULL);
  window_long_click_subscribe(BUTTON_ID_UP, 600, workout_up_long_click_handler, NULL);
  window_long_click_subscribe(BUTTON_ID_DOWN, 600, workout_down_long_click_handler, NULL);
}

// Click config provider for edit mode
static void edit_click_config_provider(void *context) {
  window_single_repeating_click_subscribe(BUTTON_ID_UP, 100, workout_up_click_handler);
  window_single_repeating_click_subscribe(BUTTON_ID_DOWN, 100, workout_down_click_handler);
  window_single_click_subscribe(BUTTON_ID_SELECT, workout_select_click_handler);
  window_single_click_subscribe(BUTTON_ID_BACK, workout_back_click_handler);
}

// AppMessage inbox handler
static void inbox_received_handler(DictionaryIterator *iter, void *context) {
  // Check for language update
  Tuple *lang_t = dict_find(iter, MESSAGE_KEY_LANGUAGE);
  if (lang_t) {
    s_language = lang_t->value->uint8;
    persist_write_int(PERSIST_KEY_LANGUAGE, s_language);
    // Redraw UI with new language
    if (s_sync_layer) layer_mark_dirty(s_sync_layer);
    if (s_workout_layer) layer_mark_dirty(s_workout_layer);
    if (s_routine_menu_layer) menu_layer_reload_data(s_routine_menu_layer);
    if (s_exercise_menu_layer) menu_layer_reload_data(s_exercise_menu_layer);
  }
  
  // Check for show button hints update
  Tuple *hints_t = dict_find(iter, MESSAGE_KEY_SHOW_BUTTON_HINTS);
  if (hints_t) {
    s_show_button_hints = hints_t->value->uint8 == 1;
    persist_write_bool(PERSIST_KEY_SHOW_BUTTON_HINTS, s_show_button_hints);
    // Redraw UI
    if (s_workout_layer) layer_mark_dirty(s_workout_layer);
  }

  // 1. Sync start action: WORKOUT_ACTION=0
  Tuple *action_tuple = dict_find(iter, MESSAGE_KEY_WORKOUT_ACTION);
  if (action_tuple && action_tuple->value->uint8 == 0) {
    Tuple *set_count_t = dict_find(iter, MESSAGE_KEY_SET_COUNT); // overloaded: total exercises
    if (set_count_t) {
      s_expected_exercise_count = set_count_t->value->uint16;
      s_exercise_count = 0;
      s_workout_in_progress = false;
      
      // Parse settings: weight unit & rest timer
      Tuple *unit_t = dict_find(iter, MESSAGE_KEY_PREV_REPS);
      if (unit_t) s_weight_unit = unit_t->value->uint16;
      
      Tuple *rest_t = dict_find(iter, MESSAGE_KEY_PREV_WEIGHT);
      if (rest_t) s_rest_seconds = rest_t->value->uint32;
      
      layer_mark_dirty(s_sync_layer);
    }
    return;
  }

  // 3. Routines List Count & Active ID
  Tuple *rot_count_t = dict_find(iter, MESSAGE_KEY_ROUTINE_COUNT);
  if (rot_count_t) {
    s_routine_count = rot_count_t->value->uint8;
    if (s_routine_count > MAX_ROUTINES) {
      s_routine_count = MAX_ROUTINES;
    }
    Tuple *active_id_t = dict_find(iter, MESSAGE_KEY_ACTIVE_ROUTINE_ID);
    if (active_id_t) {
      snprintf(s_active_routine_id, sizeof(s_active_routine_id), "%s", active_id_t->value->cstring);
    }
    // Refresh routine menu layer if open
    if (s_routine_menu_layer) {
      menu_layer_reload_data(s_routine_menu_layer);
    }
    return;
  }

  // 4. Routine Chunk Details
  Tuple *rot_idx_t = dict_find(iter, MESSAGE_KEY_ROUTINE_INDEX);
  if (rot_idx_t) {
    uint8_t r_idx = rot_idx_t->value->uint8;
    if (r_idx < MAX_ROUTINES) {
      Tuple *r_id_t = dict_find(iter, MESSAGE_KEY_ROUTINE_ID);
      Tuple *r_name_t = dict_find(iter, MESSAGE_KEY_ROUTINE_NAME);
      if (r_id_t && r_name_t) {
        snprintf(s_routines[r_idx].id, sizeof(s_routines[r_idx].id), "%s", r_id_t->value->cstring);
        snprintf(s_routines[r_idx].name, sizeof(s_routines[r_idx].name), "%s", r_name_t->value->cstring);
      }
    }
    // Refresh routine menu layer if open
    if (s_routine_menu_layer) {
      menu_layer_reload_data(s_routine_menu_layer);
    }
    return;
  }
  
  // 2. Exercise Chunk
  Tuple *ex_idx_t = dict_find(iter, MESSAGE_KEY_EXERCISE_INDEX);
  if (ex_idx_t) {
    uint16_t ex_idx = ex_idx_t->value->uint16;
    if (ex_idx < MAX_EXERCISES) {
      Tuple *ex_name_t = dict_find(iter, MESSAGE_KEY_EXERCISE_NAME);
      Tuple *set_count_t = dict_find(iter, MESSAGE_KEY_SET_COUNT);
      
      if (ex_name_t && set_count_t) {
        // Exercise Metadata
        snprintf(s_exercises[ex_idx].name, sizeof(s_exercises[ex_idx].name), "%s", ex_name_t->value->cstring);
        s_exercises[ex_idx].set_count = set_count_t->value->uint16;
        s_exercises[ex_idx].index = ex_idx;
        
        if (ex_idx >= s_exercise_count) {
          s_exercise_count = ex_idx + 1;
        }
        
        // Init sets to blank targets
        for (int s = 0; s < MAX_SETS_PER_EX; s++) {
          s_exercises[ex_idx].sets[s].reps = 0;
          s_exercises[ex_idx].sets[s].weight = 0;
          s_exercises[ex_idx].sets[s].completed = false;
          s_exercises[ex_idx].sets[s].skipped = false;
        }
        
        layer_mark_dirty(s_sync_layer);
      } else {
        // Set Detail Chunk
        Tuple *set_idx_t = dict_find(iter, MESSAGE_KEY_SET_INDEX);
        Tuple *target_reps_t = dict_find(iter, MESSAGE_KEY_TARGET_REPS);
        Tuple *target_weight_t = dict_find(iter, MESSAGE_KEY_TARGET_WEIGHT);
        Tuple *prev_reps_t = dict_find(iter, MESSAGE_KEY_PREV_REPS);
        Tuple *prev_weight_t = dict_find(iter, MESSAGE_KEY_PREV_WEIGHT);
        
        if (set_idx_t && target_reps_t && target_weight_t) {
          uint16_t set_idx = set_idx_t->value->uint16;
          if (set_idx < MAX_SETS_PER_EX) {
            SetData *set = &s_exercises[ex_idx].sets[set_idx];
            set->index = set_idx;
            set->reps = target_reps_t->value->uint16;
            set->weight = target_weight_t->value->uint32;
            set->prev_reps = prev_reps_t ? prev_reps_t->value->uint16 : 0;
            set->prev_weight = prev_weight_t ? prev_weight_t->value->uint32 : 0;
            
            Tuple *is_timed_t = dict_find(iter, MESSAGE_KEY_IS_TIMED);
            Tuple *target_duration_t = dict_find(iter, MESSAGE_KEY_TARGET_DURATION);
            set->is_timed = is_timed_t ? (is_timed_t->value->uint8 == 1) : false;
            set->target_duration = target_duration_t ? target_duration_t->value->uint32 : 0;
            
            // Check if final packet received
            if (ex_idx == s_expected_exercise_count - 1 && set_idx == s_exercises[ex_idx].set_count - 1) {
              s_expected_exercise_count = 0; // Reset expected count since sync is complete
              
              if (s_explicit_activation_requested) {
                s_current_exercise_idx = 0;
                s_current_set_idx = 0;
                snprintf(s_active_routine_id, sizeof(s_active_routine_id), "%s", s_pending_routine_id_to_activate);
                init_workout_state();
                s_edit_mode = EDIT_NONE;
                s_rest_seconds_left = 0;
                if (s_rest_timer) {
                  app_timer_cancel(s_rest_timer);
                  s_rest_timer = NULL;
                }
                
                // Transition to workout screen
                window_stack_push(s_workout_window, true);
                
                // Vibrate watch to announce sync success
                vibes_double_pulse();
                
                s_explicit_activation_requested = false;
                s_pending_routine_id_to_activate[0] = '\0';
              } else if (s_restoring_persisted_workout) {
                restore_workout_progress_from_persist();
                s_restoring_persisted_workout = false;
                s_workout_in_progress = true;
                s_edit_mode = EDIT_NONE;
                s_rest_seconds_left = 0;
                if (s_rest_timer) {
                  app_timer_cancel(s_rest_timer);
                  s_rest_timer = NULL;
                }
                window_stack_push(s_workout_window, true);
                vibes_double_pulse();
                s_pending_routine_id_to_activate[0] = '\0';
              } else {
                // Just refresh the sync screen to show it's idle
                layer_mark_dirty(s_sync_layer);
              }
            }
          }
        }
      }
    }
  }
}

static void inbox_dropped_handler(AppMessageResult reason, void *context) {
  APP_LOG(APP_LOG_LEVEL_ERROR, "PebbleGym: Inbox dropped: %d", reason);
}

// Sync Window button clicks (UP to request manual sync, SELECT to show routines)
static void sync_up_click_handler(ClickRecognizerRef recognizer, void *context) {
  send_request_sync();
  vibes_short_pulse();
}

static void sync_select_click_handler(ClickRecognizerRef recognizer, void *context) {
  if (!s_routine_menu_window) {
    s_routine_menu_window = window_create();
    window_set_window_handlers(s_routine_menu_window, (WindowHandlers) {
      .load = routine_menu_window_load,
      .unload = routine_menu_window_unload
    });
  }
  window_stack_push(s_routine_menu_window, true);
  vibes_short_pulse();
}

static void sync_click_config_provider(void *context) {
  window_single_click_subscribe(BUTTON_ID_UP, sync_up_click_handler);
  window_single_click_subscribe(BUTTON_ID_SELECT, sync_select_click_handler);
}

// Window load/unload callbacks
static void sync_window_load(Window *window) {
  Layer *window_layer = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(window_layer);
  
  s_sync_layer = layer_create(bounds);
  layer_set_update_proc(s_sync_layer, sync_layer_update_proc);
  layer_add_child(window_layer, s_sync_layer);
  
  window_set_click_config_provider(window, sync_click_config_provider);
}

static void sync_window_unload(Window *window) {
  layer_destroy(s_sync_layer);
  s_sync_layer = NULL;
}



#if defined(PBL_HEALTH)
static void health_handler(HealthEventType event, void *context) {
  if (event == HealthEventHeartRateUpdate) {
    HealthValue val = health_service_peek_current_value(HealthMetricHeartRateBPM);
    s_current_heart_rate = (int)val;
    layer_mark_dirty(s_workout_layer);
  }
}
#endif

static void handle_minute_tick(struct tm *tick_time, TimeUnits units_changed) {
  if (s_workout_window && window_is_loaded(s_workout_window) && s_workout_layer) {
    layer_mark_dirty(s_workout_layer);
  }
}

static void workout_window_load(Window *window) {
  Layer *window_layer = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(window_layer);
  
  s_workout_layer = layer_create(bounds);
  layer_set_update_proc(s_workout_layer, workout_layer_update_proc);
  layer_add_child(window_layer, s_workout_layer);
  
  window_set_click_config_provider(window, workout_click_config_provider);

  tick_timer_service_subscribe(MINUTE_UNIT, handle_minute_tick);

  #if defined(PBL_HEALTH)
  s_current_heart_rate = 0;
  health_service_events_subscribe(health_handler, NULL);
  health_service_set_heart_rate_sample_period(1);
  s_current_heart_rate = (int)health_service_peek_current_value(HealthMetricHeartRateBPM);
  #endif
}

static void workout_window_unload(Window *window) {
  tick_timer_service_unsubscribe();

  #if defined(PBL_HEALTH)
  health_service_events_unsubscribe();
  health_service_set_heart_rate_sample_period(0);
  s_current_heart_rate = 0;
  #endif

  layer_destroy(s_workout_layer);
  s_workout_layer = NULL;
  s_workout_in_progress = false;
  s_expected_exercise_count = 0;
  s_exercise_count = 0;
  
  if (s_rest_timer) {
    app_timer_cancel(s_rest_timer);
    s_rest_timer = NULL;
  }
  s_rest_seconds_left = 0;

  if (s_active_set_timer) {
    app_timer_cancel(s_active_set_timer);
    s_active_set_timer = NULL;
  }
  s_active_timer_seconds_left = 0;
  
  // Redraw sync screen
  layer_mark_dirty(s_sync_layer);
}

// Quick Exercise Selection Menu Layer Callbacks
static uint16_t menu_get_num_rows_callback(MenuLayer *menu_layer, uint16_t section_index, void *data) {
  // Total exercises + 2 action rows (Beenden, Abbrechen)
  return s_exercise_count + 2;
}

static void menu_draw_row_callback(GContext* ctx, const Layer *cell_layer, MenuIndex *cell_index, void *data) {
  int idx = cell_index->row;
  
  if (idx < s_exercise_count) {
    // Normal exercise item
    ExerciseData *ex = &s_exercises[idx];
    
    // Count completed sets
    int completed_sets = 0;
    for (int s = 0; s < ex->set_count; s++) {
      if (ex->sets[s].completed) completed_sets++;
    }
    
    static char sub_buf[28];
    snprintf(sub_buf, sizeof(sub_buf), translate("%d Sätze (%d fertig)", "%d sets (%d done)"), ex->set_count, completed_sets);
    
    menu_cell_basic_draw(ctx, cell_layer, ex->name, sub_buf, NULL);
  } else if (idx == s_exercise_count) {
    // Action item: Finish Workout
    menu_cell_basic_draw(ctx, cell_layer, translate("Workout BEENDEN", "FINISH Workout"), translate("Abschließen & speichern", "Finish & save"), NULL);
  } else if (idx == s_exercise_count + 1) {
    // Action item: Cancel Workout
    menu_cell_basic_draw(ctx, cell_layer, translate("Abbrechen", "Cancel"), translate("Verwerfen", "Discard"), NULL);
  }
}

// --- Confirmation Menu Callbacks ---
static uint16_t confirm_menu_get_num_rows_callback(MenuLayer *menu_layer, uint16_t section_index, void *data) {
  return 2;
}

static int16_t confirm_menu_get_header_height_callback(MenuLayer *menu_layer, uint16_t section_index, void *data) {
  return MENU_CELL_BASIC_HEADER_HEIGHT;
}

static void confirm_menu_draw_header_callback(GContext* ctx, const Layer *cell_layer, uint16_t section_index, void *data) {
  if (s_pending_action == 1) {
    menu_cell_basic_header_draw(ctx, cell_layer, translate("Wirklich beenden?", "Finish workout?"));
  } else if (s_pending_action == 3) {
    menu_cell_basic_header_draw(ctx, cell_layer, translate("Workout überschreiben?", "Overwrite workout?"));
  } else {
    menu_cell_basic_header_draw(ctx, cell_layer, translate("Wirklich verwerfen?", "Discard workout?"));
  }
}

static void confirm_menu_draw_row_callback(GContext* ctx, const Layer *cell_layer, MenuIndex *cell_index, void *data) {
  if (cell_index->row == 0) {
    if (s_pending_action == 3) {
      menu_cell_basic_draw(ctx, cell_layer, translate("Ja, Neu starten", "Yes, Start New"), translate("Altes löschen", "Clear old data"), NULL);
    } else {
      menu_cell_basic_draw(ctx, cell_layer, translate("Ja", "Yes"), translate("Bestätigen", "Confirm"), NULL);
    }
  } else {
    menu_cell_basic_draw(ctx, cell_layer, translate("Nein", "No"), translate("Zurück", "Go back"), NULL);
  }
}

static void confirm_menu_select_callback(MenuLayer *menu_layer, MenuIndex *cell_index, void *data) {
  if (cell_index->row == 0) {
    // Yes
    if (s_pending_action == 1) {
      send_workout_action(1); // FINISH
      vibes_double_pulse();
      clear_workout_state();
      s_workout_in_progress = false;
      window_stack_pop_all(true);
    } else if (s_pending_action == 3) {
      // OVERWRITE WORKOUT
      clear_workout_state();
      s_workout_in_progress = false;
      s_explicit_activation_requested = true;
      snprintf(s_pending_routine_id_to_activate, sizeof(s_pending_routine_id_to_activate), "%s", s_routine_to_overwrite_with);
      window_stack_pop(false);
      window_stack_pop(true);
      vibes_short_pulse();
    } else {
      send_workout_action(2); // CANCEL
      vibes_short_pulse();
      clear_workout_state();
      s_workout_in_progress = false;
      window_stack_pop_all(true);
    }
  } else {
    // No
    window_stack_pop(true);
  }
}

static void confirm_window_load(Window *window) {
  Layer *window_layer = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(window_layer);
  
  s_confirm_menu_layer = menu_layer_create(bounds);
  menu_layer_set_callbacks(s_confirm_menu_layer, NULL, (MenuLayerCallbacks){
    .get_num_rows = confirm_menu_get_num_rows_callback,
    .get_header_height = confirm_menu_get_header_height_callback,
    .draw_header = confirm_menu_draw_header_callback,
    .draw_row = confirm_menu_draw_row_callback,
    .select_click = confirm_menu_select_callback,
  });
  
  menu_layer_set_click_config_onto_window(s_confirm_menu_layer, window);
  layer_add_child(window_layer, menu_layer_get_layer(s_confirm_menu_layer));
}

static void confirm_window_unload(Window *window) {
  menu_layer_destroy(s_confirm_menu_layer);
  s_confirm_menu_layer = NULL;
}

static void menu_select_callback(MenuLayer *menu_layer, MenuIndex *cell_index, void *data) {
  int idx = cell_index->row;
  
  if (idx < s_exercise_count) {
    save_workout_state(); // Save current progress before changing index
    // Jump to selected exercise
    s_current_exercise_idx = idx;
    
    // Auto find the first incomplete set of this exercise
    int first_incomplete = 0;
    for (int s = 0; s < s_exercises[idx].set_count; s++) {
      if (!s_exercises[idx].sets[s].completed) {
        first_incomplete = s;
        break;
      }
    }
    s_current_set_idx = first_incomplete;
    save_workout_state(); // Save new index
    
    // Pop menu and return to workout UI
    window_stack_pop(true);
    layer_mark_dirty(s_workout_layer);
  } else if (idx == s_exercise_count) {
    // Finish Workout -> Push confirm window
    s_pending_action = 1;
    if (!s_confirm_window) {
      s_confirm_window = window_create();
      window_set_window_handlers(s_confirm_window, (WindowHandlers) {
        .load = confirm_window_load,
        .unload = confirm_window_unload
      });
    }
    window_stack_push(s_confirm_window, true);
  } else if (idx == s_exercise_count + 1) {
    // Cancel Workout -> Push confirm window
    s_pending_action = 2;
    if (!s_confirm_window) {
      s_confirm_window = window_create();
      window_set_window_handlers(s_confirm_window, (WindowHandlers) {
        .load = confirm_window_load,
        .unload = confirm_window_unload
      });
    }
    window_stack_push(s_confirm_window, true);
  }
}

static void exercise_menu_window_load(Window *window) {
  Layer *window_layer = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(window_layer);
  
  s_exercise_menu_layer = menu_layer_create(bounds);
  menu_layer_set_callbacks(s_exercise_menu_layer, NULL, (MenuLayerCallbacks){
    .get_num_rows = menu_get_num_rows_callback,
    .draw_row = menu_draw_row_callback,
    .select_click = menu_select_callback,
  });
  
  menu_layer_set_click_config_onto_window(s_exercise_menu_layer, window);
  layer_add_child(window_layer, menu_layer_get_layer(s_exercise_menu_layer));

  if (s_current_exercise_idx < s_exercise_count) {
    menu_layer_set_selected_index(s_exercise_menu_layer, (MenuIndex){.section = 0, .row = s_current_exercise_idx}, MenuRowAlignCenter, false);
  }
}

static void exercise_menu_window_unload(Window *window) {
  menu_layer_destroy(s_exercise_menu_layer);
  s_exercise_menu_layer = NULL;
}

// Routine Selection Menu callbacks
static uint16_t routine_menu_get_num_rows_callback(MenuLayer *menu_layer, uint16_t section_index, void *data) {
  uint16_t count = s_routine_count == 0 ? 1 : s_routine_count;
  if (s_has_resumable_workout && s_routine_count > 0) {
    count += 1;
  }
  return count;
}

static void routine_menu_draw_row_callback(GContext* ctx, const Layer *cell_layer, MenuIndex *cell_index, void *data) {
  if (s_routine_count == 0) {
    menu_cell_basic_draw(ctx, cell_layer, translate("Keine Pläne", "No routines"), translate("Handy-Einstell. prüfen", "Check phone settings"), NULL);
    return;
  }
  
  int idx = cell_index->row;
  
  if (s_has_resumable_workout) {
    if (idx == 0) {
      menu_cell_basic_draw(ctx, cell_layer, translate("Workout fortsetzen", "Resume Workout"), s_resumable_routine_name, NULL);
      return;
    }
    idx -= 1;
  }
  
  RoutineHeader *r = &s_routines[idx];
  bool is_active = (strcmp(r->id, s_active_routine_id) == 0);
  
  char subtitle[32];
  if (is_active) {
    snprintf(subtitle, sizeof(subtitle), "%s", translate("Aktiv (Ausgewählt)", "Active (Selected)"));
  } else {
    snprintf(subtitle, sizeof(subtitle), "%s", translate("Klicken zum Starten", "Click to start"));
  }
  
  menu_cell_basic_draw(ctx, cell_layer, r->name, subtitle, NULL);
}

static void routine_menu_select_callback(MenuLayer *menu_layer, MenuIndex *cell_index, void *data) {
  if (s_routine_count == 0) return;
  
  int idx = cell_index->row;
  
  if (s_has_resumable_workout) {
    if (idx == 0) {
      // Resume workout
      s_restoring_persisted_workout = true;
      snprintf(s_active_routine_id, sizeof(s_active_routine_id), "%s", s_resumable_routine_id);
      snprintf(s_pending_routine_id_to_activate, sizeof(s_pending_routine_id_to_activate), "%s", s_resumable_routine_id);
      window_stack_pop(true);
      vibes_short_pulse();
      return;
    }
    idx -= 1;
  }
  
  RoutineHeader *r = &s_routines[idx];
  
  if (s_has_resumable_workout) {
    snprintf(s_routine_to_overwrite_with, sizeof(s_routine_to_overwrite_with), "%s", r->id);
    s_pending_action = 3;
    if (!s_confirm_window) {
      s_confirm_window = window_create();
      window_set_window_handlers(s_confirm_window, (WindowHandlers) {
        .load = confirm_window_load,
        .unload = confirm_window_unload
      });
    }
    window_stack_push(s_confirm_window, true);
    return;
  }
  
  // Save the selected routine ID to trigger activation sync after window transition completes
  snprintf(s_pending_routine_id_to_activate, sizeof(s_pending_routine_id_to_activate), "%s", r->id);
  s_explicit_activation_requested = true;
  
  // Pop routine list menu to return to sync view
  window_stack_pop(true);
  
  vibes_short_pulse();
}

static void routine_menu_window_load(Window *window) {
  s_has_resumable_workout = false;
  if (persist_exists(PERSIST_KEY_WORKOUT_STATE)) {
    PersistWorkoutState state;
    memset(&state, 0, sizeof(state));
    persist_read_data(PERSIST_KEY_WORKOUT_STATE, &state, sizeof(state));
    if (state.in_progress) {
      s_has_resumable_workout = true;
      snprintf(s_resumable_routine_id, sizeof(s_resumable_routine_id), "%s", state.active_routine_id);
      snprintf(s_resumable_routine_name, sizeof(s_resumable_routine_name), "%s", translate("Unbekanntes Workout", "Unknown Workout"));
      for (int i = 0; i < s_routine_count; i++) {
        if (strcmp(s_routines[i].id, state.active_routine_id) == 0) {
          snprintf(s_resumable_routine_name, sizeof(s_resumable_routine_name), "%s", s_routines[i].name);
          break;
        }
      }
    }
  }

  Layer *window_layer = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(window_layer);
  
  s_routine_menu_layer = menu_layer_create(bounds);
  menu_layer_set_callbacks(s_routine_menu_layer, NULL, (MenuLayerCallbacks){
    .get_num_rows = routine_menu_get_num_rows_callback,
    .draw_row = routine_menu_draw_row_callback,
    .select_click = routine_menu_select_callback,
  });
  
  menu_layer_set_click_config_onto_window(s_routine_menu_layer, window);
  layer_add_child(window_layer, menu_layer_get_layer(s_routine_menu_layer));
}

static void routine_menu_window_unload(Window *window) {
  menu_layer_destroy(s_routine_menu_layer);
  s_routine_menu_layer = NULL;
}

static void outbox_failed_handler(DictionaryIterator *iterator, AppMessageResult reason, void *context) {
  APP_LOG(APP_LOG_LEVEL_ERROR, "PebbleGym: Outbox failed: %d", reason);
  if (s_pending_routine_id_to_activate[0] != '\0') {
    APP_LOG(APP_LOG_LEVEL_WARNING, "PebbleGym: Routine activation failed to transmit, retrying in 500ms...");
    app_timer_register(500, sync_window_appear_retry_callback, s_sync_window);
  }
}

static void outbox_sent_handler(DictionaryIterator *iterator, void *context) {
  APP_LOG(APP_LOG_LEVEL_INFO, "PebbleGym: Outbox sent successfully");
  // (Removed clearing of pending routine id here; we clear it after sync completes)
}

static void init(void) {
  if (persist_exists(PERSIST_KEY_LANGUAGE)) {
    s_language = persist_read_int(PERSIST_KEY_LANGUAGE);
  } else {
    s_language = LANG_DE;
  }
  
  if (persist_exists(PERSIST_KEY_SHOW_BUTTON_HINTS)) {
    s_show_button_hints = persist_read_bool(PERSIST_KEY_SHOW_BUTTON_HINTS);
  } else {
    s_show_button_hints = true;
  }
  

  // Create Fonts
  s_title_font = fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD);
  s_main_font = fonts_get_system_font(FONT_KEY_BITHAM_30_BLACK);
  s_label_font = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  
  // Create Main Windows
  s_sync_window = window_create();
  window_set_window_handlers(s_sync_window, (WindowHandlers) {
    .load = sync_window_load,
    .unload = sync_window_unload,
    .appear = sync_window_appear
  });
  
  s_workout_window = window_create();
  window_set_window_handlers(s_workout_window, (WindowHandlers) {
    .load = workout_window_load,
    .unload = workout_window_unload
  });
  
  // AppMessage configuration
  app_message_register_inbox_received(inbox_received_handler);
  app_message_register_inbox_dropped(inbox_dropped_handler);
  app_message_register_outbox_failed(outbox_failed_handler);
  app_message_register_outbox_sent(outbox_sent_handler);
  app_message_open(2048, 256);
  
  // Setup inbox/outbox handlers but do NOT push window yet
  if (persist_exists(PERSIST_KEY_WORKOUT_STATE)) {
    PersistWorkoutState state;
    memset(&state, 0, sizeof(state));
    persist_read_data(PERSIST_KEY_WORKOUT_STATE, &state, sizeof(state));
    if (state.in_progress) {
      s_restoring_persisted_workout = true;
      snprintf(s_active_routine_id, sizeof(s_active_routine_id), "%s", state.active_routine_id);
      snprintf(s_pending_routine_id_to_activate, sizeof(s_pending_routine_id_to_activate), "%s", state.active_routine_id);
      // Display initial waiting window (this will trigger sync_window_appear)
      window_stack_push(s_sync_window, true);
      return; // sync_window_appear will automatically send the activate request
    }
  }

  // Request active routine sync on boot
  send_request_sync();
  
  // Display initial waiting window (this will trigger sync_window_appear)
  window_stack_push(s_sync_window, true);
}

static void deinit(void) {
  window_destroy(s_sync_window);
  window_destroy(s_workout_window);
  if (s_exercise_menu_window) {
    window_destroy(s_exercise_menu_window);
  }
  if (s_routine_menu_window) {
    window_destroy(s_routine_menu_window);
  }
  if (s_confirm_window) {
    window_destroy(s_confirm_window);
  }
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
