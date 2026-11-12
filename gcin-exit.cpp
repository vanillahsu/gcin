#include "gcin.h"
#include "gcin-im-client.h"

int main()
{
  gdk_init(NULL, NULL);

  Display *dpy = GDK_DISPLAY();
  if (find_gcin_window(dpy)==None)
    return 0;
  send_gcin_message(dpy, GCIN_EXIT_MESSAGE);

  return 0;
}
