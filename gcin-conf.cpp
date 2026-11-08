#include "os-dep.h"
#include "gcin.h"
#if UNIX
#include <pwd.h>
#endif
#if UNIX
#include <dirent.h>
#include <X11/Xatom.h>
#else
#include <shellapi.h>
#include <shlobj.h>
#include <io.h>
#endif

#if !CLIENT_LIB
#if WIN32
char *TableDir;
void init_gcin_program_files();
#else
char *TableDir=GCIN_TABLE_DIR;
#endif

void init_TableDir()
{
  char *dname;
  if ((dname=getenv("GCIN_TABLE_DIR"))) {
    if (strlen(dname) >= GCIN_PATH_MAX)
      p_err("GCIN_TABLE_DIR is longer than %d bytes", GCIN_PATH_MAX - 1);
    TableDir = dname;
    return;
  }

#if WIN32
  char tt[MAX_PATH];
  init_gcin_program_files();

  sprintf_s(tt, sizeof(tt), "%s\\table", gcin_program_files_path);
  TableDir=strdup(tt);
  dbg("%s\n", TableDir);
#endif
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
#if WIN32
  char appdata[MAX_PATH];
  SHGetFolderPathA(NULL,CSIDL_APPDATA, NULL, SHGFP_TYPE_CURRENT, appdata);
  put_path(tt, g_build_filename(appdata, "gcin", NULL));
#else
    const char *home = getenv("HOME");
    if (!home || !home[0]) {
      struct passwd *pw = getpwuid(getuid());
      home = pw ? pw->pw_dir : NULL;
    }

    if (!home || !home[0])
      p_err("HOME is unset");

    put_path(tt, g_build_filename(home, ".gcin", NULL));
#endif
}


gboolean get_gcin_user_fname_(char *name, char fname[])
{
  get_gcin_dir_(fname);
  put_path(fname, g_build_filename(fname, name, NULL));
#if UNIX
  return access(fname, R_OK)==0;
#else
  return (_access(fname, 04) >=0);
#endif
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

  get_gcin_conf_fname(name, fname);

  if ((fp=fopen(fname,"wb"))==NULL) {
    p_err("cannot create %s", fname);
  }

  fprintf(fp, "%s", str);
  fclose(fp);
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

#if UNIX
char *get_gcin_xim_name()
{
  char *xim_name;
  static char sstr[32]="gcin";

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
#endif
