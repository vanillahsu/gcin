#include "gcin.h"
#include "gtab.h"
#include "config.h"
#include <signal.h>


int html_browser(char *fname)
{
dbg("html_browser %s\n", fname);
#if 1
  char *argv[] = {GCIN_SCRIPT_DIR"/html-browser", fname, NULL};
  return g_spawn_async(NULL, argv, NULL, (GSpawnFlags)0, NULL, NULL, NULL, NULL) ? 0 : -1;
#else
  GError *error;
  error = NULL;
  gtk_show_uri (gdk_screen_get_default (),  fname, gtk_get_current_event_time (), &error);

  return 0;
#endif
}

