// McBopomofo (小麥注音) for gcin. The engine is fcitx5-mcbopomofo's, built
// without fcitx and reached through mcbopomofo-core.h; this file is the gcin
// side: it maps X keys, shows the composing buffer in its window and the
// candidates in tsin's selection window.
//
// It is compiled as C, as gcin's other modules are, and uses only what gcin
// passes in GCIN_module_main_functions, so that gcin-tools can load it too.

#include <sys/stat.h>
#include <X11/keysym.h>

#include "gcin.h"
#include "pho.h"
#include "gst.h"
#include "im-client/gcin-im-client-attr.h"
#include "win1.h"
#include "gcin-module.h"
#include "gcin-module-cb.h"
#include "mcbopomofo-core.h"
#include "mcbopomofo-conf.h"

static GCIN_module_main_functions gmf;
static McbCore *core;
static GtkWidget *win, *label_buffer, *label_tooltip;

static void show_state();

static gboolean select_idx(int c)
{
  mcb_select(core, c);
  const char *commit = mcb_take_commit(core);
  if (*commit)
    gmf.mf_send_text((char *)commit);
  show_state();
  return TRUE;
}

static void prev_page()
{
  mcb_prev_page(core);
  show_state();
}

static void next_page()
{
  mcb_next_page(core);
  show_state();
}

// when the settings in use were written
static time_t conf_mtime, kbm_mtime;

static time_t mtime(const char *path)
{
  struct stat st;
  return stat(path, &st) ? 0 : st.st_mtime;
}

static char *kbm_path()
{
  return g_build_filename(getenv("HOME") ? getenv("HOME") : "", ".gcin", "config", PHONETIC_KEYBOARD, NULL);
}

// "zo 123456789 1 1": gcin's phonetic keyboard and its selection keys, and
// what gcin-tools' window sets
static void load_settings()
{
  char *path = kbm_path();
  kbm_mtime = mtime(path);
  char kbm[32] = "zo", keys[32] = "123456789";
  FILE *fp = fopen(path, "r");
  if (fp) {
    char line[256];
    if (fgets(line, sizeof(line), fp))
      sscanf(line, "%31s %31s", kbm, keys);
    fclose(fp);
  }
  g_free(path);
  mcb_set_layout(core, kbm);
  mcb_set_selection_keys(core, keys);

  McbOptions options;
  char *conf = mcbopomofo_conf_path();
  conf_mtime = mtime(conf);
  g_free(conf);
  mcbopomofo_conf_load(&options);
  mcb_set_options(core, &options);
}

// A stat or two a key, between compositions, for what gcin-tools has changed
static void reload_settings_if_changed()
{
  char *conf = mcbopomofo_conf_path(), *kbm = kbm_path();
  gboolean changed = mtime(conf) != conf_mtime || mtime(kbm) != kbm_mtime;
  g_free(conf);
  g_free(kbm);
  if (changed)
    load_settings();
}

static gboolean core_init()
{
  char *data = g_build_filename(GCIN_MCBOPOMOFO_DATA_DIR, "data", "mcbopomofo-data.txt", NULL);
  gboolean found = !access(data, R_OK);
  g_free(data);
  if (!found) {
    gmf.mf_box_warn("McBopomofo's tables are not in " GCIN_MCBOPOMOFO_DATA_DIR);
    return FALSE;
  }

  // the phrases the user adds go here
  char *user = g_build_filename(getenv("HOME") ? getenv("HOME") : "", ".gcin", "mcbopomofo", NULL);
  g_mkdir_with_parents(user, 0700);
  core = mcb_new(GCIN_MCBOPOMOFO_DATA_DIR, user);
  g_free(user);
  if (!core) {
    gmf.mf_box_warn("McBopomofo cannot load its tables");
    return FALSE;
  }
  load_settings();
  return TRUE;
}

int module_init_win(GCIN_module_main_functions *funcs)
{
  gmf = *funcs;
  gmf.mf_set_tsin_pho_mode();
  gmf.mf_set_win1_cb((cb_selec_by_idx_t)select_idx, prev_page, next_page);

  if (win)
    return TRUE;

  if (!core && !core_init())
    return FALSE;

  win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_resizable(GTK_WINDOW(win), FALSE);
  gtk_widget_realize(win);
  gmf.mf_set_no_focus(win);

#if GTK_CHECK_VERSION(3,0,0)
  GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
#else
  GtkWidget *vbox = gtk_vbox_new(FALSE, 0);
#endif
  gtk_container_add(GTK_CONTAINER(win), vbox);
  label_buffer = gtk_label_new(NULL);
  gtk_box_pack_start(GTK_BOX(vbox), label_buffer, FALSE, FALSE, 0);
  label_tooltip = gtk_label_new(NULL);
  gtk_box_pack_start(GTK_BOX(vbox), label_tooltip, FALSE, FALSE, 0);
  gtk_widget_show_all(vbox);

  gmf.mf_init_tsin_selection_win();
  module_change_font_size();
  module_hide_win();
  return TRUE;
}

// the buffer with the character at the cursor, or a space after the end, highlighted
static void show_buffer()
{
  int cursor;
  const char *buf = mcb_buffer(core, &cursor);
  const char *at = g_utf8_offset_to_pointer(buf, cursor);
  const char *after = *at ? g_utf8_next_char(at) : at;

  char *head = g_markup_escape_text(buf, at - buf);
  char *cur = *at ? g_markup_escape_text(at, after - at) : g_strdup(" ");
  char *tail = g_markup_escape_text(after, -1);
  char *markup = g_strdup_printf("%s<span background=\"%s\" foreground=\"%s\">%s</span>%s", head,
                                 *gmf.mf_tsin_cursor_color, *gmf.mf_gcin_win_color_fg, cur, tail);
  gtk_label_set_markup(GTK_LABEL(label_buffer), markup);
  g_free(head);
  g_free(cur);
  g_free(tail);
  g_free(markup);

  const char *tip = mcb_tooltip(core);
  gtk_label_set_text(GTK_LABEL(label_tooltip), tip);
  if (*tip)
    gtk_widget_show(label_tooltip);
  else
    gtk_widget_hide(label_tooltip);
}

static void show_candidates()
{
  int n = mcb_candidate_count(core);
  gmf.mf_clear_sele();
  if (!n) {
    gmf.mf_hide_selections_win();
    return;
  }

  // the selection window marks tsin's menu index, which the highlight borrows
  TSIN_ST *tss = gmf.mf_tss;
  int sel_pho = tss->sel_pho, menu_idx = tss->pho_menu_idx;
  int highlight = mcb_candidate_highlight(core);
  tss->sel_pho = highlight >= 0 && highlight < n;
  tss->pho_menu_idx = highlight;
  int i;
  for (i = 0; i < n; i++)
    gmf.mf_set_sele_text(i, (char *)mcb_candidate(core, i), -1);
  tss->sel_pho = sel_pho;
  tss->pho_menu_idx = menu_idx;
  if (mcb_has_prev_page(core))
    gmf.mf_disp_arrow_up();
  if (mcb_has_next_page(core))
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
  if (mcb_is_empty(core)) {
    module_hide_win();
    return;
  }
  show_buffer();
  module_show_win();
  show_candidates();
}

// McBopomofo's key for an X key; FALSE for a key it has no use for
static gboolean map_key(int kv, int state, int *name, int *ascii, int *numpad)
{
  *name = MCB_KEY_ASCII;
  *ascii = 0;
  *numpad = 0;

  switch (kv) {
    case XK_BackSpace: *ascii = MCB_BACKSPACE; return TRUE;
    case XK_Return: *ascii = MCB_RETURN; return TRUE;
    case XK_KP_Enter: *ascii = MCB_RETURN; *numpad = 1; return TRUE;
    case XK_Escape: *ascii = MCB_ESC; return TRUE;
    case XK_Tab:
    case XK_ISO_Left_Tab: *ascii = MCB_TAB; return TRUE;
    case XK_Delete: *ascii = MCB_DELETE; return TRUE;
    case XK_KP_Delete: *ascii = MCB_DELETE; *numpad = 1; return TRUE;
    case XK_space:
    case XK_KP_Space: *ascii = MCB_SPACE; return TRUE;
    case XK_Left:
    case XK_KP_Left: *name = MCB_KEY_LEFT; return TRUE;
    case XK_Right:
    case XK_KP_Right: *name = MCB_KEY_RIGHT; return TRUE;
    case XK_Up:
    case XK_KP_Up: *name = MCB_KEY_UP; return TRUE;
    case XK_Down:
    case XK_KP_Down: *name = MCB_KEY_DOWN; return TRUE;
    case XK_Home:
    case XK_KP_Home: *name = MCB_KEY_HOME; return TRUE;
    case XK_End:
    case XK_KP_End: *name = MCB_KEY_END; return TRUE;
    case XK_Prior:
    case XK_KP_Prior: *name = MCB_KEY_PAGE_UP; return TRUE;
    case XK_Next:
    case XK_KP_Next: *name = MCB_KEY_PAGE_DOWN; return TRUE;
    case XK_KP_Decimal: *ascii = '.'; *numpad = 1; return TRUE;
    case XK_KP_Add: *ascii = '+'; *numpad = 1; return TRUE;
    case XK_KP_Subtract: *ascii = '-'; *numpad = 1; return TRUE;
    case XK_KP_Multiply: *ascii = '*'; *numpad = 1; return TRUE;
    case XK_KP_Divide: *ascii = '/'; *numpad = 1; return TRUE;
  }

  if (kv >= XK_KP_0 && kv <= XK_KP_9) {
    *ascii = '0' + kv - XK_KP_0;
    *numpad = 1;
    return TRUE;
  }

  if (kv > 32 && kv < 127) {
    // with Ctrl, only the punctuation McBopomofo has full-width forms for
    if ((state & ControlMask) && !strchr(",./;'\\1", kv))
      return FALSE;
    *ascii = kv == '1' && (state & ControlMask) ? '!' : kv;
    return TRUE;
  }

  return FALSE;
}

gboolean module_feedkey(int kv, int kvstate)
{
  if (!core || !gmf.mf_tsin_pho_mode())
    return FALSE;

  // shortcuts belong to the application
  if (kvstate & Mod1Mask)
    return FALSE;

  // with Caps Lock on, letters go out as they are
  if (kvstate & LockMask) {
    if (!mcb_is_empty(core))
      module_flush_input();
    return FALSE;
  }

  int name, ascii, numpad;
  if (!map_key(kv, kvstate, &name, &ascii, &numpad)) {
    if (mcb_is_empty(core))
      return FALSE;
    name = MCB_KEY_OTHER;
  }

  if (mcb_is_empty(core)) {
    reload_settings_if_changed();
    mcb_reload_user_phrases(core);
  }

  // a printable key comes as its character; Shift only matters for the others
  int shift = (kvstate & ShiftMask) && !(name == MCB_KEY_ASCII && ascii > 32 && ascii < 127);
  int handled = mcb_key(core, name, ascii, shift, (kvstate & ControlMask) != 0, numpad);

  const char *commit = mcb_take_commit(core);
  if (*commit) {
    gmf.mf_send_text((char *)commit);
    handled = TRUE;
  }

  show_state();
  return handled;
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
  if (!core)
    return 0;

  int cursor;
  const char *buf = mcb_buffer(core, &cursor);
  // whole characters that fit
  const char *end = buf;
  while (*end && g_utf8_next_char(end) - buf < GCIN_PREEDIT_MAX_STR)
    end = g_utf8_next_char(end);
  memcpy(str, buf, end - buf);
  str[end - buf] = 0;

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
  if (!core)
    return 0;
  int was = !mcb_is_empty(core);
  mcb_reset(core);
  module_hide_win();
  return was;
}

int module_flush_input()
{
  if (!core)
    return 0;
  mcb_flush(core);
  const char *commit = mcb_take_commit(core);
  if (*commit)
    gmf.mf_send_text((char *)commit);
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
  gmf.mf_set_label_font_size(label_buffer, *gmf.mf_gcin_font_size);
  gmf.mf_set_label_font_size(label_tooltip, *gmf.mf_gcin_font_size * 2 / 3);
}

void module_show_win()
{
  if (!win || gmf.mf_gcin_edit_display_ap_only())
    return;
  if (mcb_is_empty(core) && !*gmf.mf_force_show)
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
