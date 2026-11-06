#include <gtk/gtk.h>
#include <stdio.h>

static void changed(GtkEditable *e, gpointer d)
{
  FILE *f = fopen(g_getenv("QTAPP_LOG"), "a");
  if (f) {
    fprintf(f, "LINE %s\n", gtk_editable_get_text(e));
    fclose(f);
  }
}

static void activate(GtkApplication *app, gpointer d)
{
  GtkWidget *w = gtk_application_window_new(app);
  GtkWidget *e = gtk_entry_new();

  gtk_window_set_title(GTK_WINDOW(w), "gcinqt");
  gtk_window_set_default_size(GTK_WINDOW(w), 400, 80);
  gtk_window_set_child(GTK_WINDOW(w), e);
  g_signal_connect(e, "changed", G_CALLBACK(changed), NULL);
  gtk_window_present(GTK_WINDOW(w));
}

int main(int argc, char **argv)
{
  GtkApplication *app = gtk_application_new(NULL, G_APPLICATION_NON_UNIQUE);
  g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
  return g_application_run(G_APPLICATION(app), argc, argv);
}
