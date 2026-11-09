// Reads and writes McBopomofo's settings; see mcbopomofo-conf.h.
// Compiled as C, into the module, which gcin-tools loads too.

#include <stdio.h>
#include <string.h>
#include <glib/gstdio.h>
#include <json-c/json.h>

#include "mcbopomofo-conf.h"

static const struct {
  const char *key;
  size_t offset;
} keys[] = {
  { "choose_candidate_using_space", G_STRUCT_OFFSET(McbOptions, choose_candidate_using_space) },
  { "select_phrase_after_cursor", G_STRUCT_OFFSET(McbOptions, select_phrase_after_cursor) },
  { "move_cursor_after_selection", G_STRUCT_OFFSET(McbOptions, move_cursor_after_selection) },
  { "esc_clears_buffer", G_STRUCT_OFFSET(McbOptions, esc_clears_buffer) },
  { "keep_invalid_syllable", G_STRUCT_OFFSET(McbOptions, keep_invalid_syllable) },
  { "put_lowercase_to_buffer", G_STRUCT_OFFSET(McbOptions, put_lowercase_to_buffer) },
  { "half_width_punctuation", G_STRUCT_OFFSET(McbOptions, half_width_punctuation) },
  { "repeated_punctuation_selects", G_STRUCT_OFFSET(McbOptions, repeated_punctuation_selects) },
};
#define KEYS_N (sizeof(keys) / sizeof(keys[0]))

static const char *const ctrl_enter[MCB_CTRL_ENTER_N] = {
  "disabled", "bpmf_reading", "html_ruby", "hanyu_pinyin", "braille_unicode", "braille_ascii",
};

char *mcbopomofo_conf_path()
{
  return g_build_filename(g_getenv("HOME") ? g_getenv("HOME") : "", ".gcin", "config", MCBOPOMOFO_CONF, NULL);
}

void mcbopomofo_conf_load(McbOptions *o)
{
  mcb_default_options(o);
  char *path = mcbopomofo_conf_path();
  json_object *root = json_object_from_file(path);
  g_free(path);
  if (!root)
    return;
  if (json_object_is_type(root, json_type_object)) {
    json_object *v;
    size_t i;
    for (i = 0; i < KEYS_N; i++)
      if (json_object_object_get_ex(root, keys[i].key, &v) && json_object_is_type(v, json_type_boolean))
        G_STRUCT_MEMBER(int, o, keys[i].offset) = json_object_get_boolean(v);
    if (json_object_object_get_ex(root, "ctrl_enter", &v) && json_object_is_type(v, json_type_string))
      for (i = 0; i < MCB_CTRL_ENTER_N; i++)
        if (!strcmp(json_object_get_string(v), ctrl_enter[i]))
          o->ctrl_enter = i;
  }
  json_object_put(root);
}

gboolean mcbopomofo_conf_save(const McbOptions *o)
{
  json_object *root = json_object_new_object();
  size_t i;
  for (i = 0; i < KEYS_N; i++)
    json_object_object_add(root, keys[i].key,
      json_object_new_boolean(G_STRUCT_MEMBER(int, o, keys[i].offset)));
  int c = o->ctrl_enter >= 0 && o->ctrl_enter < MCB_CTRL_ENTER_N ? o->ctrl_enter : 0;
  json_object_object_add(root, "ctrl_enter", json_object_new_string(ctrl_enter[c]));

  // whole, for the module may read it at any key
  char *path = mcbopomofo_conf_path();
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
