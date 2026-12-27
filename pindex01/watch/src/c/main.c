#include <pebble.h>

#define TEXT_MAX 512
#define PERSIST_CONFIRM 1
#define PERSIST_BUTTONS 2
#define PERSIST_QUICK 3
#define HOME_DELAY_MS 2000
#define ERROR_DELAY_MS 4000
#define EXIT_DELAY_MS 1500
#define TEXT_DELAY_MS 3000
// Longer than the phone's 10 s invokeAction timeout, so a slow save is not reported as failed.
#define REPLY_TIMEOUT_MS 20000

enum { DEST_REMINDER, DEST_NOTE, DEST_SHOPPING, DEST_COUNT };
#define DEST_NONE 0xFF
#define DEST_INHERIT 0xFE
enum { ROW_UP, ROW_SELECT, ROW_DOWN, ROW_COUNT };
// Same order as the watch's Quick Launch settings and the settings page.
enum { SLOT_HOLD_UP, SLOT_HOLD_SELECT, SLOT_HOLD_DOWN, SLOT_HOLD_BACK, SLOT_TAP_UP, SLOT_TAP_DOWN,
       SLOT_COMBO_BACK_UP, SLOT_COMBO_UP_DOWN, SLOT_COUNT };

static const char *const DEST_NAMES[DEST_COUNT] = {"Reminder", "Note", "Shopping"};
static const char *const PHONE_NOT_CONNECTED = "Phone not connected";

static Window *s_window;
static Layer *s_layer;
static DictationSession *s_dictation;
static AppTimer *s_home_timer;
static AppTimer *s_reply_timer;

static uint8_t s_buttons[ROW_COUNT] = {DEST_REMINDER, DEST_NOTE, DEST_SHOPPING};
static uint8_t s_quick_dests[SLOT_COUNT] = {DEST_INHERIT, DEST_INHERIT, DEST_INHERIT, DEST_NOTE,
                                            DEST_INHERIT, DEST_INHERIT, DEST_NOTE, DEST_NOTE};
static bool s_confirm;
static bool s_quick;
static bool s_autostart;
static bool s_busy;
static bool s_retried;
static int s_dest;
static char s_text[TEXT_MAX];
static char s_message[256];
static bool s_show_text;

static GColor accent(void) {
  return PBL_IF_COLOR_ELSE(GColorFolly, GColorBlack);
}

static void cancel(AppTimer **timer) {
  if (*timer) {
    app_timer_cancel(*timer);
    *timer = NULL;
  }
}

static void schedule(AppTimer **timer, uint32_t ms, AppTimerCallback callback) {
  cancel(timer);
  *timer = app_timer_register(ms, callback, NULL);
}

static void show_message(const char *text) {
  s_show_text = false;
  strncpy(s_message, text, sizeof(s_message) - 1);
  s_message[sizeof(s_message) - 1] = '\0';
  layer_mark_dirty(s_layer);
}

static void show_home(void *ctx) {
  s_home_timer = NULL;
  show_message("");
}

static void exit_app(void *ctx) {
  window_stack_pop_all(true);
}

static void finish(bool ok, const char *text) {
  cancel(&s_reply_timer);
  // Back to normal, lit once more so the result can be read.
  light_enable(false);
  light_enable_interaction();
  if (ok) {
    vibes_short_pulse();
  } else {
    vibes_double_pulse();
  }
  show_message(text);
  // Without the confirmation screen the user hasn't seen the transcription yet, so show it with the result.
  s_show_text = ok && !s_confirm;
  uint32_t delay = s_show_text ? TEXT_DELAY_MS : ok ? (s_quick ? EXIT_DELAY_MS : HOME_DELAY_MS) : ERROR_DELAY_MS;
  if (s_quick) {
    schedule(&s_home_timer, delay, exit_app);
  } else {
    s_busy = false;
    schedule(&s_home_timer, delay, show_home);
  }
}

static void reply_timeout(void *ctx) {
  s_reply_timer = NULL;
  finish(false, "No reply from phone");
}

static void send_text(void) {
  DictionaryIterator *out;
  if (app_message_outbox_begin(&out) != APP_MSG_OK) {
    finish(false, PHONE_NOT_CONNECTED);
    return;
  }
  dict_write_int32(out, MESSAGE_KEY_DEST, s_dest);
  dict_write_cstring(out, MESSAGE_KEY_TEXT, s_text);
  if (app_message_outbox_send() != APP_MSG_OK) {
    finish(false, PHONE_NOT_CONNECTED);
    return;
  }
  cancel(&s_home_timer);
  show_message("Saving...");
  light_enable(true);
  schedule(&s_reply_timer, REPLY_TIMEOUT_MS, reply_timeout);
}

static void save(void) {
  s_busy = true;
  s_retried = false;
  send_text();
}

static int row_of(ButtonId button) {
  switch (button) {
    case BUTTON_ID_UP: return ROW_UP;
    case BUTTON_ID_DOWN: return ROW_DOWN;
    default: return ROW_SELECT;
  }
}

static void start(uint8_t dest) {
  if (dest >= DEST_COUNT) return;
  cancel(&s_home_timer);
  show_message("");
  s_dest = dest;
  dictation_session_start(s_dictation);
}

static void dictation_done(DictationSession *session, DictationSessionStatus status, char *transcription, void *ctx) {
  switch (status) {
    case DictationSessionStatusSuccess:
      strncpy(s_text, transcription, sizeof(s_text) - 1);
      s_text[sizeof(s_text) - 1] = '\0';
      save();
      return;
    case DictationSessionStatusFailureTranscriptionRejected:
    case DictationSessionStatusFailureTranscriptionRejectedWithError:
    case DictationSessionStatusFailureSystemAborted:
      if (s_quick) exit_app(NULL);
      return;
    case DictationSessionStatusFailureNoSpeechDetected:
      finish(false, "Didn't catch that");
      return;
    case DictationSessionStatusFailureConnectivityError:
      finish(false, PHONE_NOT_CONNECTED);
      return;
    case DictationSessionStatusFailureDisabled:
      finish(false, "Dictation is off in the Pebble app");
      return;
    default:
      finish(false, "Dictation failed");
      return;
  }
}

static GPoint button_point(GRect bounds, int row) {
#if defined(PBL_ROUND)
  return gpoint_from_polar(grect_inset(bounds, GEdgeInsets(20)), GOvalScaleModeFitCircle,
                           DEG_TO_TRIGANGLE(60 + 30 * row));
#else
  return GPoint(bounds.size.w - 14, bounds.size.h * (row + 1) / (ROW_COUNT + 1));
#endif
}

static void draw_ring(GContext *ctx, GPoint center, int16_t radius) {
  graphics_context_set_stroke_color(ctx, PBL_IF_COLOR_ELSE(GColorDarkGray, GColorBlack));
  graphics_context_set_stroke_width(ctx, radius / 3);
  graphics_draw_circle(ctx, center, radius);
  graphics_context_set_fill_color(ctx, accent());
  graphics_fill_rect(ctx, GRect(center.x - radius / 3, center.y - radius - radius / 2, radius * 2 / 3, radius / 2 + 2),
                     0, GCornerNone);
}

static void update(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);
  GFont font = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
  int16_t side = PBL_IF_ROUND_ELSE(30, 10);
  if (s_show_text) {
    int16_t top = PBL_IF_ROUND_ELSE(bounds.size.h / 5, 8);
    graphics_context_set_text_color(ctx, accent());
    graphics_draw_text(ctx, s_message, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD),
                       GRect(side, top, bounds.size.w - side * 2, 24),
                       GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
    graphics_context_set_text_color(ctx, GColorBlack);
    graphics_draw_text(ctx, s_text, font, grect_inset(bounds, GEdgeInsets(top + 28, side, PBL_IF_ROUND_ELSE(30, 8), side)),
                       GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
    return;
  }
  if (s_message[0]) {
    GRect box = grect_inset(bounds, GEdgeInsets(bounds.size.h / 3, side, 0));
    graphics_context_set_text_color(ctx, GColorBlack);
    graphics_draw_text(ctx, s_message, font, box, GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
    return;
  }
  graphics_context_set_text_color(ctx, accent());
  graphics_draw_text(ctx, "Pindex01", fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD),
                     GRect(0, PBL_IF_ROUND_ELSE(14, 2), bounds.size.w, 24),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
  draw_ring(ctx, GPoint(bounds.size.w * PBL_IF_ROUND_ELSE(27, 22) / 100, bounds.size.h / 2 + 6), bounds.size.w / 10);
  graphics_context_set_fill_color(ctx, accent());
  graphics_context_set_text_color(ctx, GColorBlack);
  for (int row = 0; row < ROW_COUNT; row++) {
    if (s_buttons[row] == DEST_NONE) continue;
    GPoint dot = button_point(bounds, row);
    graphics_draw_text(ctx, DEST_NAMES[s_buttons[row]], font, GRect(0, dot.y - 18, dot.x - 10, 32),
                       GTextOverflowModeTrailingEllipsis, GTextAlignmentRight, NULL);
    graphics_fill_circle(ctx, dot, 4);
  }
}

static void click(ClickRecognizerRef rec, void *ctx) {
  if (!s_busy) start(s_buttons[row_of(click_recognizer_get_button_id(rec))]);
}

static void click_config(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_UP, click);
  window_single_click_subscribe(BUTTON_ID_SELECT, click);
  window_single_click_subscribe(BUTTON_ID_DOWN, click);
}

static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_layer, update);
  layer_add_child(root, s_layer);
}

static int quick_launch_slot(void) {
  ButtonId button = launch_button();
  switch (launch_get_quick_launch_action()) {
    case APP_QUICK_LAUNCH_ACTION_TAP:
      return button == BUTTON_ID_DOWN ? SLOT_TAP_DOWN : SLOT_TAP_UP;
    case APP_QUICK_LAUNCH_ACTION_COMBO:
      return button == BUTTON_ID_BACK ? SLOT_COMBO_BACK_UP : SLOT_COMBO_UP_DOWN;
    default:
      switch (button) {
        case BUTTON_ID_UP: return SLOT_HOLD_UP;
        case BUTTON_ID_DOWN: return SLOT_HOLD_DOWN;
        case BUTTON_ID_BACK: return SLOT_HOLD_BACK;
        default: return SLOT_HOLD_SELECT;
      }
  }
}

static void window_appear(Window *window) {
  if (s_autostart) {
    s_autostart = false;
    uint8_t dest = s_quick_dests[quick_launch_slot()];
    start(dest == DEST_INHERIT ? s_buttons[row_of(launch_button())] : dest);
  }
}

static void window_unload(Window *window) {
  layer_destroy(s_layer);
}

static void set_confirm(bool confirm) {
  if (confirm == s_confirm) return;
  s_confirm = confirm;
  persist_write_bool(PERSIST_CONFIRM, s_confirm);
  dictation_session_enable_confirmation(s_dictation, s_confirm);
}

static bool set_dests(const Tuple *tuple, uint8_t *current, uint16_t count, bool quick, uint32_t key) {
  uint8_t dests[SLOT_COUNT];
  if (tuple->length != count) return false;
  memcpy(dests, tuple->value->data, count);
  for (int i = 0; i < count; i++) {
    if (dests[i] >= DEST_COUNT && dests[i] != DEST_NONE && !(quick && dests[i] == DEST_INHERIT)) return false;
  }
  if (memcmp(dests, current, count) == 0) return false;
  memcpy(current, dests, count);
  persist_write_data(key, current, count);
  return true;
}

static void inbox_received(DictionaryIterator *iter, void *ctx) {
  Tuple *confirm = dict_find(iter, MESSAGE_KEY_CONFIRM);
  if (confirm) set_confirm(confirm->value->int32 != 0);
  Tuple *buttons = dict_find(iter, MESSAGE_KEY_BUTTONS);
  if (buttons && set_dests(buttons, s_buttons, ROW_COUNT, false, PERSIST_BUTTONS)) layer_mark_dirty(s_layer);
  Tuple *quick = dict_find(iter, MESSAGE_KEY_QUICK);
  if (quick) set_dests(quick, s_quick_dests, SLOT_COUNT, true, PERSIST_QUICK);
  Tuple *ok = dict_find(iter, MESSAGE_KEY_OK);
  if (!ok || !s_reply_timer) return;
  Tuple *result = dict_find(iter, MESSAGE_KEY_RESULT);
  finish(ok->value->int32 != 0, result ? result->value->cstring : "");
}

static void outbox_failed(DictionaryIterator *iter, AppMessageResult reason, void *ctx) {
  if (!s_reply_timer) return;
  if (s_retried) {
    finish(false, PHONE_NOT_CONNECTED);
    return;
  }
  s_retried = true;
  send_text();
}

static void init(void) {
  s_confirm = persist_read_bool(PERSIST_CONFIRM);
  persist_read_data(PERSIST_BUTTONS, s_buttons, sizeof(s_buttons));
  persist_read_data(PERSIST_QUICK, s_quick_dests, sizeof(s_quick_dests));
  s_quick = launch_get_quick_launch_action() != APP_QUICK_LAUNCH_ACTION_NONE;
  s_autostart = s_quick;

  app_message_register_inbox_received(inbox_received);
  app_message_register_outbox_failed(outbox_failed);
  app_message_open(512, TEXT_MAX + 64);

  s_dictation = dictation_session_create(TEXT_MAX, dictation_done, NULL);
  dictation_session_enable_confirmation(s_dictation, s_confirm);

  s_window = window_create();
  window_set_click_config_provider(s_window, click_config);
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = window_load,
    .appear = window_appear,
    .unload = window_unload,
  });
  window_stack_push(s_window, !s_quick);
}

static void deinit(void) {
  light_enable(false);
  dictation_session_destroy(s_dictation);
  window_destroy(s_window);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
