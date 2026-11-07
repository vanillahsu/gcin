#include <gtk/gtk.h>
#include <stdio.h>
#if GTK_CHECK_VERSION(3,0,0) && defined(GDK_WINDOWING_WAYLAND)
#include <gdk/gdkwayland.h>
#endif
static void logline(const char *line) {
  FILE *f = fopen(g_getenv("QTAPP_LOG"), "a");
  if (f) { fprintf(f, "%s\n", line); fclose(f); }
}
static void changed(GtkEditable *e, gpointer d) {
  gchar *line = g_strdup_printf("LINE %s", gtk_entry_get_text(GTK_ENTRY(e)));
  logline(line);
  g_free(line);
}
int main(int argc, char **argv) {
  gtk_init(&argc, &argv);
  const char *backend = "x11";
#if GTK_CHECK_VERSION(3,0,0) && defined(GDK_WINDOWING_WAYLAND)
  if (GDK_IS_WAYLAND_DISPLAY(gdk_display_get_default()))
    backend = "wayland";
#endif
  gchar *start = g_strdup_printf("START backend=%s", backend);
  logline(start);
  g_free(start);
  GtkWidget *w = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(w), "gcinqt");
  gtk_window_set_default_size(GTK_WINDOW(w), 400, 80);
  GtkWidget *e = gtk_entry_new();
  if (g_getenv("GTKAPP_PASSWORD"))
    gtk_entry_set_visibility(GTK_ENTRY(e), FALSE);
  gtk_container_add(GTK_CONTAINER(w), e);
  g_signal_connect(e, "changed", G_CALLBACK(changed), NULL);
  gtk_widget_show_all(w);
  gtk_main();
  return 0;
}
