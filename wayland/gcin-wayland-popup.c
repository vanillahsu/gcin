/* Native Wayland candidate popup surface for gcin-wayland.
 *
 * Draws the active candidate page (from GCIN_req_get_candidates) into a
 * wl_shm ARGB32 buffer using Pango/Cairo and attaches it to a
 * zwp_input_popup_surface_v2 so the compositor places it near the cursor.
 */

#define _GNU_SOURCE
#define _POSIX_C_SOURCE 200809L

#include "gcin-wayland-popup.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cairo.h>
#include <pango/pangocairo.h>

#include "fractional-scale-v1-client-protocol.h"
#include "input-method-unstable-v2-client-protocol.h"
#include "viewporter-client-protocol.h"

#define POPUP_PAD_X 10
#define POPUP_PAD_Y 6
#define POPUP_GAP_X 12

#ifndef GCIN_CAND_FLAG_ARROW_UP
#define GCIN_CAND_FLAG_ARROW_UP 1
#define GCIN_CAND_FLAG_ARROW_DOWN 2
#endif

static int create_shm_file(size_t size)
{
  int fd = -1;
#ifdef __linux__
  fd = memfd_create("gcin-wl-popup", MFD_CLOEXEC);
#endif
  if (fd < 0) {
    char tmpl[] = "/tmp/gcin-wl-XXXXXX";
    fd = mkstemp(tmpl);
    if (fd < 0)
      return -1;
    unlink(tmpl);
  }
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

static void fractional_scale_preferred_scale(void *data,
                                             struct wp_fractional_scale_v1 *fs,
                                             uint32_t scale)
{
  GcinWaylandPopup *p = data;
  (void)fs;
  if (scale > 0 && scale <= 12000)
    p->scale_120 = (int)scale;
}

static const struct wp_fractional_scale_v1_listener fractional_scale_listener = {
  .preferred_scale = fractional_scale_preferred_scale,
};

static bool use_fractional_scale(const GcinWaylandPopup *p)
{
  return p->fractional_scale_manager != NULL && p->viewporter != NULL;
}

static int read_conf_str(const char *name, char *buf, size_t len)
{
  const char *home = getenv("HOME");
  if (!home || !home[0])
    return 0;
  char *path = g_build_filename(home, ".gcin", "config", name, NULL);
  FILE *fp = fopen(path, "r");
  g_free(path);
  if (!fp)
    return 0;
  if (!fgets(buf, (int)len, fp)) {
    fclose(fp);
    return 0;
  }
  fclose(fp);
  size_t n = strlen(buf);
  while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r' || buf[n - 1] == ' ' || buf[n - 1] == '\t'))
    buf[--n] = '\0';
  return n > 0;
}

static int parse_hex_color(const char *s, double out[3])
{
  unsigned int r, g, b;
  if (!s || s[0] != '#')
    return 0;
  size_t n = strlen(s + 1);
  if (n == 6 && sscanf(s + 1, "%2x%2x%2x", &r, &g, &b) == 3) {
    out[0] = r / 255.0;
    out[1] = g / 255.0;
    out[2] = b / 255.0;
    return 1;
  }
  if (n == 3 && sscanf(s + 1, "%1x%1x%1x", &r, &g, &b) == 3) {
    out[0] = (r * 17) / 255.0;
    out[1] = (g * 17) / 255.0;
    out[2] = (b * 17) / 255.0;
    return 1;
  }
  return 0;
}

static time_t latest_style_mtime(void)
{
  static const char *const keys[] = {
    "gcin-font-name",
    "gcin-font-size-tsin-presel",
    "gcin-font-size",
    "gcin-win-color-use",
    "gcin-win-color-bg",
    "gcin-win-color-fg",
    "gcin-sel-key-color",
    "gtab-vertical-select",
  };
  const char *home = getenv("HOME");
  if (!home || !home[0])
    return 0;
  time_t latest = 0;
  for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
    char *path = g_build_filename(home, ".gcin", "config", keys[i], NULL);
    struct stat st;
    if (stat(path, &st) == 0 && st.st_mtime > latest)
      latest = st.st_mtime;
    g_free(path);
  }
  return latest;
}

static void load_popup_style(GcinWaylandPopup *p)
{
  char buf[64];
  snprintf(p->font_name, sizeof(p->font_name), "%s", "Sans");
  p->font_size = 13;
  p->use_custom_colors = 0;
  p->vertical = 0;
  p->bg[0] = 0.98; p->bg[1] = 0.98; p->bg[2] = 0.98;
  p->fg[0] = 0.10; p->fg[1] = 0.10; p->fg[2] = 0.10;
  p->sel_key[0] = 1.00; p->sel_key[1] = 0.92; p->sel_key[2] = 0.25;

  if (!read_conf_str("gcin-font-name", p->font_name, sizeof(p->font_name)))
    snprintf(p->font_name, sizeof(p->font_name), "%s", "Sans");
  if (read_conf_str("gcin-font-size-tsin-presel", buf, sizeof(buf)) ||
      read_conf_str("gcin-font-size", buf, sizeof(buf))) {
    int sz = atoi(buf);
    if (sz >= 8 && sz <= 72)
      p->font_size = sz;
  }
  if (read_conf_str("gcin-win-color-use", buf, sizeof(buf)) && atoi(buf) != 0) {
    p->use_custom_colors = 1;
    if (read_conf_str("gcin-win-color-bg", buf, sizeof(buf)))
      parse_hex_color(buf, p->bg);
    if (read_conf_str("gcin-win-color-fg", buf, sizeof(buf)))
      parse_hex_color(buf, p->fg);
  }
  if (read_conf_str("gcin-sel-key-color", buf, sizeof(buf)))
    parse_hex_color(buf, p->sel_key);
  if (read_conf_str("gtab-vertical-select", buf, sizeof(buf)))
    p->vertical = atoi(buf) != 0;
  p->config_mtime = latest_style_mtime();
}

void gcin_wayland_popup_init(GcinWaylandPopup *p, struct wl_compositor *compositor,
                             struct wl_shm *shm, struct zwp_input_method_v2 *im)
{
  memset(p, 0, sizeof(*p));
  p->compositor = compositor;
  p->shm = shm;
  p->im = im;
  p->scale = 1;
  p->scale_120 = 120;
  p->hover_index = -1;
  load_popup_style(p);
}

void gcin_wayland_popup_set_scale(GcinWaylandPopup *p, int scale)
{
  if (scale < 1)
    scale = 1;
  p->scale = scale;
}

void gcin_wayland_popup_set_fractional_scale(GcinWaylandPopup *p,
                                             struct wp_fractional_scale_manager_v1 *fs_mgr,
                                             struct wp_viewporter *viewporter)
{
  p->fractional_scale_manager = fs_mgr;
  p->viewporter = viewporter;
}

void gcin_wayland_popup_set_surface_listener(GcinWaylandPopup *p,
                                             const struct wl_surface_listener *listener,
                                             void *data)
{
  p->surface_listener = listener;
  p->surface_listener_data = data;
}

void gcin_wayland_popup_hide(GcinWaylandPopup *p)
{
  free(p->hitboxes);
  p->hitboxes = NULL;
  p->hitbox_count = 0;
  p->hover_index = -1;
  free(p->last_candidates);
  p->last_candidates = NULL;
  p->last_count = 0;
  p->last_highlight = -1;
  p->last_flags = 0;
  if (p->fractional_scale) {
    wp_fractional_scale_v1_destroy(p->fractional_scale);
    p->fractional_scale = NULL;
  }
  if (p->viewport) {
    wp_viewport_destroy(p->viewport);
    p->viewport = NULL;
  }
  if (p->popup) {
    zwp_input_popup_surface_v2_destroy(p->popup);
    p->popup = NULL;
  }
  if (p->surface) {
    wl_surface_destroy(p->surface);
    p->surface = NULL;
  }
  p->scale_120 = 120;
}

static int hit_test_index(const GcinWaylandPopup *p, int x, int y)
{
  if (!p || !p->hitboxes)
    return -1;
  for (int i = 0; i < p->hitbox_count; i++) {
    const GcinWaylandHitbox *hb = &p->hitboxes[i];
    if (hb->action != GCIN_WAYLAND_HIT_NONE && hb->action != ' ' &&
        x >= hb->x && x < hb->x + hb->w &&
        y >= hb->y && y < hb->y + hb->h)
      return i;
  }
  return -1;
}

int gcin_wayland_popup_hit_test(const GcinWaylandPopup *p, int x, int y)
{
  int idx = hit_test_index(p, x, y);
  return idx >= 0 ? p->hitboxes[idx].action : GCIN_WAYLAND_HIT_NONE;
}

static void render_popup(GcinWaylandPopup *p, const char *candidates,
                         int count, int highlight, int flags);

void gcin_wayland_popup_set_hover(GcinWaylandPopup *p, int x, int y)
{
  if (!p || !p->surface || !p->last_candidates || p->last_count <= 0)
    return;
  int idx = hit_test_index(p, x, y);
  if (idx == p->hover_index)
    return;
  p->hover_index = idx;
  render_popup(p, p->last_candidates, p->last_count, p->last_highlight, p->last_flags);
}

void gcin_wayland_popup_clear_hover(GcinWaylandPopup *p)
{
  if (!p || p->hover_index < 0)
    return;
  p->hover_index = -1;
  if (p->surface && p->last_candidates && p->last_count > 0)
    render_popup(p, p->last_candidates, p->last_count, p->last_highlight, p->last_flags);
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

  /* Cache latest state for hover redraws. */
  if (p->last_candidates != candidates) {
    char *dup = strdup(candidates);
    if (dup) {
      free(p->last_candidates);
      p->last_candidates = dup;
    }
  }
  p->last_count = count;
  p->last_highlight = highlight;
  p->last_flags = flags;
  p->hover_index = -1;

  render_popup(p, candidates, count, highlight, flags);
}

static void render_popup(GcinWaylandPopup *p, const char *candidates,
                         int count, int highlight, int flags)
{
  if (!p->compositor || !p->shm || !p->im || !candidates || count <= 0) {
    gcin_wayland_popup_hide(p);
    return;
  }

  /* Hot-reload style if any ~/.gcin/config file changed. */
  if (latest_style_mtime() != p->config_mtime)
    load_popup_style(p);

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
  char *font_str = g_strdup_printf("%s %d", p->font_name[0] ? p->font_name : "Sans",
                                   p->font_size > 0 ? p->font_size : 13);
  PangoFontDescription *desc = pango_font_description_from_string(font_str);
  g_free(font_str);
  pango_layout_set_font_description(layout, desc);

  int *item_w = calloc((size_t)n, sizeof(int));
  int *item_h = calloc((size_t)n, sizeof(int));
  GcinWaylandHitbox *new_hitboxes = calloc((size_t)n + 2, sizeof(GcinWaylandHitbox));
  int hb_count = n;
  if (!item_w || !item_h || !new_hitboxes)
    goto out_layout;
  int total_w = 0;
  int total_h = 0;
  int max_w = 0;
  int max_h = 0;
  int gap_y = 4;
  for (int i = 0; i < n; i++) {
    char *buf = g_strdup_printf("%c %s", keys[i], items[i] ? items[i] : "");
    pango_layout_set_text(layout, buf, -1);
    g_free(buf);
    pango_layout_get_pixel_size(layout, &item_w[i], &item_h[i]);
    if (p->vertical) {
      if (item_w[i] > max_w)
        max_w = item_w[i];
      total_h += item_h[i] + (i > 0 ? gap_y : 0);
    } else {
      total_w += item_w[i] + (i > 0 ? POPUP_GAP_X : 0);
      if (item_h[i] > max_h)
        max_h = item_h[i];
    }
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
    if (p->vertical) {
      if (arrow_w > max_w)
        max_w = arrow_w;
      total_h += gap_y + arrow_h;
    } else {
      total_w += POPUP_GAP_X + arrow_w;
      if (arrow_h > max_h)
        max_h = arrow_h;
    }
  }

  if (p->vertical) {
    total_w = max_w + POPUP_PAD_X * 2;
    total_h += POPUP_PAD_Y * 2;
  } else {
    total_w += POPUP_PAD_X * 2;
    total_h = max_h + POPUP_PAD_Y * 2;
  }
  if (total_w <= 0 || total_h <= 0)
    goto out_layout;
  bool frac = use_fractional_scale(p);
  int scale = p->scale > 0 ? p->scale : 1;
  int buf_w, buf_h;
  double scale_x, scale_y;
  if (frac) {
    int scale_120 = p->scale_120 > 0 ? p->scale_120 : 120;
    long long bw = llround((double)total_w * (double)scale_120 / 120.0);
    long long bh = llround((double)total_h * (double)scale_120 / 120.0);
    if (bw < 1)
      bw = 1;
    if (bh < 1)
      bh = 1;
    if (bw > INT32_MAX || bh > INT32_MAX)
      goto out_layout;
    buf_w = (int)bw;
    buf_h = (int)bh;
    scale_x = (double)buf_w / (double)total_w;
    scale_y = (double)buf_h / (double)total_h;
  } else {
    if (total_w > INT32_MAX / scale || total_h > INT32_MAX / scale)
      goto out_layout;
    buf_w = total_w * scale;
    buf_h = total_h * scale;
    scale_x = (double)scale;
    scale_y = (double)scale;
  }
  int stride = cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32, buf_w);
  if (buf_w <= 0 || buf_h <= 0 || stride <= 0 ||
      (size_t)buf_h > (size_t)INT32_MAX / (size_t)stride)
    goto out_layout;
  size_t shm_size = (size_t)stride * (size_t)buf_h;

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
      (unsigned char *)data, CAIRO_FORMAT_ARGB32, buf_w, buf_h, stride);
  cairo_t *cr = cairo_create(surf);
  cairo_scale(cr, scale_x, scale_y);

  /* Background + border */
  cairo_set_source_rgb(cr, p->bg[0], p->bg[1], p->bg[2]);
  cairo_paint(cr);
  cairo_set_source_rgb(cr, 0.6, 0.6, 0.6);
  cairo_set_line_width(cr, 1.0);
  cairo_rectangle(cr, 0.5, 0.5, total_w - 1.0, total_h - 1.0);
  cairo_stroke(cr);

  /* Draw each candidate */
  int x = POPUP_PAD_X;
  int y = POPUP_PAD_Y;
  for (int i = 0; i < n; i++) {
    char *buf = g_strdup_printf("%c %s", keys[i], items[i] ? items[i] : "");
    pango_layout_set_text(layout, buf, -1);
    g_free(buf);

    int hx, hy, hw, hh;
    if (p->vertical) {
      hx = POPUP_PAD_X - 4;
      hy = y - 1;
      hw = max_w + 8;
      hh = item_h[i] + 2;
    } else {
      hx = x - 4;
      hy = POPUP_PAD_Y - 2;
      hw = item_w[i] + 8;
      hh = max_h + 4;
    }
    new_hitboxes[i].x = hx;
    new_hitboxes[i].y = hy;
    new_hitboxes[i].w = hw;
    new_hitboxes[i].h = hh;
    new_hitboxes[i].action = (unsigned char)keys[i];

    if (i == highlight) {
      cairo_set_source_rgb(cr, 0.15, 0.15, 0.15);
      cairo_rectangle(cr, hx, hy, hw, hh);
      cairo_fill(cr);
      cairo_set_source_rgb(cr, p->sel_key[0], p->sel_key[1], p->sel_key[2]);
    } else if (i == p->hover_index) {
      cairo_set_source_rgba(cr, 0.5, 0.5, 0.5, 0.22);
      cairo_rectangle(cr, hx, hy, hw, hh);
      cairo_fill(cr);
      cairo_set_source_rgb(cr, p->fg[0], p->fg[1], p->fg[2]);
    } else {
      cairo_set_source_rgb(cr, p->fg[0], p->fg[1], p->fg[2]);
    }

    if (p->vertical) {
      cairo_move_to(cr, POPUP_PAD_X, y);
      pango_cairo_show_layout(cr, layout);
      y += item_h[i] + gap_y;
    } else {
      cairo_move_to(cr, x, POPUP_PAD_Y + (max_h - item_h[i]) / 2.0);
      pango_cairo_show_layout(cr, layout);
      x += item_w[i] + POPUP_GAP_X;
    }
  }

  if (arrows) {
    int ax = p->vertical ? POPUP_PAD_X : x;
    int ay = p->vertical ? y : POPUP_PAD_Y + (max_h - arrow_h) / 2;
    int ahx = ax - 2;
    int ahy = ay - 2;
    int ahw = arrow_w + 4;
    int ahh = arrow_h + 4;
    bool has_up = (flags & GCIN_CAND_FLAG_ARROW_UP) != 0;
    bool has_down = (flags & GCIN_CAND_FLAG_ARROW_DOWN) != 0;

    if (has_up && has_down) {
      int half_w = ahw / 2;
      new_hitboxes[hb_count++] = (GcinWaylandHitbox){ ahx, ahy, half_w, ahh, GCIN_WAYLAND_HIT_PAGE_UP };
      new_hitboxes[hb_count++] = (GcinWaylandHitbox){ ahx + half_w, ahy, ahw - half_w, ahh, GCIN_WAYLAND_HIT_PAGE_DOWN };
    } else if (has_up) {
      new_hitboxes[hb_count++] = (GcinWaylandHitbox){ ahx, ahy, ahw, ahh, GCIN_WAYLAND_HIT_PAGE_UP };
    } else if (has_down) {
      new_hitboxes[hb_count++] = (GcinWaylandHitbox){ ahx, ahy, ahw, ahh, GCIN_WAYLAND_HIT_PAGE_DOWN };
    }

    pango_layout_set_text(layout, arrows, -1);
    cairo_set_source_rgb(cr, p->fg[0], p->fg[1], p->fg[2]);
    cairo_move_to(cr, ax, ay);
    pango_cairo_show_layout(cr, layout);
  }

  cairo_surface_flush(surf);
  cairo_destroy(cr);
  cairo_surface_destroy(surf);

  if (!p->surface) {
    p->surface = wl_compositor_create_surface(p->compositor);
    if (p->surface_listener)
      wl_surface_add_listener(p->surface, p->surface_listener, p->surface_listener_data);
    p->popup = zwp_input_method_v2_get_input_popup_surface(p->im, p->surface);
    zwp_input_popup_surface_v2_add_listener(p->popup, &popup_listener, p);
    if (frac) {
      p->viewport = wp_viewporter_get_viewport(p->viewporter, p->surface);
      p->fractional_scale = wp_fractional_scale_manager_v1_get_fractional_scale(
          p->fractional_scale_manager, p->surface);
      wp_fractional_scale_v1_add_listener(p->fractional_scale,
                                          &fractional_scale_listener, p);
    }
  }

  struct wl_shm_pool *pool = wl_shm_create_pool(p->shm, fd, (int32_t)shm_size);
  struct wl_buffer *buffer = wl_shm_pool_create_buffer(
      pool, 0, buf_w, buf_h, stride, WL_SHM_FORMAT_ARGB8888);
  wl_buffer_add_listener(buffer, &buffer_listener, NULL);
  wl_shm_pool_destroy(pool);

  munmap(data, shm_size);
  close(fd);

  if (p->viewport) {
    if (wl_surface_get_version(p->surface) >= 3)
      wl_surface_set_buffer_scale(p->surface, 1);
    wp_viewport_set_destination(p->viewport, total_w, total_h);
  } else if (wl_surface_get_version(p->surface) >= 3) {
    wl_surface_set_buffer_scale(p->surface, scale);
  }
  wl_surface_attach(p->surface, buffer, 0, 0);
  wl_surface_damage_buffer(p->surface, 0, 0, buf_w, buf_h);
  wl_surface_commit(p->surface);

  free(p->hitboxes);
  p->hitboxes = new_hitboxes;
  p->hitbox_count = hb_count;
  new_hitboxes = NULL;

out_layout:
  free(new_hitboxes);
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
