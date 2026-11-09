// 好打注音's settings, which gcin-tools' setup window writes to
// ~/.gcin/config/guanyinma.json and the module reads when it opens a session.
// The keyboard and the selection keys are gcin's phonetic ones.
#ifndef GUANYINMA_CONF_H
#define GUANYINMA_CONF_H

#include <glib.h>

#define GUANYINMA_CONF "guanyinma.json"
// left by the setup window, for the module to drop what it learned
#define GUANYINMA_RESET_LEARNING "reset-learning"

#define GUANYINMA_SYLLABLES_MIN 10
#define GUANYINMA_SYLLABLES_MAX 20

typedef struct {
  gboolean traditional;                 // pick each character, rather than smart
  gboolean learning;                    // user phrases, candidate choices and bigrams
  gboolean space_opens_candidates;
  gboolean candidate_cursor_at_end;     // candidates for the reading before the cursor
  gboolean selection_returns_to_end;
  gboolean clear_composing_with_escape;
  int max_completed_syllables;          // how long the composition grows before it commits
} GuanyinmaConf;

// newly allocated paths in the home
char *guanyinma_conf_path();
char *guanyinma_home_path(const char *name);

// the defaults where the file or a key is missing
void guanyinma_conf_load(GuanyinmaConf *conf);
gboolean guanyinma_conf_save(const GuanyinmaConf *conf);

#endif
