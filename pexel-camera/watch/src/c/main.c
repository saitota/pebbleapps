#include <pebble.h>

#define HELLO_RETRY_MS 1000
#define NO_FRAME_TIMEOUT_MS 5000
#define STATUS_SHOW_MS 2000
#define GUIDE_SHOW_MS 4000
#define LONG_CLICK_MS 500
#define PERSIST_KEY_FIT 1
#define PROTOCOL_VERSION 1
#define GUIDE_ROWS 3

static const char *const GUIDE_LABELS[GUIDE_ROWS] = {"Zoom +", "Shutter", "Zoom -"};

enum {
  STATUS_OK = 0,
  STATUS_CAMERA_NOT_OPEN = 1,
  STATUS_SHUTTER_NOT_FOUND = 2,
  STATUS_INCOMPATIBLE = 3,
  STATUS_ACCESSIBILITY_OFF = 4,
  STATUS_ZOOM_UNAVAILABLE = 5,
  STATUS_CAMERA_GONE = 6,
};

static Window *s_window;
static BitmapLayer *s_bitmap_layer;
static TextLayer *s_text_layer;
static Layer *s_guide_layer;
static Layer *s_camera_gone_layer;
static GBitmap *s_frame;
#ifdef PBL_COLOR
static GColor s_palette[4];
#endif
static uint32_t s_frame_size;
static uint32_t s_chunk_size;
static AppTimer *s_no_frame_timer;
static AppTimer *s_hello_retry_timer;
static AppTimer *s_hide_text_timer;
static AppTimer *s_guide_timer;
static bool s_fit;
static bool s_stopped;
static bool s_guide_shown;
static bool s_camera_gone;

static void schedule(AppTimer **timer, uint32_t ms, AppTimerCallback callback) {
  if (*timer) {
    app_timer_reschedule(*timer, ms);
  } else {
    *timer = app_timer_register(ms, callback, NULL);
  }
}

static void cancel(AppTimer **timer) {
  if (*timer) {
    app_timer_cancel(*timer);
    *timer = NULL;
  }
}

static void show_text(const char *text) {
  cancel(&s_hide_text_timer);
  text_layer_set_text(s_text_layer, text);
  layer_set_hidden(text_layer_get_layer(s_text_layer), false);
}

static void hide_text(void *context) {
  s_hide_text_timer = NULL;
  layer_set_hidden(text_layer_get_layer(s_text_layer), true);
}

static void show_text_briefly(const char *text) {
  show_text(text);
  s_hide_text_timer = app_timer_register(STATUS_SHOW_MS, hide_text, NULL);
}

static void set_camera_gone(bool gone) {
  s_camera_gone = gone;
  layer_set_hidden(s_camera_gone_layer, !gone);
}

static void hide_guide(void *context) {
  s_guide_timer = NULL;
  layer_set_hidden(s_guide_layer, true);
}

// Shown over the first frame rather than at launch, so it never covers "Waiting for phone".
static void show_guide(void) {
  s_guide_shown = true;
  layer_set_hidden(s_guide_layer, false);
  s_guide_timer = app_timer_register(GUIDE_SHOW_MS, hide_guide, NULL);
}

static void dismiss_guide(void) {
  if (s_guide_timer) {
    cancel(&s_guide_timer);
    layer_set_hidden(s_guide_layer, true);
  }
}

static void send_hello(void);

static void no_frame_timeout(void *context) {
  s_no_frame_timer = NULL;
  send_hello();
}

static void hello_retry(void *context) {
  s_hello_retry_timer = NULL;
  send_hello();
}

// The phone restarts its frame loop on every HELLO, so resending it is how the watch recovers
// when the phone app was restarted or stopped streaming.
static void send_hello(void) {
  if (s_stopped) {
    return;
  }
  cancel(&s_hello_retry_timer);
  DictionaryIterator *iter;
  if (app_message_outbox_begin(&iter) != APP_MSG_OK) {
    schedule(&s_hello_retry_timer, HELLO_RETRY_MS, hello_retry);
    return;
  }
  GSize size = gbitmap_get_bounds(s_frame).size;
  dict_write_uint32(iter, MESSAGE_KEY_WIDTH, size.w);
  dict_write_uint32(iter, MESSAGE_KEY_HEIGHT, size.h);
  dict_write_uint32(iter, MESSAGE_KEY_ROW_BYTES, gbitmap_get_bytes_per_row(s_frame));
  dict_write_uint32(iter, MESSAGE_KEY_CHUNK_SIZE, s_chunk_size);
  dict_write_uint8(iter, MESSAGE_KEY_ROUND, PBL_IF_ROUND_ELSE(1, 0));
  dict_write_uint8(iter, MESSAGE_KEY_FIT, s_fit ? 1 : 0);
  dict_write_uint8(iter, MESSAGE_KEY_PROTOCOL_VERSION, PROTOCOL_VERSION);
  dict_write_uint8(iter, MESSAGE_KEY_BITS_PER_PIXEL, PBL_IF_COLOR_ELSE(2, 1));
  app_message_outbox_send();
  schedule(&s_no_frame_timer, NO_FRAME_TIMEOUT_MS, no_frame_timeout);
}

static uint32_t hello_size(void) {
  return dict_calc_buffer_size(8, sizeof(uint32_t), sizeof(uint32_t), sizeof(uint32_t), sizeof(uint32_t),
                               sizeof(uint8_t), sizeof(uint8_t), sizeof(uint8_t), sizeof(uint8_t));
}

static void send_int8(uint32_t key, int8_t value) {
  DictionaryIterator *iter;
  if (app_message_outbox_begin(&iter) != APP_MSG_OK) {
    vibes_double_pulse();
    show_text_briefly("Busy, try again");
    return;
  }
  dict_write_int8(iter, key, value);
  app_message_outbox_send();
}

static void receive_frame(Tuple *offset, Tuple *data) {
  uint32_t start = offset->value->uint32;
  if (start + data->length > s_frame_size) {
    return;
  }
  memcpy(gbitmap_get_data(s_frame) + start, data->value->data, data->length);
  if (start + data->length == s_frame_size) {
    layer_mark_dirty(bitmap_layer_get_layer(s_bitmap_layer));
    set_camera_gone(false);
    if (!s_hide_text_timer) {
      layer_set_hidden(text_layer_get_layer(s_text_layer), true);
    }
    if (!s_guide_shown) {
      show_guide();
    }
  }
  schedule(&s_no_frame_timer, NO_FRAME_TIMEOUT_MS, no_frame_timeout);
}

static void receive_status(uint8_t status) {
  switch (status) {
    case STATUS_OK:
      vibes_short_pulse();
      return;
    case STATUS_INCOMPATIBLE:
      s_stopped = true;
      cancel(&s_no_frame_timer);
      cancel(&s_hello_retry_timer);
      show_text("Update the watch and phone apps");
      return;
    case STATUS_ACCESSIBILITY_OFF:
      show_text("Turn on Pexel Camera on phone");
      return;
  }
  if (status == STATUS_CAMERA_GONE) {
    // Black replaces the old image, and the message stays until the next full frame.
    // Until then Select reopens Pixel Camera instead of taking a photo.
    set_camera_gone(true);
    memset(gbitmap_get_data(s_frame), 0, s_frame_size);
    layer_mark_dirty(bitmap_layer_get_layer(s_bitmap_layer));
    dismiss_guide();
    vibes_short_pulse();
    cancel(&s_hide_text_timer);
    hide_text(NULL);
    return;
  }
  if (status == STATUS_CAMERA_NOT_OPEN && s_camera_gone) {
    return;
  }
  vibes_double_pulse();
  switch (status) {
    case STATUS_CAMERA_NOT_OPEN:
      show_text_briefly("Camera is not open");
      break;
    case STATUS_ZOOM_UNAVAILABLE:
      show_text_briefly("Can't zoom");
      break;
    default:
      show_text_briefly("Shutter not found");
      break;
  }
}

static void inbox_received(DictionaryIterator *iter, void *context) {
  Tuple *offset = dict_find(iter, MESSAGE_KEY_FRAME_OFFSET);
  Tuple *data = dict_find(iter, MESSAGE_KEY_FRAME_DATA);
  if (offset && data) {
    receive_frame(offset, data);
  }
  Tuple *status = dict_find(iter, MESSAGE_KEY_STATUS);
  if (status) {
    receive_status(status->value->uint8);
  }
}

static void outbox_failed(DictionaryIterator *iter, AppMessageResult reason, void *context) {
  if (dict_find(iter, MESSAGE_KEY_WIDTH)) {
    schedule(&s_hello_retry_timer, HELLO_RETRY_MS, hello_retry);
    return;
  }
  vibes_double_pulse();
  show_text_briefly("Phone did not respond");
}

static void select_click(ClickRecognizerRef recognizer, void *context) {
  dismiss_guide();
  send_int8(s_camera_gone ? MESSAGE_KEY_OPEN_CAMERA : MESSAGE_KEY_SHUTTER, 1);
}

static void select_long_click(ClickRecognizerRef recognizer, void *context) {
  dismiss_guide();
  s_fit = !s_fit;
  persist_write_bool(PERSIST_KEY_FIT, s_fit);
  show_text_briefly(s_fit ? "Whole photo" : "Fill screen");
  send_hello();
}

static void up_click(ClickRecognizerRef recognizer, void *context) {
  dismiss_guide();
  send_int8(MESSAGE_KEY_ZOOM, 1);
}

static void down_click(ClickRecognizerRef recognizer, void *context) {
  dismiss_guide();
  send_int8(MESSAGE_KEY_ZOOM, -1);
}

static void click_config(void *context) {
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click);
  window_long_click_subscribe(BUTTON_ID_SELECT, LONG_CLICK_MS, select_long_click, NULL);
  window_single_click_subscribe(BUTTON_ID_UP, up_click);
  window_single_click_subscribe(BUTTON_ID_DOWN, down_click);
}

static GColor accent(void) {
  return PBL_IF_COLOR_ELSE(GColorRed, GColorWhite);
}

// Next to the button it labels, as in Pindex01: the inset is Pindex01's 20 px on Round 2.
static GPoint button_point(GRect bounds, int row) {
#if defined(PBL_ROUND)
  return gpoint_from_polar(grect_inset(bounds, GEdgeInsets(bounds.size.w / 13)), GOvalScaleModeFitCircle,
                           DEG_TO_TRIGANGLE(60 + 30 * row));
#else
  return GPoint(bounds.size.w - 14, bounds.size.h * (row + 1) / (GUIDE_ROWS + 1));
#endif
}

#ifdef PBL_COLOR
static uint8_t darker(uint8_t channel) {
  return channel ? channel - 1 : 0;
}
#endif

// Pebble has no alpha, so the finder is darkened one step in place. One bit per pixel can only
// darken into noise that the words get lost in, so black and white covers it instead.
static void dim(GContext *ctx, GRect bounds) {
#ifdef PBL_COLOR
  GBitmap *frame = graphics_capture_frame_buffer(ctx);
  if (!frame) {
    return;
  }
  for (int y = 0; y < bounds.size.h; y++) {
    GBitmapDataRowInfo row = gbitmap_get_data_row_info(frame, y);
    for (int x = row.min_x; x <= row.max_x; x++) {
      uint8_t c = row.data[x];
      row.data[x] = (c & 0xC0) | darker((c >> 4) & 3) << 4 | darker((c >> 2) & 3) << 2 | darker(c & 3);
    }
  }
  graphics_release_frame_buffer(ctx, frame);
#else
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);
#endif
}

// A black edge keeps the words readable over a bright finder.
static void draw_label(GContext *ctx, const char *text, GFont font, GRect box, GTextAlignment alignment, GColor color) {
  static const GPoint EDGE[] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
  graphics_context_set_text_color(ctx, GColorBlack);
  for (size_t i = 0; i < ARRAY_LENGTH(EDGE); i++) {
    GRect shifted = GRect(box.origin.x + EDGE[i].x, box.origin.y + EDGE[i].y, box.size.w, box.size.h);
    graphics_draw_text(ctx, text, font, shifted, GTextOverflowModeTrailingEllipsis, alignment, NULL);
  }
  graphics_context_set_text_color(ctx, color);
  graphics_draw_text(ctx, text, font, box, GTextOverflowModeTrailingEllipsis, alignment, NULL);
}

static void draw_title(GContext *ctx, GRect bounds, const char *text) {
  draw_label(ctx, text, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD),
             GRect(0, PBL_IF_ROUND_ELSE(14, 2), bounds.size.w, 24), GTextAlignmentCenter, accent());
}

static void draw_button(GContext *ctx, GRect bounds, int row, const char *text) {
  GPoint dot = button_point(bounds, row);
  draw_label(ctx, text, fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD), GRect(0, dot.y - 18, dot.x - 10, 32),
             GTextAlignmentRight, GColorWhite);
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_circle(ctx, dot, 5);
  graphics_context_set_fill_color(ctx, accent());
  graphics_fill_circle(ctx, dot, 4);
}

static void draw_guide(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);
  dim(ctx, bounds);
  draw_title(ctx, bounds, "Pexel Camera");
  for (int row = 0; row < GUIDE_ROWS; row++) {
    draw_button(ctx, bounds, row, GUIDE_LABELS[row]);
  }
  GPoint select = button_point(bounds, 1);
  draw_label(ctx, "Hold: Whole / Fill", fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
             GRect(0, select.y + 10, select.x - 10, 18), GTextAlignmentRight,
             PBL_IF_COLOR_ELSE(GColorLightGray, GColorWhite));
}

static void draw_camera_gone(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);
  draw_title(ctx, bounds, "Camera closed");
  draw_button(ctx, bounds, 1, "Reopen");
}

static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);

  s_bitmap_layer = bitmap_layer_create(bounds);
  bitmap_layer_set_bitmap(s_bitmap_layer, s_frame);
  layer_add_child(root, bitmap_layer_get_layer(s_bitmap_layer));

  s_camera_gone_layer = layer_create(bounds);
  layer_set_update_proc(s_camera_gone_layer, draw_camera_gone);
  layer_set_hidden(s_camera_gone_layer, true);
  layer_add_child(root, s_camera_gone_layer);

  GRect text_frame = GRect(0, 0, bounds.size.w, 48);
  grect_align(&text_frame, &bounds, GAlignCenter, false);
  s_text_layer = text_layer_create(text_frame);
  text_layer_set_background_color(s_text_layer, GColorBlack);
  text_layer_set_text_color(s_text_layer, GColorWhite);
  text_layer_set_font(s_text_layer, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD));
  text_layer_set_text_alignment(s_text_layer, GTextAlignmentCenter);
  layer_add_child(root, text_layer_get_layer(s_text_layer));
  show_text("Waiting for phone");

  s_guide_layer = layer_create(bounds);
  layer_set_update_proc(s_guide_layer, draw_guide);
  layer_set_hidden(s_guide_layer, true);
  layer_add_child(root, s_guide_layer);
}

static void window_unload(Window *window) {
  cancel(&s_guide_timer);
  cancel(&s_hide_text_timer);
  layer_destroy(s_guide_layer);
  text_layer_destroy(s_text_layer);
  layer_destroy(s_camera_gone_layer);
  bitmap_layer_destroy(s_bitmap_layer);
}

static void init(void) {
  s_fit = persist_exists(PERSIST_KEY_FIT) ? persist_read_bool(PERSIST_KEY_FIT) : true;
  GSize size = GSize(PBL_DISPLAY_WIDTH, PBL_DISPLAY_HEIGHT);
#ifdef PBL_COLOR
  s_palette[0] = GColorBlack;
  s_palette[1] = GColorDarkGray;
  s_palette[2] = GColorLightGray;
  s_palette[3] = GColorWhite;
  s_frame = gbitmap_create_blank_with_palette(size, GBitmapFormat2BitPalette, s_palette, false);
#else
  s_frame = gbitmap_create_blank(size, GBitmapFormat1Bit);
#endif
  s_frame_size = gbitmap_get_bytes_per_row(s_frame) * size.h;

  s_window = window_create();
  window_set_background_color(s_window, GColorBlack);
  window_set_click_config_provider(s_window, click_config);
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = window_load,
    .unload = window_unload,
  });
  window_stack_push(s_window, false);
  light_enable(true);

  app_message_register_inbox_received(inbox_received);
  app_message_register_outbox_failed(outbox_failed);
  uint32_t inbox_size = app_message_inbox_size_maximum();
  app_message_open(inbox_size, hello_size());
  s_chunk_size = inbox_size - dict_calc_buffer_size(2, sizeof(uint32_t), 0);
  send_hello();
}

static void deinit(void) {
  cancel(&s_no_frame_timer);
  cancel(&s_hello_retry_timer);
  light_enable(false);
  window_destroy(s_window);
  gbitmap_destroy(s_frame);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
