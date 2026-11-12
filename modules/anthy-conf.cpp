// Reads and writes Anthy's settings; see anthy-conf.h.
// Compiled as C, into the module, which gcin-tools loads too.

#include <string.h>
#include <glib/gstdio.h>

#include "anthy-conf.h"

#define GROUP "anthy"

static const char *const punctuation_names[ANTHY_PUNCT_N] = {
  "touten-kuten", "comma-period", "comma-kuten",
};

char *anthy_conf_path()
{
  const char *home = g_getenv("HOME") ? g_getenv("HOME") : "";
  return g_build_filename(home, ".gcin", "config", ANTHY_CONF, NULL);
}

void anthy_conf_load(AnthyConf *conf)
{
  conf->punctuation = ANTHY_PUNCT_TOUTEN_KUTEN;
  conf->katakana = FALSE;

  char *path = anthy_conf_path();
  GKeyFile *kf = g_key_file_new();
  if (g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, NULL)) {
    char *s = g_key_file_get_string(kf, GROUP, "punctuation", NULL);
    int i;
    for (i = 0; s && i < ANTHY_PUNCT_N; i++)
      if (!strcmp(s, punctuation_names[i]))
        conf->punctuation = i;
    g_free(s);
    s = g_key_file_get_string(kf, GROUP, "kana", NULL);
    if (s)
      conf->katakana = !strcmp(s, "katakana");
    g_free(s);
  }
  g_key_file_free(kf);
  g_free(path);
}

gboolean anthy_conf_save(const AnthyConf *conf)
{
  GKeyFile *kf = g_key_file_new();
  int p = conf->punctuation >= 0 && conf->punctuation < ANTHY_PUNCT_N ? conf->punctuation : 0;
  g_key_file_set_string(kf, GROUP, "punctuation", punctuation_names[p]);
  g_key_file_set_string(kf, GROUP, "kana", conf->katakana ? "katakana" : "hiragana");

  char *path = anthy_conf_path();
  char *dir = g_path_get_dirname(path);
  g_mkdir_with_parents(dir, 0700);
  g_free(dir);
  // whole, for the module may read it at any key
  gboolean ok = g_key_file_save_to_file(kf, path, NULL);
  g_free(path);
  g_key_file_free(kf);
  return ok;
}

gboolean anthy_dictionary_tool(gboolean add_word)
{
  // kasumi-unicode, for anthy-unicode, installs its program as kasumi too
  char *prog = g_find_program_in_path("kasumi");
  if (!prog)
    return FALSE;
  char *argv[] = {prog, (char *)(add_word ? "-a" : NULL), NULL};
  gboolean ok = g_spawn_async(NULL, argv, NULL, G_SPAWN_DEFAULT, NULL, NULL, NULL, NULL);
  g_free(prog);
  return ok;
}
