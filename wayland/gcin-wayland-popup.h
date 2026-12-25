#ifndef GCIN_WAYLAND_POPUP_H
#define GCIN_WAYLAND_POPUP_H

#include <time.h>
#include <wayland-client.h>

struct zwp_input_method_v2;
struct zwp_input_popup_surface_v2;

typedef struct {
  int x;
  int y;
  int w;
  int h;
  char key;
} GcinWaylandHitbox;

typedef struct {
  struct wl_compositor *compositor;
  struct wl_shm *shm;
  struct zwp_input_method_v2 *im;
  struct wl_surface *surface;
  struct zwp_input_popup_surface_v2 *popup;
  const struct wl_surface_listener *surface_listener;
  void *surface_listener_data;
  int scale;
  int font_size;
  int use_custom_colors;
  int vertical;
  time_t config_mtime;
  double bg[3];
  double fg[3];
  double sel_key[3];
  GcinWaylandHitbox *hitboxes;
  int hitbox_count;
} GcinWaylandPopup;

void gcin_wayland_popup_init(GcinWaylandPopup *p, struct wl_compositor *compositor,
                             struct wl_shm *shm, struct zwp_input_method_v2 *im);
void gcin_wayland_popup_set_scale(GcinWaylandPopup *p, int scale);
void gcin_wayland_popup_set_surface_listener(GcinWaylandPopup *p,
                                             const struct wl_surface_listener *listener,
                                             void *data);
void gcin_wayland_popup_update(GcinWaylandPopup *p, const char *candidates,
                               int count, int highlight, int flags);
char gcin_wayland_popup_hit_test(const GcinWaylandPopup *p, int x, int y);
void gcin_wayland_popup_hide(GcinWaylandPopup *p);
void gcin_wayland_popup_destroy(GcinWaylandPopup *p);

#endif
