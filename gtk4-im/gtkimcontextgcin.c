/* The gcin input method module for GTK 4.
 *
 * GTK 4 loads input method modules through GIO and hands them a widget instead of a
 * GdkWindow, so this shares the client library with gtk-im but none of its GTK code.
 * This library is free software; see the license of gtk-im/gtkimcontextgcin.c.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <gtk/gtk.h>
#ifdef GDK_WINDOWING_X11
#include <gdk/x11/gdkx.h>
#endif
#include <X11/Xlib.h>
#include "gcin-im-client.h"

/* GTK defines this name in a private header */
#define GTK_IM_MODULE_EXTENSION_POINT_NAME "gtk-im-module"

#define GTK_TYPE_IM_CONTEXT_GCIN (gtk_im_context_gcin_get_type())
G_DECLARE_FINAL_TYPE(GtkIMContextGCIN, gtk_im_context_gcin, GTK, IM_CONTEXT_GCIN, GtkIMContext)

struct _GtkIMContextGCIN
{
  GtkIMContext parent;

  GtkWidget *client_widget;
  GCIN_client_handle *gcin_ch;
  char *pe_str;
  GCIN_PREEDIT_ATTR *pe_att;
  int pe_attN;
  int pe_cursor;
  gboolean pe_started;
};

G_DEFINE_DYNAMIC_TYPE(GtkIMContextGCIN, gtk_im_context_gcin, GTK_TYPE_IM_CONTEXT)

static void clear_preedit(GtkIMContextGCIN *self)
{
  g_clear_pointer(&self->pe_str, free);
  g_clear_pointer(&self->pe_att, free);
  self->pe_attN = 0;
  self->pe_cursor = 0;
}

static Display *x_display(GtkWidget *widget)
{
#ifdef GDK_WINDOWING_X11
  GdkDisplay *display = gtk_widget_get_display(widget);
  if (GDK_IS_X11_DISPLAY(display))
    return gdk_x11_display_get_xdisplay(display);
#endif
  return NULL;
}

/* The window only exists once the widget is realized, so this runs again later. */
static void update_window(GtkIMContextGCIN *self)
{
#ifdef GDK_WINDOWING_X11
  if (!self->client_widget || !self->gcin_ch)
    return;

  GtkNative *native = gtk_widget_get_native(self->client_widget);
  GdkSurface *surface = native ? gtk_native_get_surface(native) : NULL;

  if (surface && GDK_IS_X11_SURFACE(surface))
    gcin_im_client_set_window(self->gcin_ch, gdk_x11_surface_get_xid(surface));
#endif
}

static gboolean ensure_client(GtkIMContextGCIN *self)
{
  if (!self->client_widget)
    return FALSE;

  if (!self->gcin_ch)
    self->gcin_ch = gcin_im_client_open(x_display(self->client_widget));

  update_window(self);
  return self->gcin_ch != NULL;
}

static void set_client_widget(GtkIMContext *context, GtkWidget *widget)
{
  GtkIMContextGCIN *self = GTK_IM_CONTEXT_GCIN(context);

  self->client_widget = widget;
  if (widget)
    ensure_client(self);
}

static void commit_unhandled(GtkIMContextGCIN *self, guint keyval)
{
  gunichar uni = gdk_keyval_to_unicode(keyval);
  char buf[7];

  if (uni < 0x20 || uni == 0x7f)
    return;

  buf[g_unichar_to_utf8(uni, buf)] = 0;
  g_signal_emit_by_name(self, "commit", buf);
}

static gboolean is_password(GtkIMContextGCIN *self)
{
  GtkInputPurpose purpose = GTK_INPUT_PURPOSE_FREE_FORM;

  g_object_get(self, "input-purpose", &purpose, NULL);
  if (purpose == GTK_INPUT_PURPOSE_PASSWORD || purpose == GTK_INPUT_PURPOSE_PIN)
    return TRUE;

  /* an entry with hidden text does not have to set the purpose */
  return self->client_widget && GTK_IS_TEXT(self->client_widget) &&
    !gtk_text_get_visibility(GTK_TEXT(self->client_widget));
}

static gboolean filter_keypress(GtkIMContext *context, GdkEvent *event)
{
  GtkIMContextGCIN *self = GTK_IM_CONTEXT_GCIN(context);
  GdkEventType type = gdk_event_get_event_type(event);

  if (type != GDK_KEY_PRESS && type != GDK_KEY_RELEASE)
    return FALSE;

  gboolean press = type == GDK_KEY_PRESS;
  guint keyval = gdk_key_event_get_keyval(event);
  guint state = gdk_event_get_modifier_state(event);
  char *rstr = NULL;
  gboolean result = FALSE;
  gboolean preedit_changed = FALSE;
  gboolean had_str = self->pe_str && self->pe_str[0];

  /* a password is typed as it is, and never shown as preedit */
  if (is_password(self)) {
    gunichar uni = gdk_keyval_to_unicode(keyval);
    if (!press || (state & (GDK_CONTROL_MASK | GDK_ALT_MASK)) || uni < 0x20 || uni == 0x7f)
      return FALSE;
    commit_unhandled(self, keyval);
    return TRUE;
  }

  if (ensure_client(self)) {
    if (press)
      result = gcin_im_client_forward_key_press(self->gcin_ch, keyval, state, &rstr);
    else
      result = gcin_im_client_forward_key_release(self->gcin_ch, keyval, state, &rstr);
    preedit_changed = result;
  }

  char *tstr = NULL;
  int sub_comp_len = 0, cursor = 0, attN = 0;
  GCIN_PREEDIT_ATTR att[GCIN_PREEDIT_ATTR_MAX_N];

  if (self->gcin_ch)
    attN = gcin_im_client_get_preedit(self->gcin_ch, &tstr, att, &cursor, &sub_comp_len);
  if (attN < 0)
    attN = 0;

  gboolean has_str = (tstr && tstr[0]) || sub_comp_len;

  if (!self->pe_started && has_str) {
    g_signal_emit_by_name(context, "preedit-start");
    self->pe_started = TRUE;
    preedit_changed = TRUE;
  }

  if (had_str != has_str || g_strcmp0(tstr, self->pe_str)) {
    free(self->pe_str);
    self->pe_str = tstr;
    tstr = NULL;
    preedit_changed = TRUE;
  }
  free(tstr);

  int attsz = sizeof(GCIN_PREEDIT_ATTR) * attN;
  if (self->pe_attN != attN || (attN && memcmp(self->pe_att, att, attsz))) {
    g_clear_pointer(&self->pe_att, free);
    self->pe_attN = attN;
    if (attN) {
      self->pe_att = malloc(attsz);
      memcpy(self->pe_att, att, attsz);
    }
    preedit_changed = TRUE;
  }

  if (self->pe_cursor != cursor) {
    self->pe_cursor = cursor;
    preedit_changed = TRUE;
  }

  if (rstr) {
    g_signal_emit_by_name(context, "commit", rstr);
    free(rstr);
  } else
  if (press && !result && !(state & (GDK_CONTROL_MASK | GDK_ALT_MASK))) {
    /* GTK 4 text widgets insert nothing by themselves */
    gunichar uni = gdk_keyval_to_unicode(keyval);
    if (uni >= 0x20 && uni != 0x7f) {
      commit_unhandled(self, keyval);
      result = TRUE;
    }
  }

  if (!has_str && self->pe_started) {
    clear_preedit(self);
    self->pe_started = FALSE;
    g_signal_emit_by_name(context, "preedit-changed");
    g_signal_emit_by_name(context, "preedit-end");
    preedit_changed = FALSE;
  }

  if (preedit_changed)
    g_signal_emit_by_name(context, "preedit-changed");

  return result;
}

static void focus_in(GtkIMContext *context)
{
  GtkIMContextGCIN *self = GTK_IM_CONTEXT_GCIN(context);

  if (ensure_client(self))
    gcin_im_client_focus_in(self->gcin_ch);
}

static void focus_out(GtkIMContext *context)
{
  GtkIMContextGCIN *self = GTK_IM_CONTEXT_GCIN(context);
  char *rstr = NULL;

  if (!self->gcin_ch)
    return;

  gcin_im_client_focus_out2(self->gcin_ch, &rstr);
  gboolean had_preedit = self->pe_started || (self->pe_str && self->pe_str[0]);
  self->pe_started = FALSE;

  if (rstr) {
    g_signal_emit_by_name(context, "commit", rstr);
    free(rstr);
  }
  if (had_preedit) {
    clear_preedit(self);
    g_signal_emit_by_name(context, "preedit-changed");
    g_signal_emit_by_name(context, "preedit-end");
  }
}

static void set_cursor_location(GtkIMContext *context, GdkRectangle *area)
{
  GtkIMContextGCIN *self = GTK_IM_CONTEXT_GCIN(context);

  if (!area || !ensure_client(self))
    return;

  double x = area->x, y = area->y + area->height;
  int scale = 1;
  GtkNative *native = gtk_widget_get_native(self->client_widget);

  /* the area is relative to the widget, and the server wants the X window */
  if (native) {
    double tx = 0, ty = 0, sx = 0, sy = 0;
#if GTK_CHECK_VERSION(4,12,0)
    graphene_point_t in = GRAPHENE_POINT_INIT(0, 0), out;
    if (gtk_widget_compute_point(self->client_widget, GTK_WIDGET(native), &in, &out)) {
      tx = out.x;
      ty = out.y;
    }
#else
    gtk_widget_translate_coordinates(self->client_widget, GTK_WIDGET(native), 0, 0, &tx, &ty);
#endif
    gtk_native_get_surface_transform(native, &sx, &sy);
    x += tx + sx;
    y += ty + sy;
    GdkSurface *surface = gtk_native_get_surface(native);
    if (surface)
      scale = gdk_surface_get_scale_factor(surface);
  }

  gcin_im_client_set_cursor_location(self->gcin_ch, (int)(x * scale), (int)(y * scale));
}

static void set_use_preedit(GtkIMContext *context, gboolean use_preedit)
{
  GtkIMContextGCIN *self = GTK_IM_CONTEXT_GCIN(context);
  int ret;

  if (!self->gcin_ch)
    return;

  if (use_preedit)
    gcin_im_client_set_flags(self->gcin_ch, FLAG_GCIN_client_handle_use_preedit, &ret);
  else
    gcin_im_client_clear_flags(self->gcin_ch, FLAG_GCIN_client_handle_use_preedit, &ret);
}

static void reset(GtkIMContext *context)
{
  GtkIMContextGCIN *self = GTK_IM_CONTEXT_GCIN(context);

  self->pe_started = FALSE;

  if (!self->gcin_ch)
    return;

  gcin_im_client_reset(self->gcin_ch);

  if (self->pe_str && self->pe_str[0]) {
    clear_preedit(self);
    g_signal_emit_by_name(context, "preedit-changed");
  }
}

static void add_preedit_attr(PangoAttrList *attrs, const char *str, GCIN_PREEDIT_ATTR *att)
{
  long len = g_utf8_strlen(str, -1);
  long ofs0 = MIN(att->ofs0, len), ofs1 = MIN(att->ofs1, len);
  guint start = g_utf8_offset_to_pointer(str, ofs0) - str;
  guint end = g_utf8_offset_to_pointer(str, ofs1) - str;
  PangoAttribute *attr;

  if (att->flag & GCIN_PREEDIT_ATTR_FLAG_UNDERLINE) {
    attr = pango_attr_underline_new(PANGO_UNDERLINE_SINGLE);
    attr->start_index = start;
    attr->end_index = end;
    pango_attr_list_change(attrs, attr);
  }

  if (att->flag & GCIN_PREEDIT_ATTR_FLAG_REVERSE) {
    attr = pango_attr_foreground_new(0xffff, 0xffff, 0xffff);
    attr->start_index = start;
    attr->end_index = end;
    pango_attr_list_change(attrs, attr);

    attr = pango_attr_background_new(0, 0, 0);
    attr->start_index = start;
    attr->end_index = end;
    pango_attr_list_change(attrs, attr);
  }
}

static void get_preedit_string(GtkIMContext *context, char **str, PangoAttrList **attrs, int *cursor_pos)
{
  GtkIMContextGCIN *self = GTK_IM_CONTEXT_GCIN(context);
  const char *text = self->pe_str ? self->pe_str : "";
  int i;

  if (cursor_pos)
    *cursor_pos = self->pe_cursor;

  if (attrs) {
    *attrs = pango_attr_list_new();
    for (i = 0; i < self->pe_attN; i++)
      add_preedit_attr(*attrs, text, &self->pe_att[i]);
  }

  if (str)
    *str = g_strdup(text);
}

static void finalize(GObject *obj)
{
  GtkIMContextGCIN *self = GTK_IM_CONTEXT_GCIN(obj);

  clear_preedit(self);
  g_clear_pointer(&self->gcin_ch, gcin_im_client_close);

  G_OBJECT_CLASS(gtk_im_context_gcin_parent_class)->finalize(obj);
}

static void gtk_im_context_gcin_class_init(GtkIMContextGCINClass *class)
{
  GtkIMContextClass *im = GTK_IM_CONTEXT_CLASS(class);

  im->set_client_widget = set_client_widget;
  im->filter_keypress = filter_keypress;
  im->focus_in = focus_in;
  im->focus_out = focus_out;
  im->set_cursor_location = set_cursor_location;
  im->set_use_preedit = set_use_preedit;
  im->reset = reset;
  im->get_preedit_string = get_preedit_string;
  G_OBJECT_CLASS(class)->finalize = finalize;
}

static void gtk_im_context_gcin_class_finalize(GtkIMContextGCINClass *class)
{
}

static void gtk_im_context_gcin_init(GtkIMContextGCIN *self)
{
}

G_MODULE_EXPORT void g_io_module_load(GIOModule *module)
{
  g_type_module_use(G_TYPE_MODULE(module));
  gtk_im_context_gcin_register_type(G_TYPE_MODULE(module));
  g_io_extension_point_implement(GTK_IM_MODULE_EXTENSION_POINT_NAME,
                                 GTK_TYPE_IM_CONTEXT_GCIN, "gcin", 0);
}

G_MODULE_EXPORT void g_io_module_unload(GIOModule *module)
{
}

G_MODULE_EXPORT char **g_io_module_query(void)
{
  char *points[] = { GTK_IM_MODULE_EXTENSION_POINT_NAME, NULL };

  return g_strdupv(points);
}
