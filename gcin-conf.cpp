#include "os-dep.h"
#include "gcin.h"
#include <pwd.h>
#include <dirent.h>
#include <X11/Xatom.h>

#if !CLIENT_LIB
char *TableDir=GCIN_TABLE_DIR;

void init_TableDir()
{
  char *dname;
  if ((dname=getenv("GCIN_TABLE_DIR"))) {
    if (strlen(dname) >= GCIN_PATH_MAX)
      p_err("GCIN_TABLE_DIR is longer than %d bytes", GCIN_PATH_MAX - 1);
    TableDir = dname;
    return;
  }

}


// puts a path built by glib into a GCIN_PATH_MAX buffer
static void put_path(char *out, gchar *path)
{
  if (strlen(path) >= GCIN_PATH_MAX)
    p_err("the path is longer than %d bytes: %.200s...", GCIN_PATH_MAX - 1, path);
  strcpy(out, path);
  g_free(path);
}

void gcin_path_suffix_(char out[], char *path, char *suffix)
{
  put_path(out, g_strconcat(path, suffix, NULL));
}

void get_gcin_dir_(char *tt)
{
    const char *home = getenv("HOME");
    if (!home || !home[0]) {
      struct passwd *pw = getpwuid(getuid());
      home = pw ? pw->pw_dir : NULL;
    }

    if (!home || !home[0])
      p_err("HOME is unset");

    put_path(tt, g_build_filename(home, ".gcin", NULL));
}


gboolean get_gcin_user_fname_(char *name, char fname[])
{
  get_gcin_dir_(fname);
  put_path(fname, g_build_filename(fname, name, NULL));
  return access(fname, R_OK)==0;
}

void get_gcin_conf_fname_(char *name, char fname[])
{
  get_gcin_dir_(fname);
  put_path(fname, g_build_filename(fname, "config", name, NULL));
}

void get_gcin_user_or_sys_fname_(char *name, char fname[])
{
  if (!getenv("GCIN_TABLE_DIR")) {
    if (get_gcin_user_fname_(name, fname))
      return;
  }

  get_sys_table_file_name_(name, fname);
}

void get_gcin_conf_str(char *name, char **rstr, char *default_str)
{
  char fname[GCIN_PATH_MAX];
  char out[256];

  if (*rstr)
    free(*rstr);

  get_gcin_conf_fname(name, fname);

  FILE *fp;

  if ((fp=fopen(fname, "rb")) == NULL) {
    *rstr = strdup(default_str);
    return;
  }

  myfgets(out, sizeof(out), fp);
  int len = strlen(out);
  if (len && out[len-1]=='\n')
    out[len-1] = 0;

  fclose(fp);

  *rstr = strdup(out);
}

void get_gcin_conf_fstr(char *name, char rstr[], char *default_str)
{
  char *tt = NULL;
  get_gcin_conf_str(name, &tt, default_str);
  g_strlcpy(rstr, tt, MAX_GCIN_STR);
  free(tt);
}

int get_gcin_conf_int(char *name, int default_value)
{
  char tt[MAX_GCIN_STR];
  char default_value_str[MAX_GCIN_STR];

  sprintf(default_value_str, "%d", default_value);
  get_gcin_conf_fstr(name, tt, default_value_str);

  return atoi(tt);
}


void save_gcin_conf_str(char *name, char *str)
{
  FILE *fp;
  char fname[GCIN_PATH_MAX];
  char tmp[GCIN_PATH_MAX + 32];

  get_gcin_conf_fname(name, fname);
  snprintf(tmp, sizeof(tmp), "%s.tmp.%ld", fname, (long)getpid());

  if ((fp=fopen(tmp,"wb"))==NULL) {
    p_err("cannot create %s", tmp);
  }

  size_t len = strlen(str);
  int ok = (len == 0 || fwrite(str, 1, len, fp) == len) && fclose(fp) == 0;
  if (!ok) {
    unlink(tmp);
    p_err("cannot write %s", fname);
  }

  if (rename(tmp, fname) < 0) {
    unlink(tmp);
    p_err("cannot rename %s to %s", tmp, fname);
  }
}


void save_gcin_conf_int(char *name, int val)
{
  char tt[16];

  sprintf(tt, "%d", val);
  save_gcin_conf_str(name, tt);
}

void get_sys_table_file_name_(char *name, char fname[])
{
  put_path(fname, g_build_filename(TableDir, name, NULL));
}
#endif

char *get_gcin_xim_name()
{
  char *xim_name;
  static char sstr[32];
  strcpy(sstr, "gcin");

  if ((xim_name=getenv("XMODIFIERS"))) {
    static char find[] = "@im=";
    char *p = strstr(xim_name, find);
    if (!p)
      return sstr;
    p += strlen(find);
    strncpy(sstr, p, sizeof(sstr));
    sstr[sizeof(sstr) - 1]=0;

    if ((p=strchr(sstr, '.')))
      *p=0;

//    dbg("Try to use name from XMODIFIERS=@im=%s\n", sstr);
  }

  return sstr;
}

Atom get_gcin_atom(Display *dpy)
{
  char *xim_name = get_gcin_xim_name();
  char tt[128];

  snprintf(tt, sizeof(tt), "GCIN_ATOM_%s", xim_name);

  Atom atom = XInternAtom(dpy, tt, False);

  return atom;
}
