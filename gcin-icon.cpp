#include "gcin.h"

void sys_icon_fname_(char *iconame, char fname[])
{
  gchar *path = g_build_filename(GCIN_ICON_DIR, iconame, NULL);
  g_strlcpy(fname, path, GCIN_PATH_MAX);
  g_free(path);
}

void get_icon_path_(char *iconame, char fname[])
{
  gchar *uu = g_build_filename("icons", iconame, NULL);
  gboolean found = get_gcin_user_fname_(uu, fname);
  g_free(uu);

  if (!found)
    sys_icon_fname_(iconame, fname);
}


void set_window_gcin_icon(GtkWidget *window)
{
  gtk_window_set_icon_from_file(GTK_WINDOW(window), SYS_ICON_DIR"/hicolor/64x64/apps/gcin.png", NULL);
}
