#include "gcin.h"
#include <sys/stat.h>
#if UNIX
#include <limits.h>
#endif

#if UNIX
int gcin_copy_file(char *from, char *to)
{
  char *data = NULL;
  gsize len = 0;
  gboolean ok = g_file_get_contents(from, &data, &len, NULL) &&
                g_file_set_contents(to, data, len, NULL);
  g_free(data);
  return ok;
}
#endif

void update_table_file(char *name, int version)
{
#if UNIX
  char fname_user[GCIN_PATH_MAX];
  char fname_version[GCIN_PATH_MAX];
  char fname_sys[GCIN_PATH_MAX];
  char version_name[PATH_MAX];

  strcat(strcpy(version_name, name), ".version");
  get_gcin_user_fname(version_name, fname_version);
  get_gcin_user_fname(name, fname_user);
  get_sys_table_file_name(name, fname_sys);

  FILE *fp;
  if ((fp=fopen(fname_version, "r"))) {
    int ver=0;
    fscanf(fp, "%d", &ver);
    fclose(fp);

    if (ver >= version)
      return;
  }

  char fname_old[PATH_MAX + 8];
  snprintf(fname_old, sizeof(fname_old), "%s.old", fname_user);

  if (rename(fname_user, fname_old) || !gcin_copy_file(fname_sys, fname_user))
    return;

  if ((fp=fopen(fname_version, "w"))) {
    fprintf(fp, "%d\n", version);
    fclose(fp);
  }
#endif
}
