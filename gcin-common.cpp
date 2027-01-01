#include "gcin.h"
#include "pho.h"

#if USE_TSIN
void flush_tsin_buffer();
#endif
extern gboolean test_mode;
// PIN_JUYIN *pin_juyin;

int text_pho_N=3;

gboolean b_use_full_space = TRUE;

static char text_pho[7][CH_SZ];

void case_inverse(KeySym *xkey, int shift_m)
{
  if (*xkey > 0x7e)
    return;

  if (shift_m) {
    if (islower(*xkey))
      *xkey-=0x20;
  } else
  if (isupper(*xkey))
    *xkey+=0x20;
}

gint64 current_time()
{
  struct timeval tval;

  gettimeofday(&tval, NULL);
  return (gint64)tval.tv_sec * 1000000 + tval.tv_usec;
}

void disp_pho_sub(GtkWidget *label, int index, char *pho)
{
  if (!label)
    return;

  if (index>=text_pho_N)
    return;

  if (pho[0]==' ' && !pin_juyin) {
    u8cpy(text_pho[index], _(_L("　")));
  }
  else {
    u8cpy(text_pho[index], pho);
  }
  char s[text_pho_N * CH_SZ+1];

  int tn = 0;
  int i;
  for(i=0; i < text_pho_N; i++) {
    int n = utf8cpy(s + tn, text_pho[i]);
    tn += n;
  }

//  gtk_widget_show(label);
  gtk_label_set_text(GTK_LABEL(label), s);
}

void exec_gcin_setup()
{
  dbg("exec gcin\n");
  if (geteuid() < 100 || getegid() < 100)
    return;

#if 0
  char pidstr[32];
  sprintf(pidstr, "GCIN_PID=%d",
	  getpid()
  );
  putenv(pidstr);
#endif

  // called directly: some tools link this file without unix-exec.cpp
  char *argv[] = {GCIN_BIN_DIR"/gcin-tools", NULL};
  g_spawn_async(NULL, argv, NULL, (GSpawnFlags)0, NULL, NULL, NULL, NULL);
}

void set_label_font_size(GtkWidget *label, int size)
{
  if (!label)
    return;

  PangoContext *pango_context = gtk_widget_get_pango_context (label);
  PangoFontDescription* font=pango_context_get_font_description (pango_context);
#if 0
  pango_font_description_set_family(font, gcin_font_name);
  pango_font_description_set_size(font, PANGO_SCALE * size);
#else
  char tt[256];
  sprintf(tt, "%s %d", gcin_font_name, size);
  PangoFontDescription* nfont = pango_font_description_from_string(tt);
  pango_font_description_merge(font, nfont, TRUE);
  pango_font_description_free(nfont);
#endif
#if GTK_CHECK_VERSION(3,16,0)
  GtkStyleContext *ctx = gtk_widget_get_style_context(label);
  GtkCssProvider *old = (GtkCssProvider *)g_object_get_data(G_OBJECT(label), "gcin-css-font");
  if (old) {
    gtk_style_context_remove_provider(ctx, GTK_STYLE_PROVIDER(old));
    g_object_set_data(G_OBJECT(label), "gcin-css-font", NULL);
  }
  const char *family = pango_font_description_get_family(font);
  gint psize = pango_font_description_get_size(font);
  const char *unit = pango_font_description_get_size_is_absolute(font) ? "px" : "pt";
  gchar *css = NULL;
  if (family && psize > 0)
    css = g_strdup_printf("* { font-family: \"%s\"; font-size: %d%s; }", family, psize / PANGO_SCALE, unit);
  else if (psize > 0)
    css = g_strdup_printf("* { font-size: %d%s; }", psize / PANGO_SCALE, unit);
  else if (family)
    css = g_strdup_printf("* { font-family: \"%s\"; }", family);
  if (css) {
    GtkCssProvider *prov = gtk_css_provider_new();
    gtk_css_provider_load_from_data(prov, css, -1, NULL);
    gtk_style_context_add_provider(ctx, GTK_STYLE_PROVIDER(prov), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_set_data_full(G_OBJECT(label), "gcin-css-font", prov, g_object_unref);
    g_free(css);
  }
#else
  gtk_widget_override_font(label, font);
#endif
}

// the width of ascii space in firefly song
void set_label_space(GtkWidget *label)
{
  gtk_label_set_text(GTK_LABEL(label), "\xe3\x80\x80");
  return;
}

void set_no_focus(GtkWidget *win)
{
  gdk_window_set_override_redirect(gtk_widget_get_window(win), TRUE);

  // wlroots compositors give the keyboard focus to override-redirect windows of the normal type
  gtk_window_set_type_hint(GTK_WINDOW(win), GDK_WINDOW_TYPE_HINT_UTILITY);
  gtk_window_set_accept_focus(GTK_WINDOW(win), FALSE);
  gtk_window_set_focus_on_map (GTK_WINDOW(win), FALSE);
}
