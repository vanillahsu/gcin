#include <stdio.h>
#include <stdlib.h>
#include "os-dep.h"
#include "gcin.h"

static void exec_script(char *name, char *arg1, char *arg2)
{
  char scr[512];

  snprintf(scr, sizeof(scr), GCIN_SCRIPT_DIR"/%s", name);
  char *argv[] = {scr, arg1, arg2, NULL};
  gcin_spawn_wait(argv, FALSE);
}

void exec_setup_scripts()
{
  exec_script("gcin-user-setup", GCIN_TABLE_DIR, GCIN_BIN_DIR);
}
