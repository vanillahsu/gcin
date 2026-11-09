// McBopomofo's engine behind a C interface, so that the gcin module, which is
// compiled as C, does not see C++. Strings are UTF-8 and stay valid until the
// next call.
#ifndef MCBOPOMOFO_CORE_H
#define MCBOPOMOFO_CORE_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct McbCore McbCore;

enum {
  MCB_KEY_ASCII,  // ascii holds the character, or one of the codes below
  MCB_KEY_LEFT,
  MCB_KEY_RIGHT,
  MCB_KEY_UP,
  MCB_KEY_DOWN,
  MCB_KEY_HOME,
  MCB_KEY_END,
  MCB_KEY_PAGE_UP,
  MCB_KEY_PAGE_DOWN,
  MCB_KEY_OTHER,  // a key McBopomofo has no name for
};

// ascii codes McBopomofo gives these keys
#define MCB_TAB 9
#define MCB_BACKSPACE 8
#define MCB_RETURN 13
#define MCB_ESC 27
#define MCB_SPACE 32
#define MCB_DELETE 127

// data_dir holds data/mcbopomofo-data.txt and the other tables; what the user
// adds goes to user_dir, which must exist. NULL if the tables cannot be loaded.
McbCore *mcb_new(const char *data_dir, const char *user_dir);
void mcb_free(McbCore *core);

// gcin's names: zo, et, hsu, et26, ibm, pinyin; others give the standard layout
void mcb_set_layout(McbCore *core, const char *gcin_kbm_name);
// the keys that pick the candidates of a page, which has as many
void mcb_set_selection_keys(McbCore *core, const char *keys);

// what gcin-tools' window sets; McBopomofo's defaults are all 0 but the first
typedef struct {
  int choose_candidate_using_space;   // Space opens the candidates, Shift-Space types a space
  int select_phrase_after_cursor;     // the candidates replace the phrase after the cursor
  int move_cursor_after_selection;    // and the cursor goes after it
  int esc_clears_buffer;
  int keep_invalid_syllable;          // a reading that is no syllable stays, to be mended
  int put_lowercase_to_buffer;        // Shift with a letter puts it in lowercase in the buffer
  int half_width_punctuation;
  int repeated_punctuation_selects;   // the punctuation key again picks the next candidate
  int ctrl_enter;                     // what Ctrl-Enter commits; MCB_CTRL_ENTER_*
} McbOptions;

enum {
  MCB_CTRL_ENTER_DISABLED,
  MCB_CTRL_ENTER_BPMF_READING,
  MCB_CTRL_ENTER_HTML_RUBY,
  MCB_CTRL_ENTER_HANYU_PINYIN,
  MCB_CTRL_ENTER_BRAILLE_UNICODE,
  MCB_CTRL_ENTER_BRAILLE_ASCII,
  MCB_CTRL_ENTER_N,
};

void mcb_default_options(McbOptions *options);
void mcb_set_options(McbCore *core, const McbOptions *options);

// 1 if the key was used
int mcb_key(McbCore *core, int name, int ascii, int shift, int ctrl, int numpad);

// the text to commit since the last call, or ""
const char *mcb_take_commit(McbCore *core);
int mcb_is_empty(McbCore *core);
// the composing buffer and the cursor in characters
const char *mcb_buffer(McbCore *core, int *cursor);
const char *mcb_tooltip(McbCore *core);

// the page of candidates, when they are shown
int mcb_candidate_count(McbCore *core);
const char *mcb_candidate(McbCore *core, int index);
int mcb_candidate_highlight(McbCore *core);
int mcb_has_prev_page(McbCore *core);
int mcb_has_next_page(McbCore *core);
void mcb_prev_page(McbCore *core);
void mcb_next_page(McbCore *core);
// picks a candidate of the page, as its selection key does
void mcb_select(McbCore *core, int index);

// commits what is being composed and starts over
void mcb_flush(McbCore *core);
// drops what is being composed
void mcb_reset(McbCore *core);
// reads the user's phrase files again if they changed
void mcb_reload_user_phrases(McbCore *core);

#ifdef __cplusplus
}
#endif

#endif
