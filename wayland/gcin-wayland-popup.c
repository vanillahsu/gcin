/* Native Wayland candidate popup surface for gcin-wayland.
 *
 * Draws the active candidate page (from GCIN_req_get_candidates) into a
 * wl_shm ARGB32 buffer using Pango/Cairo and attaches it to a
 * zwp_input_popup_surface_v2 so the compositor places it near the cursor.
 */

#define _POSIX_C_SOURCE 200809L

#include "gcin-wayland-popup.h"

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cairo.h>
#include <pango/pangocairo.h>

#include "input-method-unstable-v2-client-protocol.h"

#define POPUP_PAD_X 10
#define POPUP_PAD_Y 6
#define POPUP_GAP_X 12

#ifndef GCIN_CAND_FLAG_ARROW_UP
#define GCIN_CAND_FLAG_ARROW_UP 1
#define GCIN_CAND_FLAG_ARROW_DOWN 2
#endif

static int create_shm_file(size_t size)
{
  char tmpl[] = "/tmp/gcin-wl-XXXXXX";
  int fd = mkstemp(tmpl);
  if (fd < 0)
    return -1;
  unlink(tmpl);
  int r;
  do {
    r = ftruncate(fd, (off_t)size);
  } while (r < 0 && errno == EINTR);
  if (r < 0) {
    close(fd);
    return -1;
  }
  return fd;
}

static void buffer_release(void *data, struct wl_buffer *buffer)
{
  (void)data;
  wl_buffer_destroy(buffer);
}

static const struct wl_buffer_listener buffer_listener = {
  .release = buffer_release,
};

static void popup_text_input_rectangle(void *data, struct zwp_input_popup_surface_v2 *popup,
                                       int32_t x, int32_t y, int32_t width, int32_t height)
{
  (void)data;
  (void)popup;
  (void)x;
  (void)y;
  (void)width;
  (void)height;
}

static const struct zwp_input_popup_surface_v2_listener popup_listener = {
  .text_input_rectangle = popup_text_input_rectangle,
};

void gcin_wayland_popup_init(GcinWaylandPopup *p, struct wl_compositor *compositor,
                             struct wl_shm *shm, struct zwp_input_method_v2 *im)
{
  memset(p, 0, sizeof(*p));
  p->compositor = compositor;
  p->shm = shm;
  p->im = im;
}

void gcin_wayland_popup_hide(GcinWaylandPopup *p)
{
  if (p->popup) {
    zwp_input_popup_surface_v2_destroy(p->popup);
    p->popup = NULL;
  }
  if (p->surface) {
    wl_surface_destroy(p->surface);
    p->surface = NULL;
  }
}

void gcin_wayland_popup_destroy(GcinWaylandPopup *p)
{
  gcin_wayland_popup_hide(p);
}

static char *format_item(const char *line, char *key_out)
{
  const char *tab = strchr(line, '\t');
  if (!tab) {
    *key_out = ' ';
    return strdup(line);
  }
  *key_out = line[0];
  return strdup(tab + 1);
}

void gcin_wayland_popup_update(GcinWaylandPopup *p, const char *candidates,
                               int count, int highlight, int flags)
{
  if (!p->compositor || !p->shm || !p->im || !candidates || count <= 0) {
    gcin_wayland_popup_hide(p);
    return;
  }

  /* Split "<key>\t<text>\n" lines into display items. */
  char *copy = strdup(candidates);
  if (!copy)
    return;

  char **items = calloc((size_t)count, sizeof(char *));
  char *keys = calloc((size_t)count, sizeof(char));
  if (!items || !keys) {
    free(copy);
    free(items);
    free(keys);
    return;
  }

  int n = 0;
  char *line = copy;
  while (*line && n < count) {
    char *nl = strchr(line, '\n');
    if (nl)
      *nl = '\0';
    if (*line)
      items[n] = format_item(line, &keys[n]), n++;
    if (!nl)
      break;
    line = nl + 1;
  }
  free(copy);

  if (n == 0) {
    free(items);
    free(keys);
    gcin_wayland_popup_hide(p);
    return;
  }

  /* Measure layout using a tiny scratch surface. */
  cairo_surface_t *scratch = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
  cairo_t *scr = cairo_create(scratch);
  PangoLayout *layout = pango_cairo_create_layout(scr);
  PangoFontDescription *desc = pango_font_description_from_string("Sans 13");
  pango_layout_set_font_description(layout, desc);

  int *item_w = calloc((size_t)n, sizeof(int));
  int *item_h = calloc((size_t)n, sizeof(int));
  if (!item_w || !item_h)
    goto out_layout;
  int total_w = POPUP_PAD_X * 2;
  int max_h = 0;
  for (int i = 0; i < n; i++) {
    char *buf = g_strdup_printf("%c %s", keys[i], items[i] ? items[i] : "");
    pango_layout_set_text(layout, buf, -1);
    g_free(buf);
    pango_layout_get_pixel_size(layout, &item_w[i], &item_h[i]);
    total_w += item_w[i] + (i > 0 ? POPUP_GAP_X : 0);
    if (item_h[i] > max_h)
      max_h = item_h[i];
  }

  int arrow_w = 0, arrow_h = 0;
  const char *arrows = (flags & GCIN_CAND_FLAG_ARROW_UP) && (flags & GCIN_CAND_FLAG_ARROW_DOWN)
                           ? "▲▼"
                           : (flags & GCIN_CAND_FLAG_ARROW_UP)
                                 ? "▲"
                                 : (flags & GCIN_CAND_FLAG_ARROW_DOWN) ? "▼" : NULL;
  if (arrows) {
    pango_layout_set_text(layout, arrows, -1);
    pango_layout_get_pixel_size(layout, &arrow_w, &arrow_h);
    total_w += POPUP_GAP_X + arrow_w;
    if (arrow_h > max_h)
      max_h = arrow_h;
  }

  int total_h = max_h + POPUP_PAD_Y * 2;
  int stride = cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32, total_w);
  if (total_w <= 0 || total_h <= 0 || stride <= 0 ||
      (size_t)total_h > (size_t)INT32_MAX / (size_t)stride)
    goto out_layout;
  size_t shm_size = (size_t)stride * (size_t)total_h;

  int fd = create_shm_file(shm_size);
  if (fd < 0) {
    goto out_layout;
  }

  void *data = mmap(NULL, shm_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  if (data == MAP_FAILED) {
    close(fd);
    goto out_layout;
  }

  cairo_surface_t *surf = cairo_image_surface_create_for_data(
      (unsigned char *)data, CAIRO_FORMAT_ARGB32, total_w, total_h, stride);
  cairo_t *cr = cairo_create(surf);

  /* Background + border */
  cairo_set_source_rgb(cr, 0.98, 0.98, 0.98);
  cairo_paint(cr);
  cairo_set_source_rgb(cr, 0.6, 0.6, 0.6);
  cairo_set_line_width(cr, 1.0);
  cairo_rectangle(cr, 0.5, 0.5, total_w - 1.0, total_h - 1.0);
  cairo_stroke(cr);

  /* Draw each candidate */
  int x = POPUP_PAD_X;
  for (int i = 0; i < n; i++) {
    char *buf = g_strdup_printf("%c %s", keys[i], items[i] ? items[i] : "");
    pango_layout_set_text(layout, buf, -1);
    g_free(buf);

    if (i == highlight) {
      cairo_set_source_rgb(cr, 0.15, 0.15, 0.15);
      cairo_rectangle(cr, x - 4, POPUP_PAD_Y - 2, item_w[i] + 8, max_h + 4);
      cairo_fill(cr);
      cairo_set_source_rgb(cr, 1.0, 0.92, 0.25);
    } else {
      cairo_set_source_rgb(cr, 0.1, 0.1, 0.1);
    }

    cairo_move_to(cr, x, POPUP_PAD_Y + (max_h - item_h[i]) / 2.0);
    pango_cairo_show_layout(cr, layout);
    x += item_w[i] + POPUP_GAP_X;
  }

  if (arrows) {
    pango_layout_set_text(layout, arrows, -1);
    cairo_set_source_rgb(cr, 0.35, 0.35, 0.35);
    cairo_move_to(cr, x, POPUP_PAD_Y + (max_h - arrow_h) / 2.0);
    pango_cairo_show_layout(cr, layout);
  }

  cairo_surface_flush(surf);
  cairo_destroy(cr);
  cairo_surface_destroy(surf);

  if (!p->surface) {
    p->surface = wl_compositor_create_surface(p->compositor);
    p->popup = zwp_input_method_v2_get_input_popup_surface(p->im, p->surface);
    zwp_input_popup_surface_v2_add_listener(p->popup, &popup_listener, p);
  }

  struct wl_shm_pool *pool = wl_shm_create_pool(p->shm, fd, (int32_t)shm_size);
  struct wl_buffer *buffer = wl_shm_pool_create_buffer(
      pool, 0, total_w, total_h, stride, WL_SHM_FORMAT_ARGB8888);
  wl_buffer_add_listener(buffer, &buffer_listener, NULL);
  wl_shm_pool_destroy(pool);

  munmap(data, shm_size);
  close(fd);

  wl_surface_attach(p->surface, buffer, 0, 0);
  wl_surface_damage_buffer(p->surface, 0, 0, total_w, total_h);
  wl_surface_commit(p->surface);

out_layout:
  pango_font_description_free(desc);
  g_object_unref(layout);
  cairo_destroy(scr);
  cairo_surface_destroy(scratch);
  free(item_w);
  free(item_h);
  for (int i = 0; i < n; i++)
    free(items[i]);
  free(items);
  free(keys);
}
