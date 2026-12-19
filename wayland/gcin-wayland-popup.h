#ifndef GCIN_WAYLAND_POPUP_H
#define GCIN_WAYLAND_POPUP_H

#include <wayland-client.h>

struct zwp_input_method_v2;
struct zwp_input_popup_surface_v2;

typedef struct {
  struct wl_compositor *compositor;
  struct wl_shm *shm;
  struct zwp_input_method_v2 *im;
  struct wl_surface *surface;
  struct zwp_input_popup_surface_v2 *popup;
} GcinWaylandPopup;

void gcin_wayland_popup_init(GcinWaylandPopup *p, struct wl_compositor *compositor,
                             struct wl_shm *shm, struct zwp_input_method_v2 *im);
void gcin_wayland_popup_update(GcinWaylandPopup *p, const char *candidates,
                               int count, int highlight, int flags);
void gcin_wayland_popup_hide(GcinWaylandPopup *p);
void gcin_wayland_popup_destroy(GcinWaylandPopup *p);

#endif
