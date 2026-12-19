// 好打注音 for gcin, from Guanyinma (觀音嬤), the input core of chichi77 KeyKey
// (琦琦輸入法). Guanyinma is written in Rust and has a C interface that takes
// and returns JSON: each key is an operation, and each answer is the whole
// state of the session, with what the key committed. This file maps X keys to
// operations, shows the composition in its window and the candidates in tsin's
// selection window.
//
// It is compiled as C, as gcin's other modules are, and uses only what gcin
// passes in GCIN_module_main_functions, so that gcin-tools can load it too.

#include <sys/stat.h>
#include <unistd.h>
#include <X11/keysym.h>
#include <json-c/json.h>
#include <guanyinma.h>

#include "gcin.h"
#include "pho.h"
#include "gst.h"
#include "im-client/gcin-im-client-attr.h"
#include "win1.h"
#include "gcin-module.h"
#include "gcin-module-cb.h"
#include "guanyinma-conf.h"

static GCIN_module_main_functions gmf;
static GuanyinmaSession *session;
// when the settings the session was opened with were written
static time_t conf_mtime, kbm_mtime;
static GtkWidget *win, *label_text;

// what the last answer showed
static char *text;          // the composition with the reading being typed
static int cursor;          // in characters
static json_object *cands;  // the candidates of the page, or NULL
static int page, page_count;
static int highlight;       // in cands, or -1

static void show_state();

static gboolean composing()
{
  return (text && *text) || cands;
}

static void apply(json_object *op);

static json_object *operation(const char *type)
{
  json_object *op = json_object_new_object();
  json_object_object_add(op, "type", json_object_new_string(type));
  return op;
}

static void key_op(const char *name)
{
  json_object *op = operation("key");
  json_object_object_add(op, "key", json_object_new_string(name));
  apply(op);
}

static gboolean select_idx(int c)
{
  json_object *op = operation("select");
  json_object_object_add(op, "index", json_object_new_int(c));
  apply(op);
  show_state();
  return TRUE;
}

static void prev_page()
{
  key_op("page_up");
  show_state();
}

static void next_page()
{
  key_op("page_down");
  show_state();
}

static gboolean handled, send_return;

// keeps the state the answer shows and sends what it commits
static void take(const char *json)
{
  json_object *root = json_tokener_parse(json);
  if (!root)
    return;

  json_object *v, *effects;
  g_free(text);
  text = g_strdup(json_object_object_get_ex(root, "visible_text", &v) ? json_object_get_string(v) : "");
  cursor = json_object_object_get_ex(root, "cursor", &v) ? json_object_get_int(v) : 0;
  page = json_object_object_get_ex(root, "page", &v) ? json_object_get_int(v) : 0;
  page_count = json_object_object_get_ex(root, "page_count", &v) ? json_object_get_int(v) : 0;
  highlight = json_object_object_get_ex(root, "highlight", &v) && v ? json_object_get_int(v) : -1;

  if (cands)
    json_object_put(cands);
  cands = NULL;
  if (json_object_object_get_ex(root, "displayed_candidates", &v) && json_object_array_length(v))
    cands = json_object_get(v);

  handled = send_return = FALSE;
  if (json_object_object_get_ex(root, "effects", &effects)) {
    if (json_object_object_get_ex(effects, "commit", &v) && *json_object_get_string(v))
      gmf.mf_send_text((char *)json_object_get_string(v));
    if (json_object_object_get_ex(effects, "handled", &v))
      handled = json_object_get_boolean(v);
    if (json_object_object_get_ex(effects, "send_return", &v))
      send_return = json_object_get_boolean(v);
  }
  json_object_put(root);
}

static void apply(json_object *op)
{
  handled = send_return = FALSE;
  if (!session) {
    json_object_put(op);
    return;
  }

  const char *json = json_object_to_json_string_ext(op, JSON_C_TO_STRING_PLAIN);
  GuanyinmaResult *result = NULL;
  if (guanyinma_session_apply(session, (const uint8_t *)json, strlen(json), &result) == GUANYINMA_OK) {
    size_t n = 0;
    guanyinma_result_json(result, NULL, 0, &n);
    char *out = (char *)g_malloc(n);
    if (guanyinma_result_json(result, (uint8_t *)out, n, &n) == GUANYINMA_OK)
      take(out);
    g_free(out);
    guanyinma_result_close(&result);
  } else {
    char err[256];
    size_t n;
    if (guanyinma_last_error((uint8_t *)err, sizeof(err), &n) != GUANYINMA_OK)
      strcpy(err, "?");
    fprintf(stderr, "gcin: guanyinma: %s: %s\n", json, err);
  }
  json_object_put(op);
}

// characters of the private use areas, which the fonts do not have
static int32_t accept_candidate(void *context, const uint8_t *s, size_t len)
{
  const char *p = (const char *)s, *end = p + len;
  while (p < end) {
    gunichar c = g_utf8_get_char_validated(p, end - p);
    if (c == (gunichar)-1 || c == (gunichar)-2)
      break;
    if ((c >= 0xe000 && c <= 0xf8ff) || c >= 0xf0000)
      return 0;
    const char *next = g_utf8_find_next_char(p, end);
    if (!next)
      break;
    p = next;
  }
  return 1;
}

// gcin's name of the phonetic keyboard to Guanyinma's
static const char *layout_name(const char *kbm)
{
  if (!strcmp(kbm, "hsu"))
    return "hsu";
  if (!strcmp(kbm, "et"))
    return "eten";
  if (!strcmp(kbm, "et26"))
    return "eten26";
  if (!strcmp(kbm, "pinyin"))
    return "hanyu_pinyin";
  return "standard";
}

static time_t mtime(const char *path)
{
  struct stat st;
  return stat(path, &st) ? 0 : st.st_mtime;
}

static char *kbm_path()
{
  const char *home = getenv("HOME") ? getenv("HOME") : "";
  return g_build_filename(home, ".gcin", "config", PHONETIC_KEYBOARD, NULL);
}

// What it learned goes, with SQLite's files beside it, when the setup window asks.
static void reset_learning(const char *user)
{
  char *mark = guanyinma_home_path(GUANYINMA_RESET_LEARNING);
  if (!access(mark, F_OK)) {
    static const char *const ext[] = { "", "-wal", "-shm", "-journal" };
    int i;
    for (i = 0; i < 4; i++) {
      char *f = g_strconcat(user, ext[i], NULL);
      unlink(f);
      g_free(f);
    }
    unlink(mark);
  }
  g_free(mark);
}

static gboolean session_open()
{
  const char *model = GCIN_GUANYINMA_DATA_DIR "/KeyKey.db";
  if (access(model, R_OK)) {
    gmf.mf_box_warn("Guanyinma's model is not in " GCIN_GUANYINMA_DATA_DIR);
    return FALSE;
  }

  const char *home = getenv("HOME") ? getenv("HOME") : "";
  // "zo 123456789 1 1": gcin's phonetic keyboard and its selection keys
  char *path = kbm_path();
  kbm_mtime = mtime(path);
  char kbm[32] = "zo", keys[33] = "123456789";
  FILE *fp = fopen(path, "r");
  if (fp) {
    char line[256];
    if (fgets(line, sizeof(line), fp))
      sscanf(line, "%31s %32s", kbm, keys);
    fclose(fp);
  }
  g_free(path);

  // what it learns goes here
  char *dir = g_build_filename(home, ".gcin", "guanyinma", NULL);
  g_mkdir_with_parents(dir, 0700);
  char *user = g_build_filename(dir, "guanyinma-user.db", NULL);
  g_free(dir);
  reset_learning(user);

  GuanyinmaConf conf;
  char *conf_path = guanyinma_conf_path();
  conf_mtime = mtime(conf_path);
  g_free(conf_path);
  guanyinma_conf_load(&conf);

  json_object *config = json_object_new_object();
  json_object_object_add(config, "method", json_object_new_string(conf.traditional ? "traditional" : "smart"));
  json_object_object_add(config, "profile", json_object_new_string("desktop"));
  json_object_object_add(config, "layout", json_object_new_string(layout_name(kbm)));
  json_object_object_add(config, "user_database", json_object_new_string(user));
  json_object *learning = json_object_new_object();
  json_object_object_add(learning, "user_phrases", json_object_new_boolean(conf.learning));
  json_object_object_add(learning, "candidate_overrides", json_object_new_boolean(conf.learning));
  json_object_object_add(learning, "bigrams", json_object_new_boolean(conf.learning));
  json_object_object_add(config, "learning", learning);
  json_object *smart = json_object_new_object();
  json_object_object_add(smart, "candidate_selection_keys", json_object_new_string(keys));
  json_object_object_add(smart, "space_opens_candidates", json_object_new_boolean(conf.space_opens_candidates));
  json_object_object_add(smart, "candidate_cursor_at_end", json_object_new_boolean(conf.candidate_cursor_at_end));
  json_object_object_add(smart, "selection_returns_to_end", json_object_new_boolean(conf.selection_returns_to_end));
  json_object_object_add(smart, "clear_composing_with_escape", json_object_new_boolean(conf.clear_composing_with_escape));
  json_object_object_add(smart, "max_completed_syllables", json_object_new_int(conf.max_completed_syllables));
  json_object_object_add(config, "smart", smart);
  json_object_object_add(config, "traditional_selection_keys", json_object_new_string(keys));
  g_free(user);

  const char *json = json_object_to_json_string_ext(config, JSON_C_TO_STRING_PLAIN);
  int st = guanyinma_session_open_with_candidate_filter((const uint8_t *)model, strlen(model),
    (const uint8_t *)json, strlen(json), accept_candidate, NULL, &session);
  json_object_put(config);
  if (st != GUANYINMA_OK) {
    char err[256];
    size_t n;
    if (guanyinma_last_error((uint8_t *)err, sizeof(err), &n) != GUANYINMA_OK)
      strcpy(err, "?");
    gmf.mf_box_warn("Guanyinma cannot start: %s", err);
    session = NULL;
    return FALSE;
  }
  return TRUE;
}

int module_init_win(GCIN_module_main_functions *funcs)
{
  gmf = *funcs;
  gmf.mf_set_tsin_pho_mode();
  gmf.mf_set_win1_cb((cb_selec_by_idx_t)select_idx, prev_page, next_page);

  if (win)
    return TRUE;

  if (guanyinma_abi_version() != 1) {
    gmf.mf_box_warn("Guanyinma's C interface is not version 1");
    return FALSE;
  }
  if (!session && !session_open())
    return FALSE;

  win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_resizable(GTK_WINDOW(win), FALSE);
  gtk_widget_realize(win);
  gmf.mf_set_no_focus(win);

  label_text = gtk_label_new(NULL);
  gtk_container_add(GTK_CONTAINER(win), label_text);
  gtk_widget_show(label_text);

  gmf.mf_init_tsin_selection_win();
  module_change_font_size();
  module_hide_win();
  return TRUE;
}

// the composition with the character at the cursor, or a space after the end, highlighted
static void show_text()
{
  const char *at = g_utf8_offset_to_pointer(text, MIN(cursor, g_utf8_strlen(text, -1)));
  const char *after = *at ? g_utf8_next_char(at) : at;

  char *head = g_markup_escape_text(text, at - text);
  char *cur = *at ? g_markup_escape_text(at, after - at) : g_strdup(" ");
  char *tail = g_markup_escape_text(after, -1);
  char *markup = g_strdup_printf("%s<span background=\"%s\" foreground=\"%s\">%s</span>%s", head,
                                 *gmf.mf_tsin_cursor_color, *gmf.mf_gcin_win_color_fg, cur, tail);
  gtk_label_set_markup(GTK_LABEL(label_text), markup);
  g_free(head);
  g_free(cur);
  g_free(tail);
  g_free(markup);
}

static void show_candidates()
{
  gmf.mf_clear_sele();
  if (!cands) {
    gmf.mf_hide_selections_win();
    return;
  }

  // the selection window marks tsin's menu index, which the highlight borrows
  TSIN_ST *tss = gmf.mf_tss;
  int sel_pho = tss->sel_pho, menu_idx = tss->pho_menu_idx;
  tss->sel_pho = highlight >= 0;
  tss->pho_menu_idx = highlight;
  int i, n = json_object_array_length(cands);
  for (i = 0; i < n; i++)
    gmf.mf_set_sele_text(i, (char *)json_object_get_string(json_object_array_get_idx(cands, i)), -1);
  tss->sel_pho = sel_pho;
  tss->pho_menu_idx = menu_idx;
  if (page > 0)
    gmf.mf_disp_arrow_up();
  if (page + 1 < page_count)
    gmf.mf_disp_arrow_down();

  int x = *gmf.mf_win_x, y;
  if (gmf.mf_gcin_edit_display_ap_only())
    y = *gmf.mf_win_y;
  else
    y = *gmf.mf_win_y + *gmf.mf_win_yl;
  gmf.mf_disp_selections(x, y);
}

static void show_state()
{
  if (!composing()) {
    module_hide_win();
    return;
  }
  show_text();
  module_show_win();
  show_candidates();
}

// Guanyinma's name for an X key that is not a character
static const char *key_name(int kv)
{
  switch (kv) {
    case XK_BackSpace: return "backspace";
    case XK_Return:
    case XK_KP_Enter: return "return";
    case XK_Escape: return "escape";
    case XK_Tab:
    case XK_ISO_Left_Tab: return "tab";
    case XK_Delete:
    case XK_KP_Delete: return "delete";
    case XK_space:
    case XK_KP_Space: return "space";
    case XK_Left:
    case XK_KP_Left: return "left";
    case XK_Right:
    case XK_KP_Right: return "right";
    case XK_Up:
    case XK_KP_Up: return "up";
    case XK_Down:
    case XK_KP_Down: return "down";
    case XK_Home:
    case XK_KP_Home: return "home";
    case XK_End:
    case XK_KP_End: return "end";
    case XK_Prior:
    case XK_KP_Prior: return "page_up";
    case XK_Next:
    case XK_KP_Next: return "page_down";
  }
  return NULL;
}

// the character of a key of the keypad
static int keypad_char(int kv)
{
  if (kv >= XK_KP_0 && kv <= XK_KP_9)
    return '0' + kv - XK_KP_0;
  switch (kv) {
    case XK_KP_Decimal: return '.';
    case XK_KP_Add: return '+';
    case XK_KP_Subtract: return '-';
    case XK_KP_Multiply: return '*';
    case XK_KP_Divide: return '/';
  }
  return 0;
}

// Between compositions, a session opened with what gcin-tools has since changed is
// opened again. A stat or three a key is cheap next to the engine's work.
static void reload_if_changed()
{
  if (!session || composing())
    return;
  char *conf_path = guanyinma_conf_path(), *kbm = kbm_path();
  char *mark = guanyinma_home_path(GUANYINMA_RESET_LEARNING);
  gboolean changed = mtime(conf_path) != conf_mtime || mtime(kbm) != kbm_mtime || !access(mark, F_OK);
  g_free(conf_path);
  g_free(kbm);
  g_free(mark);
  if (!changed)
    return;
  guanyinma_session_close(&session);
  session = NULL;
  session_open();
}

gboolean module_feedkey(int kv, int kvstate)
{
  reload_if_changed();
  if (!session)
    return FALSE;

  // in English, what is being composed goes out first
  if (!gmf.mf_tsin_pho_mode()) {
    if (composing())
      module_flush_input();
    return FALSE;
  }

  // shortcuts belong to the application
  if (kvstate & Mod1Mask)
    return FALSE;

  // with Caps Lock on, letters go out as they are
  if (kvstate & LockMask) {
    if (composing())
      module_flush_input();
    return FALSE;
  }

  json_object *op;
  const char *name = key_name(kv);
  int keypad = keypad_char(kv);
  if (name) {
    op = operation("key");
    json_object_object_add(op, "key", json_object_new_string(name));
  } else if (keypad || (kv > 32 && kv < 127)) {
    char s[2] = { (char)(keypad ? keypad : kv), 0 };
    op = operation("character");
    json_object_object_add(op, "text", json_object_new_string(s));
  } else
    return FALSE;

  json_object *mods = json_object_new_object();
  json_object_object_add(mods, "shift", json_object_new_boolean((kvstate & ShiftMask) != 0));
  json_object_object_add(mods, "control", json_object_new_boolean((kvstate & ControlMask) != 0));
  if (keypad) {
    json_object_object_add(mods, "keypad", json_object_new_boolean(1));
    json_object_object_add(mods, "num_lock", json_object_new_boolean((kvstate & Mod2Mask) != 0));
  }
  json_object_object_add(op, "modifiers", mods);

  apply(op);
  show_state();
  // Return that ends the composition still goes to the application when asked to
  return handled && !send_return;
}

int module_feedkey_release(KeySym xkey, int kbstate)
{
  return 0;
}

int module_get_preedit(char *str, GCIN_PREEDIT_ATTR attr[], int *pcursor, int *comp_flag)
{
  str[0] = 0;
  *pcursor = 0;
  *comp_flag = 0;
  if (!text)
    return 0;

  // whole characters that fit
  const char *end = text;
  while (*end && g_utf8_next_char(end) - text < GCIN_PREEDIT_MAX_STR)
    end = g_utf8_next_char(end);
  memcpy(str, text, end - text);
  str[end - text] = 0;

  int n = g_utf8_strlen(str, -1);
  if (!n)
    return 0;
  *pcursor = cursor < n ? cursor : n;
  attr[0].flag = GCIN_PREEDIT_ATTR_FLAG_UNDERLINE;
  attr[0].ofs0 = 0;
  attr[0].ofs1 = n;
  return 1;
}

int module_reset()
{
  if (!session)
    return 0;
  int was = composing();
  apply(operation("reset"));
  module_hide_win();
  return was;
}

int module_flush_input()
{
  if (!session)
    return 0;
  if (composing()) {
    // what is shown is what goes out
    json_object *op = operation("finish_composition");
    json_object_object_add(op, "complete_reading", json_object_new_boolean(1));
    json_object_object_add(op, "select_highlighted_candidate", json_object_new_boolean(1));
    apply(op);
  }
  module_hide_win();
  return 0;
}

void module_move_win(int x, int y)
{
  if (!win)
    return;
  gtk_window_get_size(GTK_WINDOW(win), gmf.mf_win_xl, gmf.mf_win_yl);

  if (x + *gmf.mf_win_xl > *gmf.mf_dpy_xl)
    x = *gmf.mf_dpy_xl - *gmf.mf_win_xl;
  if (x < 0)
    x = 0;
  if (y + *gmf.mf_win_yl > *gmf.mf_dpy_yl)
    y = *gmf.mf_dpy_yl - *gmf.mf_win_yl;
  if (y < 0)
    y = 0;

  gtk_window_move(GTK_WINDOW(win), x, y);
  *gmf.mf_win_x = x;
  *gmf.mf_win_y = y;
  gmf.mf_move_win_sym();
}

void module_change_font_size()
{
  if (!win)
    return;
  gmf.mf_change_win_bg(win);
  gmf.mf_set_label_font_size(label_text, *gmf.mf_gcin_font_size);
}

void module_show_win()
{
  if (!win || gmf.mf_gcin_edit_display_ap_only())
    return;
  if (!composing() && !*gmf.mf_force_show)
    return;
  gtk_window_resize(GTK_WINDOW(win), 1, 1);
  gtk_widget_show(win);
  gmf.mf_show_win_sym();
}

void module_hide_win()
{
  if (!win)
    return;
  gtk_widget_hide(win);
  gmf.mf_hide_selections_win();
  gmf.mf_hide_win_sym();
}

int module_win_visible()
{
  return win && gtk_widget_get_visible(win);
}

void module_get_win_geom()
{
  if (!win)
    return;
  gtk_window_get_position(GTK_WINDOW(win), gmf.mf_win_x, gmf.mf_win_y);
  gmf.mf_get_win_size(win, gmf.mf_win_xl, gmf.mf_win_yl);
}
