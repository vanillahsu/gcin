#include <pwd.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <errno.h>
#include "gcin.h"

char *get_gcin_xim_name();

// The socket is open to anyone who can reach it, so its directory must be ours alone.
static gboolean make_private_dir(char *dir)
{
  struct stat st;

  if (mkdir(dir, 0700) < 0 && errno != EEXIST)
    return FALSE;

  return !lstat(dir, &st) && S_ISDIR(st.st_mode) && st.st_uid == getuid() && !(st.st_mode & 077);
}

// A name that cannot be picked in /tmp by another user comes first. Anyone can create
// /tmp/gcin-<user> ahead of its owner, which is why the home directory is the last resort.
static gboolean get_sock_dir(char *dir, int dirN, char *user)
{
  // sockaddr_un.sun_path is about 108 bytes
#define GCIN_MAX_SOCK_DIR 60
  struct stat st;
  char *runtime = getenv("XDG_RUNTIME_DIR");

  if (runtime && runtime[0]=='/' && strlen(runtime) < GCIN_MAX_SOCK_DIR &&
      !lstat(runtime, &st) && S_ISDIR(st.st_mode) && st.st_uid == getuid() && !(st.st_mode & 022)) {
    snprintf(dir, dirN, "%s/gcin", runtime);
    if (make_private_dir(dir))
      return TRUE;
  }

  snprintf(dir, dirN, "/tmp/gcin-%s", user);
  if (make_private_dir(dir))
    return TRUE;
  fprintf(stderr, "gcin: cannot use %s, please check its owner and permissions\n", dir);

  char *home = getenv("HOME");
  if (home && home[0]=='/' && strlen(home) < GCIN_MAX_SOCK_DIR) {
    snprintf(dir, dirN, "%s/.gcin", home);
    mkdir(dir, 0700);
    snprintf(dir, dirN, "%s/.gcin/run", home);
    if (make_private_dir(dir))
      return TRUE;
  }

  return FALSE;
}

static void slash_to_underscore(char *s)
{
  for(; *s; s++)
    if (*s=='/')
      *s='_';
}

void get_gcin_im_srv_sock_path(char *outstr, int outstrN)
{
  char *disp = getenv("DISPLAY");
  int my_uid = getuid();

  if (!disp || !strcmp(disp, ":0"))
    disp = ":0.0";

  char tdisp[64];
  snprintf(tdisp, sizeof(tdisp), "%s", disp);

  if (!strchr(disp, ':'))
      strncat(tdisp, ":0", sizeof(tdisp) - strlen(tdisp) - 1);
  if (!strchr(disp, '.'))
      strncat(tdisp, ".0", sizeof(tdisp) - strlen(tdisp) - 1);

  char my_dir[128], user[32], xim_name[32];

  struct passwd *pw = getpwuid(my_uid);
  if (pw)
    snprintf(user, sizeof(user), "%s", pw->pw_name);
  else
    snprintf(user, sizeof(user), "%d", my_uid);

  if (!get_sock_dir(my_dir, sizeof(my_dir), user)) {
    outstr[0] = 0;
    return;
  }

  // these come from the environment and end up in a file name
  snprintf(xim_name, sizeof(xim_name), "%s", get_gcin_xim_name());
  slash_to_underscore(tdisp);
  slash_to_underscore(xim_name);

  snprintf(outstr,outstrN, "%s/socket-%s-%s", my_dir, tdisp, xim_name);
}


Atom get_gcin_addr_atom(Display *dpy)
{
  if (!dpy) {
    dbg("dpy is null\n");
    return 0;
  }

  char *xim_name = get_gcin_xim_name();
  char tt[128];

  snprintf(tt, sizeof(tt), "GCIN_ADDR_ATOM_%s", xim_name);

  Atom atom = XInternAtom(dpy, tt, False);

  return atom;
}



Atom get_gcin_sockpath_atom(Display *dpy)
{
  if (!dpy) {
    dbg("dpy is null\n");
    return 0;
  }

  char *xim_name = get_gcin_xim_name();
  char tt[128];

  snprintf(tt, sizeof(tt), "GCIN_SOCKPATH_ATOM_%s", xim_name);

  Atom atom = XInternAtom(dpy, tt, False);

  return atom;
}
