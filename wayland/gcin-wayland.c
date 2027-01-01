/* Native Wayland input method bridge for gcin.
 *
 * Implements zwp_input_method_v2 and forwards unhandled keys back to the
 * compositor via zwp_virtual_keyboard_v1, while delegating all input method
 * state and composition logic to the running gcin daemon over gcin-im-client.
 */

#define _DEFAULT_SOURCE
#include <sys/types.h>

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#if defined(__linux__)
#include <linux/input-event-codes.h>
#include <sys/timerfd.h>
#elif defined(__FreeBSD__)
#include <sys/event.h>
#endif
#ifndef BTN_LEFT
#define BTN_LEFT 0x110
#endif
#include <unistd.h>

#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

#include "fractional-scale-v1-client-protocol.h"
#include "gcin-im-client.h"
#include "gcin-version.h"
#include "gcin-wayland-popup.h"
#include "input-method-unstable-v2-client-protocol.h"
#include "viewporter-client-protocol.h"
#include "virtual-keyboard-unstable-v1-client-protocol.h"

/* Values from text-input-unstable-v3.xml content_hint / content_purpose. */
#define TI_HINT_SENSITIVE_DATA 0x80
#define TI_PURPOSE_PASSWORD 8
#define TI_PURPOSE_PIN 9

#define MAX_WL_OUTPUTS 8

typedef struct {
  uint32_t name;
  struct wl_output *output;
  int scale;
} WaylandOutput;

typedef struct {
  struct wl_display *display;
  struct wl_registry *registry;
  struct wl_compositor *compositor;
  struct wl_shm *shm;
  struct wl_seat *seat;
  struct wl_pointer *pointer;
  bool pointer_on_popup;
  double pointer_x;
  double pointer_y;
  double axis_acc;
  bool axis_discrete_seen;
  WaylandOutput outputs[MAX_WL_OUTPUTS];
  struct wl_output *active_output;
  int output_scale;
  struct zwp_input_method_manager_v2 *im_manager;
  struct zwp_input_method_v2 *im;
  struct zwp_input_method_keyboard_grab_v2 *grab;
  struct zwp_virtual_keyboard_manager_v1 *vkb_manager;
  struct zwp_virtual_keyboard_v1 *vkb;
  struct wp_fractional_scale_manager_v1 *fractional_scale_manager;
  struct wp_viewporter *viewporter;
  GcinWaylandPopup popup;

  struct xkb_context *xkb_ctx;
  struct xkb_keymap *xkb_keymap;
  struct xkb_state *xkb_state;

  GCIN_client_handle *gcin;
  time_t last_reconnect_attempt;
  bool debug;

  uint32_t serial;
  bool active;
  bool pending_activate;
  bool pending_deactivate;
  bool has_preedit;

  uint32_t content_hint;
  uint32_t content_purpose;
  uint32_t pending_hint;
  uint32_t pending_purpose;

  bool has_keymap;

  int repeat_fd;
  int32_t repeat_rate;
  int32_t repeat_delay;
  bool repeating;
  uint32_t repeat_key;
  uint32_t repeat_time;
} WaylandState;

static volatile sig_atomic_t running = 1;

static void on_signal(int signo)
{
  (void)signo;
  running = 0;
}

static bool ensure_gcin_connected(WaylandState *st)
{
  /* The client library returns a handle with fd 0 while the daemon is not ready. */
  if (st->gcin && st->gcin->fd > 0)
    return true;
  if (st->gcin) {
    gcin_im_client_close(st->gcin);
    st->gcin = NULL;
  }
  struct timespec now;
  if (clock_gettime(CLOCK_MONOTONIC, &now) == 0 &&
      st->last_reconnect_attempt > 0 &&
      now.tv_sec - st->last_reconnect_attempt < 2)
    return false;
  st->last_reconnect_attempt = clock_gettime(CLOCK_MONOTONIC, &now) == 0 ? now.tv_sec : 0;
  st->gcin = gcin_im_client_open(NULL);
  if (!st->gcin || st->gcin->fd <= 0)
    return false;
  if (st->debug)
    fprintf(stderr, "gcin-wayland: connected to gcin daemon\n");
  if (st->active) {
    int ret = 0;
    gcin_im_client_focus_in(st->gcin);
    gcin_im_client_set_flags(st->gcin,
                             FLAG_GCIN_client_handle_use_preedit | FLAG_GCIN_client_handle_no_popup,
                             &ret);
  }
  return true;
}

static bool is_sensitive_field(const WaylandState *st)
{
  if (st->content_hint & TI_HINT_SENSITIVE_DATA)
    return true;
  return st->content_purpose == TI_PURPOSE_PASSWORD || st->content_purpose == TI_PURPOSE_PIN;
}

static int32_t utf8_byte_offset(const char *s, int chars)
{
  const unsigned char *p = (const unsigned char *)s;
  int n = 0;
  if (!s || chars <= 0)
    return 0;
  while (*p && n < chars) {
    p++;
    while (*p && (*p & 0xc0) == 0x80)
      p++;
    n++;
  }
  return (int32_t)(p - (const unsigned char *)s);
}

static unsigned int xkb_mods_to_x11(struct xkb_state *state)
{
  unsigned int mask = 0;
  if (!state)
    return 0;
  if (xkb_state_mod_name_is_active(state, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_EFFECTIVE) > 0)
    mask |= ShiftMask;
  if (xkb_state_mod_name_is_active(state, XKB_MOD_NAME_CAPS, XKB_STATE_MODS_EFFECTIVE) > 0)
    mask |= LockMask;
  if (xkb_state_mod_name_is_active(state, XKB_MOD_NAME_CTRL, XKB_STATE_MODS_EFFECTIVE) > 0)
    mask |= ControlMask;
  if (xkb_state_mod_name_is_active(state, XKB_MOD_NAME_ALT, XKB_STATE_MODS_EFFECTIVE) > 0)
    mask |= Mod1Mask;
  if (xkb_state_mod_name_is_active(state, XKB_MOD_NAME_NUM, XKB_STATE_MODS_EFFECTIVE) > 0)
    mask |= Mod2Mask;
  return mask;
}

static void sync_preedit(WaylandState *st)
{
  if (!st->gcin || !st->im)
    return;

  char *str = NULL;
  GCIN_PREEDIT_ATTR att[GCIN_PREEDIT_ATTR_MAX_N];
  int cursor = 0, sub_comp_len = 0;
  gcin_im_client_get_preedit(st->gcin, &str, att, &cursor, &sub_comp_len);

  if (str && str[0]) {
    int32_t byte_cur = utf8_byte_offset(str, cursor);
    int32_t byte_end = byte_cur;
    if (sub_comp_len > 0) {
      int32_t end = utf8_byte_offset(str, cursor + sub_comp_len);
      if (end > byte_cur)
        byte_end = end;
    }
    zwp_input_method_v2_set_preedit_string(st->im, str, byte_cur, byte_end);
    st->has_preedit = true;
  } else if (st->has_preedit) {
    zwp_input_method_v2_set_preedit_string(st->im, "", 0, 0);
    st->has_preedit = false;
  }
  free(str);
}

static void sync_candidates(WaylandState *st)
{
  if (!st->gcin || !st->im)
    return;

  char *cands = NULL;
  int highlight = -1, flags = 0;
  int count = gcin_im_client_get_candidates(st->gcin, &cands, &highlight, &flags);
  if (count > 0 && cands)
    gcin_wayland_popup_update(&st->popup, cands, count, highlight, flags);
  else
    gcin_wayland_popup_hide(&st->popup);
  free(cands);
}

static void ensure_vkb(WaylandState *st)
{
  if (!st->vkb && st->vkb_manager && st->seat)
    st->vkb = zwp_virtual_keyboard_manager_v1_create_virtual_keyboard(st->vkb_manager, st->seat);
}

static void kb_keymap(void *data, struct zwp_input_method_keyboard_grab_v2 *grab,
                      uint32_t format, int32_t fd, uint32_t size)
{
  WaylandState *st = data;
  (void)grab;

  if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 || size == 0) {
    close(fd);
    return;
  }

  char *map_shm = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
  if (map_shm == MAP_FAILED) {
    close(fd);
    return;
  }

  struct xkb_keymap *keymap = xkb_keymap_new_from_string(
      st->xkb_ctx, map_shm, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
  munmap(map_shm, size);

  if (keymap) {
    struct xkb_state *state = xkb_state_new(keymap);
    if (state) {
      xkb_state_unref(st->xkb_state);
      xkb_keymap_unref(st->xkb_keymap);
      st->xkb_keymap = keymap;
      st->xkb_state = state;
      st->has_keymap = true;
    } else {
      xkb_keymap_unref(keymap);
    }
  }

  ensure_vkb(st);
  if (st->vkb)
    zwp_virtual_keyboard_v1_keymap(st->vkb, format, fd, size);

  close(fd);
}

static void kb_modifiers(void *data, struct zwp_input_method_keyboard_grab_v2 *grab,
                         uint32_t serial, uint32_t mods_depressed, uint32_t mods_latched,
                         uint32_t mods_locked, uint32_t group)
{
  WaylandState *st = data;
  (void)grab;
  (void)serial;

  if (st->xkb_state)
    xkb_state_update_mask(st->xkb_state, mods_depressed, mods_latched, mods_locked, 0, 0, group);

  if (st->vkb)
    zwp_virtual_keyboard_v1_modifiers(st->vkb, mods_depressed, mods_latched, mods_locked, group);
}

static void repeat_stop(WaylandState *st)
{
  st->repeating = false;
#if defined(__linux__)
  if (st->repeat_fd >= 0) {
    struct itimerspec off = { { 0, 0 }, { 0, 0 } };
    timerfd_settime(st->repeat_fd, 0, &off, NULL);
  }
#elif defined(__FreeBSD__)
  if (st->repeat_fd >= 0) {
    struct kevent ev;
    EV_SET(&ev, 1, EVFILT_TIMER, EV_DELETE, 0, 0, NULL);
    kevent(st->repeat_fd, &ev, 1, NULL, 0, NULL);
  }
#endif
}

static void repeat_start(WaylandState *st, uint32_t key, uint32_t time)
{
#if defined(__linux__) || defined(__FreeBSD__)
  if (st->repeat_fd < 0 || st->repeat_rate <= 0 || st->repeat_delay < 0 ||
      !st->xkb_keymap || !xkb_keymap_key_repeats(st->xkb_keymap, key + 8)) {
    repeat_stop(st);
    return;
  }

  st->repeat_key = key;
  st->repeat_time = time;
  st->repeating = true;
#if defined(__linux__)
  long long interval_ns = 1000000000LL / st->repeat_rate;
  struct itimerspec ts = {
    .it_value = { st->repeat_delay / 1000, (st->repeat_delay % 1000) * 1000000L },
    .it_interval = { (time_t)(interval_ns / 1000000000LL), (long)(interval_ns % 1000000000LL) },
  };
  timerfd_settime(st->repeat_fd, 0, &ts, NULL);
#elif defined(__FreeBSD__)
  struct kevent ev;
  int64_t delay_ms = st->repeat_delay > 0 ? st->repeat_delay : 1;
  EV_SET(&ev, 1, EVFILT_TIMER, EV_ADD | EV_ONESHOT, NOTE_MSECONDS, delay_ms, NULL);
  kevent(st->repeat_fd, &ev, 1, NULL, 0, NULL);
#endif
#else
  (void)key;
  (void)time;
  repeat_stop(st);
#endif
}

static bool dispatch_key(WaylandState *st, uint32_t time, uint32_t key, uint32_t state)
{
  bool handled = false;
  char *rstr = NULL;

  if (st->active && st->xkb_state && !is_sensitive_field(st) && ensure_gcin_connected(st)) {
    xkb_keycode_t xkb_key = key + 8;
    xkb_keysym_t sym = xkb_state_key_get_one_sym(st->xkb_state, xkb_key);
    unsigned int mods = xkb_mods_to_x11(st->xkb_state);

    if (state == WL_KEYBOARD_KEY_STATE_PRESSED)
      handled = gcin_im_client_forward_key_press(st->gcin, (KeySym)sym, mods, &rstr) != 0;
    else
      handled = gcin_im_client_forward_key_release(st->gcin, (KeySym)sym, mods, &rstr) != 0;

    if (rstr && rstr[0]) {
      zwp_input_method_v2_commit_string(st->im, rstr);
      handled = true;
    }
    free(rstr);

    if (handled) {
      sync_preedit(st);
      zwp_input_method_v2_commit(st->im, st->serial);
      sync_candidates(st);
    }
  }

  if (!handled && st->vkb)
    zwp_virtual_keyboard_v1_key(st->vkb, time, key, state);

  return handled;
}

static void kb_key(void *data, struct zwp_input_method_keyboard_grab_v2 *grab,
                   uint32_t serial, uint32_t time, uint32_t key, uint32_t state)
{
  WaylandState *st = data;
  (void)grab;
  (void)serial;

  bool handled = dispatch_key(st, time, key, state);

  if (state == WL_KEYBOARD_KEY_STATE_PRESSED) {
    /* Only repeat keys handled by gcin; unhandled keys repeat in the app via vkb. */
    if (handled)
      repeat_start(st, key, time);
    else
      repeat_stop(st);
  } else if (st->repeating && key == st->repeat_key) {
    repeat_stop(st);
  }
}

static void kb_repeat_info(void *data, struct zwp_input_method_keyboard_grab_v2 *grab,
                           int32_t rate, int32_t delay)
{
  WaylandState *st = data;
  (void)grab;
  st->repeat_rate = rate;
  st->repeat_delay = delay;
  if (rate <= 0)
    repeat_stop(st);
}

static const struct zwp_input_method_keyboard_grab_v2_listener kb_listener = {
  .keymap = kb_keymap,
  .key = kb_key,
  .modifiers = kb_modifiers,
  .repeat_info = kb_repeat_info,
};

static void forward_special_key(WaylandState *st, KeySym sym)
{
  if (!st->active || !st->im || is_sensitive_field(st) || !ensure_gcin_connected(st))
    return;

  char *rstr = NULL;
  bool handled = gcin_im_client_forward_key_press(st->gcin, sym, 0, &rstr) != 0;
  if (rstr && rstr[0]) {
    zwp_input_method_v2_commit_string(st->im, rstr);
    handled = true;
  }
  free(rstr);

  if (handled) {
    sync_preedit(st);
    zwp_input_method_v2_commit(st->im, st->serial);
    sync_candidates(st);
  }
}

static void forward_selection_key(WaylandState *st, char sel_key)
{
  unsigned char uc = (unsigned char)sel_key;
  if (uc < 0x20 || uc > 0x7e)
    return;
  forward_special_key(st, (KeySym)uc);
}

static void pointer_enter(void *data, struct wl_pointer *pointer, uint32_t serial,
                          struct wl_surface *surface, wl_fixed_t surface_x, wl_fixed_t surface_y)
{
  WaylandState *st = data;
  (void)pointer;
  (void)serial;
  if (st->popup.surface && surface == st->popup.surface) {
    st->pointer_on_popup = true;
    st->pointer_x = wl_fixed_to_double(surface_x);
    st->pointer_y = wl_fixed_to_double(surface_y);
    gcin_wayland_popup_set_hover(&st->popup, (int)st->pointer_x, (int)st->pointer_y);
  } else {
    st->pointer_on_popup = false;
    gcin_wayland_popup_clear_hover(&st->popup);
  }
}

static void pointer_leave(void *data, struct wl_pointer *pointer, uint32_t serial,
                          struct wl_surface *surface)
{
  WaylandState *st = data;
  (void)pointer;
  (void)serial;
  if (!surface || surface == st->popup.surface) {
    st->pointer_on_popup = false;
    st->axis_acc = 0.0;
    st->axis_discrete_seen = false;
    gcin_wayland_popup_clear_hover(&st->popup);
  }
}

static void pointer_motion(void *data, struct wl_pointer *pointer, uint32_t time,
                           wl_fixed_t surface_x, wl_fixed_t surface_y)
{
  WaylandState *st = data;
  (void)pointer;
  (void)time;
  if (st->pointer_on_popup) {
    st->pointer_x = wl_fixed_to_double(surface_x);
    st->pointer_y = wl_fixed_to_double(surface_y);
    gcin_wayland_popup_set_hover(&st->popup, (int)st->pointer_x, (int)st->pointer_y);
  }
}

static void pointer_button(void *data, struct wl_pointer *pointer, uint32_t serial,
                           uint32_t time, uint32_t button, uint32_t state)
{
  WaylandState *st = data;
  (void)pointer;
  (void)serial;
  (void)time;
  if (button != BTN_LEFT || state != WL_POINTER_BUTTON_STATE_PRESSED)
    return;
  if (!st->pointer_on_popup || !st->popup.surface)
    return;
  int action = gcin_wayland_popup_hit_test(&st->popup,
                                           (int)st->pointer_x,
                                           (int)st->pointer_y);
  if (action == GCIN_WAYLAND_HIT_PAGE_UP)
    forward_special_key(st, XK_Page_Up);
  else if (action == GCIN_WAYLAND_HIT_PAGE_DOWN)
    forward_special_key(st, XK_Page_Down);
  else if (action > 0)
    forward_selection_key(st, (char)action);
}

static void pointer_axis(void *data, struct wl_pointer *pointer, uint32_t time,
                         uint32_t axis, wl_fixed_t value)
{
  WaylandState *st = data;
  (void)pointer;
  (void)time;
  if (!st->pointer_on_popup || axis != WL_POINTER_AXIS_VERTICAL_SCROLL)
    return;
  if (!st->axis_discrete_seen)
    st->axis_acc += wl_fixed_to_double(value);
}

static void pointer_frame(void *data, struct wl_pointer *pointer)
{
  WaylandState *st = data;
  (void)pointer;
  if (st->pointer_on_popup && !st->axis_discrete_seen) {
    if (st->axis_acc <= -15.0) {
      forward_special_key(st, XK_Page_Up);
      st->axis_acc = 0.0;
    } else if (st->axis_acc >= 15.0) {
      forward_special_key(st, XK_Page_Down);
      st->axis_acc = 0.0;
    }
  }
  st->axis_discrete_seen = false;
}

static void pointer_axis_source(void *data, struct wl_pointer *pointer, uint32_t axis_source)
{
  (void)data; (void)pointer; (void)axis_source;
}

static void pointer_axis_stop(void *data, struct wl_pointer *pointer, uint32_t time, uint32_t axis)
{
  WaylandState *st = data;
  (void)pointer; (void)time;
  if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL)
    st->axis_acc = 0.0;
}

static void pointer_axis_discrete(void *data, struct wl_pointer *pointer, uint32_t axis, int32_t discrete)
{
  WaylandState *st = data;
  (void)pointer;
  if (!st->pointer_on_popup || axis != WL_POINTER_AXIS_VERTICAL_SCROLL || discrete == 0)
    return;
  st->axis_discrete_seen = true;
  st->axis_acc = 0.0;
  forward_special_key(st, discrete < 0 ? XK_Page_Up : XK_Page_Down);
}

static const struct wl_pointer_listener pointer_listener = {
  .enter = pointer_enter,
  .leave = pointer_leave,
  .motion = pointer_motion,
  .button = pointer_button,
  .axis = pointer_axis,
  .frame = pointer_frame,
  .axis_source = pointer_axis_source,
  .axis_stop = pointer_axis_stop,
  .axis_discrete = pointer_axis_discrete,
};

static void destroy_pointer(WaylandState *st)
{
  if (!st->pointer)
    return;
  if (wl_pointer_get_version(st->pointer) >= WL_POINTER_RELEASE_SINCE_VERSION)
    wl_pointer_release(st->pointer);
  else
    wl_pointer_destroy(st->pointer);
  st->pointer = NULL;
  st->pointer_on_popup = false;
}

static void seat_capabilities(void *data, struct wl_seat *seat, uint32_t capabilities)
{
  WaylandState *st = data;
  bool has_pointer = (capabilities & WL_SEAT_CAPABILITY_POINTER) != 0;
  if (has_pointer && !st->pointer) {
    st->pointer = wl_seat_get_pointer(seat);
    wl_pointer_add_listener(st->pointer, &pointer_listener, st);
  } else if (!has_pointer && st->pointer) {
    destroy_pointer(st);
  }
}

static void seat_name(void *data, struct wl_seat *seat, const char *name)
{
  (void)data; (void)seat; (void)name;
}

static const struct wl_seat_listener seat_listener = {
  .capabilities = seat_capabilities,
  .name = seat_name,
};

static void release_grab(WaylandState *st)
{
  repeat_stop(st);
  if (st->grab) {
    zwp_input_method_keyboard_grab_v2_release(st->grab);
    st->grab = NULL;
  }
}

static void im_activate(void *data, struct zwp_input_method_v2 *im)
{
  WaylandState *st = data;
  (void)im;
  st->pending_activate = true;
  st->pending_deactivate = false;
}

static void im_deactivate(void *data, struct zwp_input_method_v2 *im)
{
  WaylandState *st = data;
  (void)im;
  st->pending_deactivate = true;
  st->pending_activate = false;
}

static void im_surrounding_text(void *data, struct zwp_input_method_v2 *im,
                                const char *text, uint32_t cursor, uint32_t anchor)
{
  (void)data;
  (void)im;
  (void)text;
  (void)cursor;
  (void)anchor;
}

static void im_text_change_cause(void *data, struct zwp_input_method_v2 *im, uint32_t cause)
{
  (void)data;
  (void)im;
  (void)cause;
}

static void im_content_type(void *data, struct zwp_input_method_v2 *im,
                            uint32_t hint, uint32_t purpose)
{
  WaylandState *st = data;
  (void)im;
  st->pending_hint = hint;
  st->pending_purpose = purpose;
}

static void im_done(void *data, struct zwp_input_method_v2 *im)
{
  WaylandState *st = data;
  st->serial++;
  st->content_hint = st->pending_hint;
  st->content_purpose = st->pending_purpose;

  if (is_sensitive_field(st)) {
    repeat_stop(st);
    st->pointer_on_popup = false;
    gcin_wayland_popup_hide(&st->popup);
    if (st->has_preedit && st->im) {
      zwp_input_method_v2_set_preedit_string(st->im, "", 0, 0);
      zwp_input_method_v2_commit(st->im, st->serial);
      st->has_preedit = false;
    }
  }

  if (st->pending_activate && !st->active) {
    st->active = true;
    if (st->debug)
      fprintf(stderr, "gcin-wayland: activate (hint=0x%x purpose=%u)\n",
              st->content_hint, st->content_purpose);
    if (ensure_gcin_connected(st)) {
      int ret = 0;
      gcin_im_client_focus_in(st->gcin);
      gcin_im_client_set_flags(st->gcin,
                               FLAG_GCIN_client_handle_use_preedit | FLAG_GCIN_client_handle_no_popup,
                               &ret);
    }
    if (!st->grab) {
      st->grab = zwp_input_method_v2_grab_keyboard(im);
      zwp_input_method_keyboard_grab_v2_add_listener(st->grab, &kb_listener, st);
    }
  } else if (st->pending_deactivate && st->active) {
    st->active = false;
    release_grab(st);
    st->pointer_on_popup = false;
    gcin_wayland_popup_hide(&st->popup);
    if (st->gcin) {
      char *rstr = NULL;
      gcin_im_client_focus_out2(st->gcin, &rstr);
      if (rstr && rstr[0]) {
        zwp_input_method_v2_commit_string(im, rstr);
        zwp_input_method_v2_commit(im, st->serial);
      }
      free(rstr);
    }
    st->has_preedit = false;
  }

  st->pending_activate = false;
  st->pending_deactivate = false;
}

static void im_unavailable(void *data, struct zwp_input_method_v2 *im)
{
  (void)data;
  (void)im;
  fprintf(stderr,
          "gcin-wayland: another input method is already active "
          "(stop conflicting clients such as fcitx5, ibus, or squeekboard)\n");
  running = 0;
}

static const struct zwp_input_method_v2_listener im_listener = {
  .activate = im_activate,
  .deactivate = im_deactivate,
  .surrounding_text = im_surrounding_text,
  .text_change_cause = im_text_change_cause,
  .content_type = im_content_type,
  .done = im_done,
  .unavailable = im_unavailable,
};

static void output_geometry(void *data, struct wl_output *output, int32_t x, int32_t y,
                            int32_t physical_width, int32_t physical_height, int32_t subpixel,
                            const char *make, const char *model, int32_t transform)
{
  (void)data; (void)output; (void)x; (void)y; (void)physical_width; (void)physical_height;
  (void)subpixel; (void)make; (void)model; (void)transform;
}

static void output_mode(void *data, struct wl_output *output, uint32_t flags,
                        int32_t width, int32_t height, int32_t refresh)
{
  (void)data; (void)output; (void)flags; (void)width; (void)height; (void)refresh;
}

static void output_done(void *data, struct wl_output *output)
{
  (void)data; (void)output;
}

static void output_scale(void *data, struct wl_output *output, int32_t factor)
{
  WaylandState *st = data;
  if (factor < 1)
    factor = 1;
  for (int i = 0; i < MAX_WL_OUTPUTS; i++) {
    if (st->outputs[i].output == output) {
      st->outputs[i].scale = factor;
      break;
    }
  }
  if (st->active_output == output || !st->active_output) {
    st->output_scale = factor;
    gcin_wayland_popup_set_scale(&st->popup, factor);
  }
}

static void surface_enter(void *data, struct wl_surface *surface, struct wl_output *output)
{
  WaylandState *st = data;
  (void)surface;
  st->active_output = output;
  for (int i = 0; i < MAX_WL_OUTPUTS; i++) {
    if (st->outputs[i].output == output && st->outputs[i].scale >= 1) {
      st->output_scale = st->outputs[i].scale;
      gcin_wayland_popup_set_scale(&st->popup, st->outputs[i].scale);
      break;
    }
  }
}

static void surface_leave(void *data, struct wl_surface *surface, struct wl_output *output)
{
  WaylandState *st = data;
  (void)surface;
  if (st->active_output == output)
    st->active_output = NULL;
}

static const struct wl_surface_listener surface_listener = {
  .enter = surface_enter,
  .leave = surface_leave,
};

static const struct wl_output_listener output_listener = {
  .geometry = output_geometry,
  .mode = output_mode,
  .done = output_done,
  .scale = output_scale,
};

static void registry_global(void *data, struct wl_registry *registry,
                            uint32_t name, const char *interface, uint32_t version)
{
  WaylandState *st = data;

  if (!strcmp(interface, wl_compositor_interface.name) && !st->compositor) {
    uint32_t bind_ver = version < 4 ? version : 4;
    st->compositor = wl_registry_bind(registry, name, &wl_compositor_interface, bind_ver);
  } else if (!strcmp(interface, wl_shm_interface.name) && !st->shm) {
    st->shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
  } else if (!strcmp(interface, wl_seat_interface.name) && !st->seat) {
    uint32_t bind_ver = version < 5 ? version : 5;
    st->seat = wl_registry_bind(registry, name, &wl_seat_interface, bind_ver);
    wl_seat_add_listener(st->seat, &seat_listener, st);
  } else if (!strcmp(interface, wl_output_interface.name)) {
    for (int i = 0; i < MAX_WL_OUTPUTS; i++) {
      if (!st->outputs[i].output) {
        uint32_t bind_ver = version < 2 ? version : 2;
        st->outputs[i].name = name;
        st->outputs[i].scale = 1;
        st->outputs[i].output = wl_registry_bind(registry, name, &wl_output_interface, bind_ver);
        wl_output_add_listener(st->outputs[i].output, &output_listener, st);
        break;
      }
    }
  } else if (!strcmp(interface, zwp_input_method_manager_v2_interface.name) && !st->im_manager) {
    uint32_t bind_ver = version < 1 ? version : 1;
    st->im_manager = wl_registry_bind(registry, name, &zwp_input_method_manager_v2_interface, bind_ver);
  } else if (!strcmp(interface, zwp_virtual_keyboard_manager_v1_interface.name) && !st->vkb_manager) {
    uint32_t bind_ver = version < 1 ? version : 1;
    st->vkb_manager = wl_registry_bind(registry, name, &zwp_virtual_keyboard_manager_v1_interface, bind_ver);
  } else if (!strcmp(interface, wp_fractional_scale_manager_v1_interface.name) &&
             !st->fractional_scale_manager) {
    st->fractional_scale_manager =
        wl_registry_bind(registry, name, &wp_fractional_scale_manager_v1_interface, 1);
  } else if (!strcmp(interface, wp_viewporter_interface.name) && !st->viewporter) {
    st->viewporter = wl_registry_bind(registry, name, &wp_viewporter_interface, 1);
  }
}

static void registry_global_remove(void *data, struct wl_registry *registry, uint32_t name)
{
  WaylandState *st = data;
  (void)registry;
  for (int i = 0; i < MAX_WL_OUTPUTS; i++) {
    if (st->outputs[i].output && st->outputs[i].name == name) {
      if (st->active_output == st->outputs[i].output)
        st->active_output = NULL;
      wl_output_destroy(st->outputs[i].output);
      st->outputs[i].output = NULL;
      st->outputs[i].name = 0;
      st->outputs[i].scale = 1;
      break;
    }
  }
}

static const struct wl_registry_listener registry_listener = {
  .global = registry_global,
  .global_remove = registry_global_remove,
};

static void cleanup(WaylandState *st)
{
  release_grab(st);
  if (st->repeat_fd >= 0) {
    close(st->repeat_fd);
    st->repeat_fd = -1;
  }
  gcin_wayland_popup_destroy(&st->popup);
  if (st->fractional_scale_manager)
    wp_fractional_scale_manager_v1_destroy(st->fractional_scale_manager);
  if (st->viewporter)
    wp_viewporter_destroy(st->viewporter);
  if (st->vkb)
    zwp_virtual_keyboard_v1_destroy(st->vkb);
  if (st->vkb_manager)
    zwp_virtual_keyboard_manager_v1_destroy(st->vkb_manager);
  if (st->im)
    zwp_input_method_v2_destroy(st->im);
  if (st->im_manager)
    zwp_input_method_manager_v2_destroy(st->im_manager);
  for (int i = 0; i < MAX_WL_OUTPUTS; i++) {
    if (st->outputs[i].output) {
      wl_output_destroy(st->outputs[i].output);
      st->outputs[i].output = NULL;
    }
  }
  destroy_pointer(st);
  if (st->seat) {
    if (wl_seat_get_version(st->seat) >= WL_SEAT_RELEASE_SINCE_VERSION)
      wl_seat_release(st->seat);
    else
      wl_seat_destroy(st->seat);
  }
  if (st->shm)
    wl_shm_destroy(st->shm);
  if (st->compositor)
    wl_compositor_destroy(st->compositor);
  if (st->registry)
    wl_registry_destroy(st->registry);
  if (st->display)
    wl_display_disconnect(st->display);

  xkb_state_unref(st->xkb_state);
  xkb_keymap_unref(st->xkb_keymap);
  xkb_context_unref(st->xkb_ctx);

  gcin_im_client_close(st->gcin);
}

int main(int argc, char **argv)
{
  WaylandState st;
  memset(&st, 0, sizeof(st));
  const char *wl_socket = NULL;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
      printf("Usage: %s [-h|--help] [-v|--version] [-d|--debug] [-s|--socket <name>]\n", argv[0]);
      return 0;
    } else if (!strcmp(argv[i], "-v") || !strcmp(argv[i], "--version")) {
      printf("gcin-wayland %s\n", GCIN_VERSION);
      return 0;
    } else if (!strcmp(argv[i], "-d") || !strcmp(argv[i], "--debug")) {
      st.debug = true;
    } else if (!strcmp(argv[i], "-s") || !strcmp(argv[i], "--socket")) {
      if (i + 1 >= argc || !argv[i + 1][0]) {
        fprintf(stderr, "gcin-wayland: missing argument for %s\n", argv[i]);
        fprintf(stderr, "Usage: %s [-h|--help] [-v|--version] [-d|--debug] [-s|--socket <name>]\n", argv[0]);
        return 2;
      }
      wl_socket = argv[++i];
    } else {
      fprintf(stderr, "gcin-wayland: unknown option: %s\n", argv[i]);
      fprintf(stderr, "Usage: %s [-h|--help] [-v|--version] [-d|--debug] [-s|--socket <name>]\n", argv[0]);
      return 2;
    }
  }
#if defined(__linux__)
  st.repeat_fd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
#elif defined(__FreeBSD__)
  st.repeat_fd = kqueue();
#else
  st.repeat_fd = -1;
#endif

  signal(SIGINT, on_signal);
  signal(SIGTERM, on_signal);

  st.xkb_ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
  if (!st.xkb_ctx) {
    fprintf(stderr, "gcin-wayland: failed to create xkb context\n");
    return 1;
  }

  st.display = wl_display_connect(wl_socket);
  if (!st.display) {
    if (wl_socket)
      fprintf(stderr, "gcin-wayland: cannot connect to Wayland display '%s'\n", wl_socket);
    else
      fprintf(stderr, "gcin-wayland: cannot connect to Wayland display\n");
    cleanup(&st);
    return 1;
  }

  st.registry = wl_display_get_registry(st.display);
  wl_registry_add_listener(st.registry, &registry_listener, &st);
  wl_display_roundtrip(st.display);

  if (!st.seat || !st.im_manager || !st.vkb_manager) {
    fprintf(stderr,
            "gcin-wayland: compositor is missing required protocols "
            "(wl_seat=%d input_method_v2=%d virtual_keyboard_v1=%d)\n",
            st.seat != NULL, st.im_manager != NULL, st.vkb_manager != NULL);
    cleanup(&st);
    return 1;
  }

  st.gcin = gcin_im_client_open(NULL);
  if (!st.gcin) {
    fprintf(stderr, "gcin-wayland: failed to connect to gcin daemon\n");
    cleanup(&st);
    return 1;
  }

  st.im = zwp_input_method_manager_v2_get_input_method(st.im_manager, st.seat);
  zwp_input_method_v2_add_listener(st.im, &im_listener, &st);
  gcin_wayland_popup_init(&st.popup, st.compositor, st.shm, st.im);
  gcin_wayland_popup_set_fractional_scale(&st.popup, st.fractional_scale_manager, st.viewporter);
  gcin_wayland_popup_set_surface_listener(&st.popup, &surface_listener, &st);
  if (st.output_scale >= 1)
    gcin_wayland_popup_set_scale(&st.popup, st.output_scale);
  wl_display_roundtrip(st.display);

  if (st.debug) {
    fprintf(stderr,
            "gcin-wayland: capabilities wl_seat=%d wl_pointer=%d "
            "input_method_v2=%d virtual_keyboard_v1=%d "
            "fractional_scale_v1=%d viewporter=%d output_scale=%d\n",
            st.seat != NULL, st.pointer != NULL,
            st.im_manager != NULL, st.vkb_manager != NULL,
            st.fractional_scale_manager != NULL, st.viewporter != NULL,
            st.output_scale >= 1 ? st.output_scale : 1);
  }

  int wl_fd = wl_display_get_fd(st.display);
  while (running) {
    while (wl_display_prepare_read(st.display) != 0)
      wl_display_dispatch_pending(st.display);

    short wl_events = POLLIN;
    if (wl_display_flush(st.display) < 0) {
      if (errno == EAGAIN) {
        wl_events |= POLLOUT;
      } else {
        wl_display_cancel_read(st.display);
        break;
      }
    }

    struct pollfd pfds[2] = {
      { .fd = wl_fd, .events = wl_events },
      { .fd = st.repeat_fd, .events = POLLIN },
    };
    nfds_t nfds = st.repeat_fd >= 0 ? 2 : 1;
    int r = poll(pfds, nfds, -1);
    if (r < 0) {
      wl_display_cancel_read(st.display);
      if (errno == EINTR)
        continue;
      break;
    }

    if (pfds[0].revents & POLLIN) {
      if (wl_display_read_events(st.display) < 0)
        break;
      if (wl_display_dispatch_pending(st.display) < 0)
        break;
    } else {
      wl_display_cancel_read(st.display);
      if (pfds[0].revents & (POLLERR | POLLHUP))
        break;
    }

    if (nfds == 2 && (pfds[1].revents & POLLIN)) {
#if defined(__linux__)
      uint64_t expirations = 0;
      if (read(st.repeat_fd, &expirations, sizeof(expirations)) == (ssize_t)sizeof(expirations) &&
          st.repeating && st.active && !is_sensitive_field(&st)) {
        for (uint64_t i = 0; i < expirations; i++) {
          if (!dispatch_key(&st, st.repeat_time, st.repeat_key, WL_KEYBOARD_KEY_STATE_PRESSED)) {
            repeat_stop(&st);
            break;
          }
        }
      }
#elif defined(__FreeBSD__)
      struct kevent ev;
      struct timespec zero = { 0, 0 };
      int nev = kevent(st.repeat_fd, NULL, 0, &ev, 1, &zero);
      if (nev > 0 && st.repeating && st.active && !is_sensitive_field(&st)) {
        if (!dispatch_key(&st, st.repeat_time, st.repeat_key, WL_KEYBOARD_KEY_STATE_PRESSED)) {
          repeat_stop(&st);
        } else {
          int64_t interval_ms = st.repeat_rate > 0 ? 1000 / st.repeat_rate : 1;
          if (interval_ms < 1)
            interval_ms = 1;
          EV_SET(&ev, 1, EVFILT_TIMER, EV_ADD | EV_ONESHOT, NOTE_MSECONDS, interval_ms, NULL);
          kevent(st.repeat_fd, &ev, 1, NULL, 0, NULL);
        }
      }
#endif
    }
  }

  cleanup(&st);
  return 0;
}
