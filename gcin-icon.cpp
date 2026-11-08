#include "gcin.h"
#if WIN32
#include <io.h>
#endif

void sys_icon_fname_(char *iconame, char fname[])
{
#if WIN32
  gchar *path = g_build_filename(gcin_program_files_path, "icons", iconame, NULL);
#else
  gchar *path = g_build_filename(GCIN_ICON_DIR, iconame, NULL);
#endif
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
#if WIN32
  char tt[GCIN_PATH_MAX];
  sys_icon_fname("gcin.png", tt);
  gtk_window_set_icon_from_file(GTK_WINDOW(window), tt, NULL);
#else
  gtk_window_set_icon_from_file(GTK_WINDOW(window), SYS_ICON_DIR"/hicolor/64x64/apps/gcin.png", NULL);
#endif
}
