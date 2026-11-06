#include "gcin.h"
#include "gtab.h"
#include "config.h"
#if UNIX
#include <signal.h>
#endif


int html_browser(char *fname)
{
dbg("html_browser %s\n", fname);
#if WIN32
  LONG r = (LONG)ShellExecuteA(NULL, "open", fname, NULL, NULL, SW_SHOWNORMAL);
  return r;
#else
#if 1
  char *argv[] = {GCIN_SCRIPT_DIR"/html-browser", fname, NULL};
  return g_spawn_async(NULL, argv, NULL, (GSpawnFlags)0, NULL, NULL, NULL, NULL) ? 0 : -1;
#else
  GError *error;
  error = NULL;
  gtk_show_uri (gdk_screen_get_default (),  fname, gtk_get_current_event_time (), &error);

  return 0;
#endif
#endif
}

