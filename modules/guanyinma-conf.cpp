// Reads and writes 好打注音's settings; see guanyinma-conf.h.
// Compiled as C, into the module, which gcin-tools loads too.

#include <stdio.h>
#include <string.h>
#include <glib/gstdio.h>
#include <json-c/json.h>

#include "guanyinma-conf.h"

static const char *home()
{
  return g_getenv("HOME") ? g_getenv("HOME") : "";
}

char *guanyinma_conf_path()
{
  return g_build_filename(home(), ".gcin", "config", GUANYINMA_CONF, NULL);
}

char *guanyinma_home_path(const char *name)
{
  return g_build_filename(home(), ".gcin", "guanyinma", name, NULL);
}

static void get_bool(json_object *root, const char *key, gboolean *v)
{
  json_object *o;
  if (json_object_object_get_ex(root, key, &o) && json_object_is_type(o, json_type_boolean))
    *v = json_object_get_boolean(o);
}

void guanyinma_conf_load(GuanyinmaConf *conf)
{
  conf->traditional = FALSE;
  conf->learning = TRUE;
  conf->space_opens_candidates = TRUE;
  conf->candidate_cursor_at_end = FALSE;
  conf->selection_returns_to_end = FALSE;
  conf->clear_composing_with_escape = FALSE;
  conf->max_completed_syllables = GUANYINMA_SYLLABLES_MIN;

  char *path = guanyinma_conf_path();
  json_object *root = json_object_from_file(path);
  g_free(path);
  if (!root)
    return;
  if (json_object_is_type(root, json_type_object)) {
    json_object *o;
    if (json_object_object_get_ex(root, "method", &o) && json_object_is_type(o, json_type_string))
      conf->traditional = !strcmp(json_object_get_string(o), "traditional");
    get_bool(root, "learning", &conf->learning);
    get_bool(root, "space_opens_candidates", &conf->space_opens_candidates);
    get_bool(root, "candidate_cursor_at_end", &conf->candidate_cursor_at_end);
    get_bool(root, "selection_returns_to_end", &conf->selection_returns_to_end);
    get_bool(root, "clear_composing_with_escape", &conf->clear_composing_with_escape);
    if (json_object_object_get_ex(root, "max_completed_syllables", &o) && json_object_is_type(o, json_type_int)) {
      int n = json_object_get_int(o);
      if (n >= GUANYINMA_SYLLABLES_MIN && n <= GUANYINMA_SYLLABLES_MAX)
        conf->max_completed_syllables = n;
    }
  }
  json_object_put(root);
}

gboolean guanyinma_conf_save(const GuanyinmaConf *conf)
{
  json_object *root = json_object_new_object();
  json_object_object_add(root, "method", json_object_new_string(conf->traditional ? "traditional" : "smart"));
  json_object_object_add(root, "learning", json_object_new_boolean(conf->learning));
  json_object_object_add(root, "space_opens_candidates", json_object_new_boolean(conf->space_opens_candidates));
  json_object_object_add(root, "candidate_cursor_at_end", json_object_new_boolean(conf->candidate_cursor_at_end));
  json_object_object_add(root, "selection_returns_to_end", json_object_new_boolean(conf->selection_returns_to_end));
  json_object_object_add(root, "clear_composing_with_escape", json_object_new_boolean(conf->clear_composing_with_escape));
  json_object_object_add(root, "max_completed_syllables", json_object_new_int(conf->max_completed_syllables));

  // whole, for the module may read it at any key
  char *path = guanyinma_conf_path();
  char *dir = g_path_get_dirname(path);
  g_mkdir_with_parents(dir, 0700);
  g_free(dir);
  char *tmp = g_strconcat(path, ".tmp", NULL);
  gboolean ok = json_object_to_file_ext(tmp, root, JSON_C_TO_STRING_PRETTY) == 0 && g_rename(tmp, path) == 0;
  if (!ok)
    g_unlink(tmp);
  g_free(tmp);
  g_free(path);
  json_object_put(root);
  return ok;
}
