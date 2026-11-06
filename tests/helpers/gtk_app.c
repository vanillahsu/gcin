#include <gtk/gtk.h>
#include <stdio.h>
static void changed(GtkEditable *e, gpointer d) {
  FILE *f = fopen(g_getenv("QTAPP_LOG"), "a");
  if (f) { fprintf(f, "LINE %s\n", gtk_entry_get_text(GTK_ENTRY(e))); fclose(f); }
}
int main(int argc, char **argv) {
  gtk_init(&argc, &argv);
  GtkWidget *w = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(w), "gcinqt");
  gtk_window_set_default_size(GTK_WINDOW(w), 400, 80);
  GtkWidget *e = gtk_entry_new();
  gtk_container_add(GTK_CONTAINER(w), e);
  g_signal_connect(e, "changed", G_CALLBACK(changed), NULL);
  gtk_widget_show_all(w);
  gtk_main();
  return 0;
}
