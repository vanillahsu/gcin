#if !GTK_CHECK_VERSION(2,4,0)
#define GTK_COMBO_BOX GTK_OPTION_MENU
#define gtk_combo_box_get_active gtk_option_menu_get_history
#define gtk_combo_box_set_active gtk_option_menu_set_history
#define gtk_combo_box_new_text gtk_option_menu_new
#endif

#if !GTK_CHECK_VERSION(2,13,4)
#define gtk_widget_get_window(x) (x)->window
#define gtk_color_selection_dialog_get_color_selection(x) (x)->colorsel
#endif

#if !GTK_CHECK_VERSION(2,15,0)
#define gtk_status_icon_set_tooltip_text gtk_status_icon_set_tooltip
#endif

#if GTK_CHECK_VERSION(2,17,5)
#undef GTK_WIDGET_NO_WINDOW
#define GTK_WIDGET_NO_WINDOW !gtk_widget_get_has_window
#undef GTK_WIDGET_SET_FLAGS
#define GTK_WIDGET_SET_FLAGS(x,y) gtk_widget_set_can_default(x,1)
#endif

#if GTK_CHECK_VERSION(2,17,7)
#undef GTK_WIDGET_VISIBLE
#define GTK_WIDGET_VISIBLE gtk_widget_get_visible
#endif

#if GTK_CHECK_VERSION(2,17,10)
#undef GTK_WIDGET_DRAWABLE
#define GTK_WIDGET_DRAWABLE gtk_widget_is_drawable
#endif

#if GTK_CHECK_VERSION(2,19,5)
#undef GTK_WIDGET_REALIZED
#define GTK_WIDGET_REALIZED gtk_widget_get_realized
#endif

#if GTK_CHECK_VERSION(2,21,8)
#undef GDK_DISPLAY
#define GDK_DISPLAY() GDK_DISPLAY_XDISPLAY(gdk_display_get_default())
#endif

// The daemon and tools use Xlib throughout, so on Wayland they run through XWayland.
// Prevent GTK from loading im-wayland.so on an X11 display (crashes in wl_proxy_get_version).
#if GTK_CHECK_VERSION(3,10,0)
static inline void gcin_prepare_x11_gtk(void)
{
  if (!g_strcmp0(g_getenv("GTK_IM_MODULE"), "wayland"))
    g_setenv("GTK_IM_MODULE", "gtk-im-context-simple", TRUE);
  gdk_set_allowed_backends("x11");
}
#define gdk_init(argc, argv) (gcin_prepare_x11_gtk(), gdk_init(argc, argv))
#define gtk_init(argc, argv) (gcin_prepare_x11_gtk(), gtk_init(argc, argv))
#endif


#if GTK_CHECK_VERSION(2,90,0)
#define gtk_hseparator_new() gtk_separator_new(GTK_ORIENTATION_HORIZONTAL)
#define gtk_vseparator_new() gtk_separator_new(GTK_ORIENTATION_VERTICAL)
#endif

#if !GTK_CHECK_VERSION(2,91,0)
#define gdk_error_trap_pop_ignored gdk_error_trap_pop
#define gtk_widget_get_preferred_size(x,y,z) gtk_widget_size_request(x,z)
#define gtk_widget_set_halign(x,y);
#endif

#if !GTK_CHECK_VERSION(2,91,1) || GTK_CHECK_VERSION(3,14,0)
#define gtk_window_set_has_resize_grip(x,y) ((void)0)
#endif
#if !GTK_CHECK_VERSION(2,91,1)
#define gtk_widget_set_hexpand(x,y);
#define gtk_widget_set_vexpand(x,y);
#endif

#if !GTK_CHECK_VERSION(2,91,2)
#define gtk_grid_set_column_homogeneous(x,y);
#define gtk_grid_set_row_homogeneous(x,y);
#endif

#ifndef GTK_COMBO_BOX_TEXT
#define GTK_COMBO_BOX_TEXT GTK_COMBO_BOX
#endif

#if GTK_CHECK_VERSION(2,24,0)
#define gtk_combo_box_new_text gtk_combo_box_text_new
#define gtk_combo_box_append_text gtk_combo_box_text_append_text
#define gtk_widget_hide_all gtk_widget_hide
#endif

#if !GTK_CHECK_VERSION(2,91,6)
#define gtk_widget_override_font gtk_widget_modify_font
#endif

#if GTK_CHECK_VERSION(2,91,6)
#define GDK_WINDOW_XWINDOW GDK_WINDOW_XID
#endif

#if 0
#if GTK_CHECK_VERSION(3,3,2)
#undef      GTK_TABLE
#define     GTK_TABLE GTK_GRID
#define     gtk_table_attach_defaults(u,v,w,x,y,z) gtk_grid_attach(u,v,w,y,1,1)
#define     gtk_table_new(x,y,z) gtk_grid_new()
#endif
#endif

#if GTK_CHECK_VERSION(3,2,0)
static inline GtkWidget *gcin_hbox_new(gboolean homogeneous, gint spacing)
{
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, spacing);
  gtk_box_set_homogeneous(GTK_BOX(box), homogeneous);
  return box;
}
static inline GtkWidget *gcin_vbox_new(gboolean homogeneous, gint spacing)
{
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, spacing);
  gtk_box_set_homogeneous(GTK_BOX(box), homogeneous);
  return box;
}
#define gtk_hbox_new gcin_hbox_new
#define gtk_vbox_new gcin_vbox_new
#define gtk_vscrollbar_new(adj) gtk_scrollbar_new(GTK_ORIENTATION_VERTICAL, (adj))
#define gtk_hpaned_new() gtk_paned_new(GTK_ORIENTATION_HORIZONTAL)
#else
GtkWidget *         gtk_hbox_new                        (gboolean homogeneous,
                                                         gint spacing);
GtkWidget *         gtk_vbox_new                        (gboolean homogeneous,
                                                         gint spacing);
#endif

#if GTK_CHECK_VERSION(3,10,0)
#define gtk_image_menu_item_new_with_label(label) gtk_menu_item_new_with_label(label)
static inline GtkWidget *gcin_button_new_from_stock(const gchar *stock_id)
{
  const gchar *label = stock_id;
  if (!g_strcmp0(stock_id, "gtk-ok")) label = "_OK";
  else if (!g_strcmp0(stock_id, "gtk-cancel")) label = "_Cancel";
  else if (!g_strcmp0(stock_id, "gtk-close")) label = "_Close";
  else if (!g_strcmp0(stock_id, "gtk-quit")) label = "_Quit";
  else if (!g_strcmp0(stock_id, "gtk-help")) label = "_Help";
  else if (!g_strcmp0(stock_id, "gtk-delete")) label = "_Delete";
  else if (!g_strcmp0(stock_id, "gtk-find")) label = "_Find";
  else if (!g_strcmp0(stock_id, "gtk-edit")) label = "_Edit";
  else if (!g_strcmp0(stock_id, "gtk-save")) label = "_Save";
  return gtk_button_new_with_mnemonic(label);
}
#else
#define gcin_button_new_from_stock gtk_button_new_from_stock
#endif

#if GTK_CHECK_VERSION(3,14,0)
#define gtk_tree_view_set_rules_hint(x,y) ((void)0)
static inline GtkWidget *gcin_arrow_new(GtkArrowType arrow_type, GtkShadowType shadow_type)
{
  (void)shadow_type;
  const char *icon = "pan-down-symbolic";
  switch (arrow_type) {
    case GTK_ARROW_UP:    icon = "pan-up-symbolic"; break;
    case GTK_ARROW_DOWN:  icon = "pan-down-symbolic"; break;
    case GTK_ARROW_LEFT:  icon = "pan-start-symbolic"; break;
    case GTK_ARROW_RIGHT: icon = "pan-end-symbolic"; break;
    default:              icon = NULL; break;
  }
  return icon ? gtk_image_new_from_icon_name(icon, GTK_ICON_SIZE_MENU) : gtk_image_new();
}
#define gtk_arrow_new gcin_arrow_new
#endif

#if GTK_CHECK_VERSION(3,22,0)
#define gdk_error_trap_push() gdk_x11_display_error_trap_push(gdk_display_get_default())
#define gdk_error_trap_pop() gdk_x11_display_error_trap_pop(gdk_display_get_default())
#define gdk_error_trap_pop_ignored() gdk_x11_display_error_trap_pop_ignored(gdk_display_get_default())
#define gdk_flush() gdk_display_flush(gdk_display_get_default())
#define gdk_keymap_get_default() gdk_keymap_get_for_display(gdk_display_get_default())
#define gdk_screen_get_number(s) gdk_x11_screen_get_screen_number(s)
#endif

#if GTK_CHECK_VERSION(3,0,0)
static inline void gcin_widget_set_css_prop(GtkWidget *w, const char *key, const char *prop, const GdkRGBA *color)
{
  GtkStyleContext *ctx = gtk_widget_get_style_context(w);
  GtkCssProvider *old = (GtkCssProvider *)g_object_get_data(G_OBJECT(w), key);
  if (old) {
    gtk_style_context_remove_provider(ctx, GTK_STYLE_PROVIDER(old));
    g_object_set_data(G_OBJECT(w), key, NULL);
  }
  if (!color)
    return;
  gchar *str = gdk_rgba_to_string(color);
  gchar *css = g_strdup_printf("* { %s: %s; }", prop, str);
  GtkCssProvider *prov = gtk_css_provider_new();
  gtk_css_provider_load_from_data(prov, css, -1, NULL);
  gtk_style_context_add_provider(ctx, GTK_STYLE_PROVIDER(prov), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  g_object_set_data_full(G_OBJECT(w), key, prov, g_object_unref);
  g_free(css);
  g_free(str);
}

static inline void gcin_widget_set_css_gdk_color(GtkWidget *w, const char *key, const char *prop, const GdkColor *color)
{
  if (!color) {
    gcin_widget_set_css_prop(w, key, prop, NULL);
    return;
  }
  GdkRGBA rgba;
  rgba.red = color->red / 65535.0;
  rgba.green = color->green / 65535.0;
  rgba.blue = color->blue / 65535.0;
  rgba.alpha = 1.0;
  gcin_widget_set_css_prop(w, key, prop, &rgba);
}

static inline void gcin_cairo_set_source_gdk_color(cairo_t *cr, const GdkColor *color)
{
  GdkRGBA rgba;
  rgba.red = color->red / 65535.0;
  rgba.green = color->green / 65535.0;
  rgba.blue = color->blue / 65535.0;
  rgba.alpha = 1.0;
  gdk_cairo_set_source_rgba(cr, &rgba);
}

static inline gboolean gcin_gdk_color_parse(const gchar *spec, GdkColor *color)
{
  GdkRGBA rgba;
  if (!gdk_rgba_parse(&rgba, spec))
    return FALSE;
  color->pixel = 0;
  color->red = (guint16)(rgba.red * 65535.0 + 0.5);
  color->green = (guint16)(rgba.green * 65535.0 + 0.5);
  color->blue = (guint16)(rgba.blue * 65535.0 + 0.5);
  return TRUE;
}

static inline gchar *gcin_gdk_color_to_string(const GdkColor *color)
{
  return g_strdup_printf("#%04x%04x%04x", color->red, color->green, color->blue);
}

#define gtk_widget_override_color(w, state, color) \
  ((void)(state), gcin_widget_set_css_prop((w), "gcin-css-fg", "color", (color)))
#define gtk_widget_override_background_color(w, state, color) \
  ((void)(state), gcin_widget_set_css_prop((w), "gcin-css-bg", "background-color", (color)))
#define gtk_widget_modify_fg(w, state, color) \
  ((void)(state), gcin_widget_set_css_gdk_color((w), "gcin-css-fg", "color", (color)))
#define gtk_widget_modify_bg(w, state, color) \
  ((void)(state), gcin_widget_set_css_gdk_color((w), "gcin-css-bg", "background-color", (color)))
#define gdk_cairo_set_source_color(cr, color) gcin_cairo_set_source_gdk_color((cr), (color))
#define gdk_color_parse gcin_gdk_color_parse
#define gdk_color_to_string gcin_gdk_color_to_string
#endif
