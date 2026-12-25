#ifndef GCIN_WAYLAND_POPUP_H
#define GCIN_WAYLAND_POPUP_H

#include <time.h>
#include <wayland-client.h>

struct wp_fractional_scale_manager_v1;
struct wp_fractional_scale_v1;
struct wp_viewporter;
struct wp_viewport;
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
  struct wp_fractional_scale_manager_v1 *fractional_scale_manager;
  struct wp_fractional_scale_v1 *fractional_scale;
  struct wp_viewporter *viewporter;
  struct wp_viewport *viewport;
  const struct wl_surface_listener *surface_listener;
  void *surface_listener_data;
  int scale;
  int scale_120;
  char font_name[128];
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
void gcin_wayland_popup_set_fractional_scale(GcinWaylandPopup *p,
                                             struct wp_fractional_scale_manager_v1 *fs_mgr,
                                             struct wp_viewporter *viewporter);
void gcin_wayland_popup_set_surface_listener(GcinWaylandPopup *p,
                                             const struct wl_surface_listener *listener,
                                             void *data);
void gcin_wayland_popup_update(GcinWaylandPopup *p, const char *candidates,
                               int count, int highlight, int flags);
char gcin_wayland_popup_hit_test(const GcinWaylandPopup *p, int x, int y);
void gcin_wayland_popup_hide(GcinWaylandPopup *p);
void gcin_wayland_popup_destroy(GcinWaylandPopup *p);

#endif
