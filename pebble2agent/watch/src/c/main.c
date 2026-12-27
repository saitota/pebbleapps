#include <pebble.h>
#include "agent.h"

#define TEXT_MAX 1024
#define SENT_DELAY_MS 3000
// Longer than the 20 s timeoutMs the phone passes to send_to_agent, so a slow send isn't reported as failed here.
#define REPLY_TIMEOUT_MS 25000
#define PERSIST_CONFIRM 1
#define REPLY_MAX 1024
#define FROM_MAX 64
// Longer than the 2 minutes the phone keeps checking for a reply, so the phone's own "no reply" arrives first.
#define REPLY_WAIT_MS 135000

static const char *const PHONE_NOT_CONNECTED = "Phone not connected";

static Window *s_window;
static Layer *s_layer;
static DictationSession *s_dictation;
static AppTimer *s_exit_timer;
static AppTimer *s_reply_timer;
static Window *s_reply_window;
static ScrollLayer *s_scroll;
static Layer *s_reply_label;
static TextLayer *s_reply_text;

// WAITING: sent, and the agent's reply is on its way (only for agents whose plugin can read replies).
static enum { RECORDING, SENDING, SENT, WAITING, REPLIED, FAILED } s_state;
static bool s_started;
static bool s_retried;
static int32_t s_id;
static bool s_confirm;
static char s_text[TEXT_MAX];
static char s_error[256];
static char s_reply[REPLY_MAX];
static char s_from[FROM_MAX];
static char s_sent_title[FROM_MAX + 8];

static GColor accent(void) {
  return PBL_IF_COLOR_ELSE(AGENT_COLOR, GColorBlack);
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

static void set_state(int state) {
  s_state = state;
  layer_mark_dirty(s_layer);
}

static void exit_app(void *ctx) {
  window_stack_pop_all(true);
}

static void no_reply(void *ctx) {
  s_reply_timer = NULL;
  vibes_double_pulse();
  strncpy(s_error, "No reply yet. Check " AGENT_NAME " later", sizeof(s_error) - 1);
  set_state(FAILED);
}

static void finish(bool ok, bool wait, const char *text) {
  cancel(&s_reply_timer);
  // Back to normal, lit once more so the result can be read.
  light_enable(false);
  light_enable_interaction();
  if (ok) {
    vibes_short_pulse();
    if (wait) {
      set_state(WAITING);
      schedule(&s_reply_timer, REPLY_WAIT_MS, no_reply);
    } else {
      set_state(SENT);
      schedule(&s_exit_timer, SENT_DELAY_MS, exit_app);
    }
    return;
  }
  vibes_double_pulse();
  strncpy(s_error, text, sizeof(s_error) - 1);
  s_error[sizeof(s_error) - 1] = '\0';
  set_state(FAILED);
}

static void reply_timeout(void *ctx) {
  s_reply_timer = NULL;
  finish(false, false, "No reply from phone. Check " AGENT_NAME " before sending again");
}

static void send_text(void) {
  DictionaryIterator *out;
  if (app_message_outbox_begin(&out) != APP_MSG_OK) {
    finish(false, false, PHONE_NOT_CONNECTED);
    return;
  }
  dict_write_int32(out, MESSAGE_KEY_ID, s_id);
  dict_write_cstring(out, MESSAGE_KEY_TEXT, s_text);
  if (app_message_outbox_send() != APP_MSG_OK) {
    finish(false, false, PHONE_NOT_CONNECTED);
    return;
  }
  set_state(SENDING);
  light_enable(true);
  schedule(&s_reply_timer, REPLY_TIMEOUT_MS, reply_timeout);
}

static void start(void) {
  s_state = RECORDING;
  dictation_session_start(s_dictation);
}

static void dictation_done(DictationSession *session, DictationSessionStatus status, char *transcription, void *ctx) {
  switch (status) {
    case DictationSessionStatusSuccess: {
      strncpy(s_text, transcription, sizeof(s_text) - 1);
      s_text[sizeof(s_text) - 1] = '\0';
      time_t seconds;
      uint16_t ms;
      time_ms(&seconds, &ms);
      // The phone ignores an id it has already sent, so the outbox retry can't send it twice.
      // Kept under 2^31 because PebbleKit JS treats integers as signed 32-bit.
      s_id = (int32_t)(seconds % 1000000) * 1000 + ms;
      s_retried = false;
      send_text();
      return;
    }
    case DictationSessionStatusFailureTranscriptionRejected:
    case DictationSessionStatusFailureTranscriptionRejectedWithError:
    case DictationSessionStatusFailureSystemAborted:
      exit_app(NULL);
      return;
    case DictationSessionStatusFailureNoSpeechDetected:
      finish(false, false, "Didn't catch that");
      return;
    case DictationSessionStatusFailureConnectivityError:
      finish(false, false, PHONE_NOT_CONNECTED);
      return;
    case DictationSessionStatusFailureDisabled:
      finish(false, false, "Dictation is off in the Pebble app");
      return;
    default:
      finish(false, false, "Dictation failed");
      return;
  }
}

static GPoint select_point(GRect bounds) {
#if defined(PBL_ROUND)
  return gpoint_from_polar(grect_inset(bounds, GEdgeInsets(12)), GOvalScaleModeFitCircle, DEG_TO_TRIGANGLE(90));
#else
  return GPoint(bounds.size.w - 6, bounds.size.h / 2);
#endif
}

// The smaller face only where the title would otherwise be cut, as on the 144-pixel-wide screens.
static GFont title_font(const char *title, int16_t width) {
  GFont font = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  GSize size = graphics_text_layout_get_content_size(title, font, GRect(0, 0, 1000, 24), GTextOverflowModeWordWrap,
                                                     GTextAlignmentLeft);
  return size.w + 16 <= width ? font : fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
}

// A centred title; filled puts it on a rounded label in the agent's colour, as Sent and the reply's bot name are.
static void draw_title(GContext *ctx, GRect box, const char *title, GColor color, bool filled) {
  GFont font = title_font(title, box.size.w);
  if (filled) {
    GSize size = graphics_text_layout_get_content_size(title, font, box, GTextOverflowModeTrailingEllipsis,
                                                       GTextAlignmentCenter);
    int16_t width = size.w + 16 < box.size.w ? size.w + 16 : box.size.w;
    graphics_context_set_fill_color(ctx, accent());
    graphics_fill_rect(ctx, GRect(box.origin.x + (box.size.w - width) / 2, box.origin.y + 2, width, 22), 4, GCornersAll);
  }
  graphics_context_set_text_color(ctx, color);
  // The 14-point face sits higher in its box, so it is nudged down to stay centred in the label.
  GRect text_box = font == fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD)
                       ? box : GRect(box.origin.x, box.origin.y + 3, box.size.w, box.size.h);
  graphics_draw_text(ctx, title, font, text_box, GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
}

static void update(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);
  int16_t side = PBL_IF_ROUND_ELSE(bounds.size.w / 8, 8);
  int16_t top = PBL_IF_ROUND_ELSE(bounds.size.h / 5, 8);
  GFont small = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  GRect title_box = GRect(side, top, bounds.size.w - side * 2, 24);
  GRect text_box = grect_inset(bounds, GEdgeInsets(top + 28, side, PBL_IF_ROUND_ELSE(bounds.size.h / 8, 8), side));
  const char *title = AGENT_NAME;
  GColor title_color = accent();

  switch (s_state) {
    case SENDING:
      title = SENDING_TITLE;
      title_color = PBL_IF_COLOR_ELSE(GColorDarkGray, GColorBlack);
      break;
    case SENT:
    case WAITING:
    case REPLIED:
      title = s_sent_title[0] ? s_sent_title : SENT_TITLE;
      title_color = GColorWhite;
      break;
    case FAILED:
      graphics_context_set_fill_color(ctx, accent());
      graphics_fill_circle(ctx, select_point(bounds), 4);
      break;
    default:
      break;
  }
  // Sent fills the title's label in place, so nothing moves when Sending becomes Sent.
  draw_title(ctx, title_box, title, title_color, s_state == SENT || s_state == WAITING || s_state == REPLIED);
  if (s_state == RECORDING) return;
  bool failed = s_state == FAILED;
  if (s_state == WAITING) {
    text_box.size.h -= 22;
    graphics_context_set_text_color(ctx, PBL_IF_COLOR_ELSE(GColorDarkGray, GColorBlack));
    graphics_draw_text(ctx, "Waiting for reply...", small, GRect(side, text_box.origin.y + text_box.size.h, text_box.size.w, 22),
                       GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
  }
  graphics_context_set_text_color(ctx, GColorBlack);
  graphics_draw_text(ctx, failed ? s_error : s_text, failed ? small : fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD),
                     text_box, GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
}

static void reply_label_update(Layer *layer, GContext *ctx) {
  draw_title(ctx, layer_get_bounds(layer), s_from, GColorWhite, true);
}

static void reply_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);
  int16_t side = PBL_IF_ROUND_ELSE(bounds.size.w / 8, 6);
  int16_t top = PBL_IF_ROUND_ELSE(bounds.size.h / 8, 4);
  int16_t width = bounds.size.w - side * 2;
  s_scroll = scroll_layer_create(bounds);
  scroll_layer_set_click_config_onto_window(s_scroll, window);
  scroll_layer_set_shadow_hidden(s_scroll, true);
  layer_add_child(root, scroll_layer_get_layer(s_scroll));

  s_reply_label = layer_create(GRect(side, top, width, 24));
  layer_set_update_proc(s_reply_label, reply_label_update);
  scroll_layer_add_child(s_scroll, s_reply_label);

  s_reply_text = text_layer_create(GRect(side, top + 24, width, 2000));
  text_layer_set_text(s_reply_text, s_reply);
  text_layer_set_font(s_reply_text, fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD));
  text_layer_set_text_alignment(s_reply_text, PBL_IF_ROUND_ELSE(GTextAlignmentCenter, GTextAlignmentLeft));
  scroll_layer_add_child(s_scroll, text_layer_get_layer(s_reply_text));
#if defined(PBL_ROUND)
  text_layer_enable_screen_text_flow_and_paging(s_reply_text, 4);
  scroll_layer_set_paging(s_scroll, true);
#endif
  GSize size = text_layer_get_content_size(s_reply_text);
  text_layer_set_size(s_reply_text, GSize(width, size.h + 8));
  scroll_layer_set_content_size(s_scroll, GSize(bounds.size.w, top + 24 + size.h + PBL_IF_ROUND_ELSE(bounds.size.h / 4, 16)));
}

static void reply_unload(Window *window) {
  text_layer_destroy(s_reply_text);
  layer_destroy(s_reply_label);
  scroll_layer_destroy(s_scroll);
}

static void show_reply(const char *text, const char *from) {
  cancel(&s_reply_timer);
  if (!text[0]) {
    no_reply(NULL);
    return;
  }
  strncpy(s_reply, text, sizeof(s_reply) - 1);
  s_reply[sizeof(s_reply) - 1] = '\0';
  strncpy(s_from, from[0] ? from : AGENT_NAME, sizeof(s_from) - 1);
  s_from[sizeof(s_from) - 1] = '\0';
  s_state = REPLIED;
  vibes_short_pulse();
  light_enable_interaction();
  s_reply_window = window_create();
  window_set_window_handlers(s_reply_window, (WindowHandlers) {
    .load = reply_load,
    .unload = reply_unload,
  });
  window_stack_push(s_reply_window, true);
}

static void select_click(ClickRecognizerRef rec, void *ctx) {
  if (s_state == SENT || s_state == FAILED) {
    cancel(&s_exit_timer);
    start();
  }
}

static void click_config(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click);
}

static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_layer, update);
  layer_add_child(root, s_layer);
}

static void window_appear(Window *window) {
  // Back from the reply closes the app rather than returning to the Sent screen.
  if (s_state == REPLIED) {
    exit_app(NULL);
    return;
  }
  if (s_started) return;
  s_started = true;
#ifdef SCREENSHOT_TEXT
  // Only in the build tools/screenshots.mjs makes for the store: open on the Sent screen.
  strcpy(s_text, SCREENSHOT_TEXT);
  set_state(SENT);
#else
  start();
#endif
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

static void inbox_received(DictionaryIterator *iter, void *ctx) {
  Tuple *confirm = dict_find(iter, MESSAGE_KEY_CONFIRM);
  if (confirm) set_confirm(confirm->value->int32 != 0);
  Tuple *id = dict_find(iter, MESSAGE_KEY_ID);
  if (!s_reply_timer || (id && id->value->int32 != s_id)) return;
  Tuple *reply = dict_find(iter, MESSAGE_KEY_REPLY);
  if (reply && s_state == WAITING) {
    Tuple *from = dict_find(iter, MESSAGE_KEY_FROM);
    show_reply(reply->value->cstring, from ? from->value->cstring : "");
    return;
  }
  Tuple *ok = dict_find(iter, MESSAGE_KEY_OK);
  if (!ok || s_state != SENDING) return;
  Tuple *wait = dict_find(iter, MESSAGE_KEY_WAIT);
  Tuple *result = dict_find(iter, MESSAGE_KEY_RESULT);
  Tuple *sent_to = dict_find(iter, MESSAGE_KEY_FROM);
  const char *bot = sent_to ? sent_to->value->cstring : "";
  if (*bot) {
    snprintf(s_sent_title, sizeof(s_sent_title), "Sent to %s", bot);
  } else {
    s_sent_title[0] = '\0';
  }
  finish(ok->value->int32 != 0, wait && wait->value->int32 != 0, result ? result->value->cstring : "");
}

static void outbox_failed(DictionaryIterator *iter, AppMessageResult reason, void *ctx) {
  if (!s_reply_timer || s_state != SENDING) return;
  if (s_retried) {
    finish(false, false, PHONE_NOT_CONNECTED);
    return;
  }
  s_retried = true;
  send_text();
}

static void init(void) {
  s_confirm = persist_read_bool(PERSIST_CONFIRM);
  app_message_register_inbox_received(inbox_received);
  app_message_register_outbox_failed(outbox_failed);
  app_message_open(REPLY_MAX + FROM_MAX + 64, TEXT_MAX + 64);

  s_dictation = dictation_session_create(TEXT_MAX, dictation_done, NULL);
  dictation_session_enable_confirmation(s_dictation, s_confirm);

  s_window = window_create();
  window_set_click_config_provider(s_window, click_config);
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = window_load,
    .appear = window_appear,
    .unload = window_unload,
  });
  window_stack_push(s_window, false);
}

static void deinit(void) {
  light_enable(false);
  if (s_reply_window) window_destroy(s_reply_window);
  dictation_session_destroy(s_dictation);
  window_destroy(s_window);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
