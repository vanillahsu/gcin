// Anthy's settings, which gcin-tools' setup window writes to
// ~/.gcin/config/anthy.conf and the module reads again when nothing is being
// converted. The selection keys and the Chinese/English key are gcin's own.
#ifndef ANTHY_CONF_H
#define ANTHY_CONF_H

#include <glib.h>

#define ANTHY_CONF "anthy.conf"

// what , and . type
enum {
  ANTHY_PUNCT_TOUTEN_KUTEN,     // 、。
  ANTHY_PUNCT_COMMA_PERIOD,     // ，．
  ANTHY_PUNCT_COMMA_KUTEN,      // ，。
  ANTHY_PUNCT_N
};

typedef struct {
  int punctuation;              // ANTHY_PUNCT_*
  gboolean katakana;            // romaji shows as katakana, rather than hiragana
} AnthyConf;

// newly allocated
char *anthy_conf_path();

// the defaults where the file or a key is missing
void anthy_conf_load(AnthyConf *conf);
gboolean anthy_conf_save(const AnthyConf *conf);

// starts kasumi, Anthy's dictionary tool; FALSE when it is not installed
gboolean anthy_dictionary_tool(gboolean add_word);

#endif
