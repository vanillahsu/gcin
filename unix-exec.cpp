#include "gcin.h"
#include <signal.h>

// File names reach the program as arguments, so no shell ever interprets them.
// The daemon ignores SIGCHLD, which would keep this from waiting for the child.
void gcin_spawn_wait(char **argv, int no_dialog)
{
  char **envp = g_get_environ();
  void (*old_chld)(int) = signal(SIGCHLD, SIG_DFL);

  // an error dialog in the child would block whoever is waiting for it
  if (no_dialog)
    envp = g_environ_setenv(envp, "NO_GTK_INIT", "", TRUE);

  if (!g_spawn_sync(NULL, argv, envp, (GSpawnFlags)0, NULL, NULL, NULL, NULL, NULL, NULL))
    fprintf(stderr, "gcin: cannot run %s\n", argv[0]);

  signal(SIGCHLD, old_chld);
  g_strfreev(envp);
}

// Starts a program and returns at once; glib reaps it, so no zombie is left.
void gcin_spawn_async(char **argv)
{
  GError *err = NULL;

  if (!g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, &err)) {
    fprintf(stderr, "gcin: cannot run %s: %s\n", argv[0], err->message);
    g_error_free(err);
  }
}

// unix_exec("tsa2d32", arg1, arg2, NULL) runs a program from gcin's bin directory
void unix_exec(char *prog, ...)
{
  char path[512];
  char *argv[16];
  int argc = 0;
  va_list args;

  snprintf(path, sizeof(path), GCIN_BIN_DIR"/%s", prog);
  argv[argc++] = path;

  va_start(args, prog);
  while (argc < 15 && (argv[argc] = va_arg(args, char *)))
    argc++;
  va_end(args);
  argv[argc] = NULL;

  // these tools only touch the display to tell the daemon to reload
  gcin_spawn_wait(argv, getenv("GCIN_NO_RELOAD") != NULL);
}
