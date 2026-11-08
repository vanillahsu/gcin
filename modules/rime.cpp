// Rime (中州韻) for gcin, through librime's C API. librime takes X keysyms and
// modifier masks, and keeps the composition, the candidate menu and its paging
// itself; this module passes the keys on, commits what librime commits, and
// shows the composition in its window and the menu in tsin's selection window.
//
// The schemas come from librime's shared data directory, as installed by the
// rime-data packages; the user's settings and dictionaries are in ~/.gcin/rime,
// where default.custom.yaml picks the schemas. librime's own switcher (F4 or
// Ctrl+`) changes the schema. gcin's Shift key, not librime's, switches between
// Chinese and English.
//
// It is compiled as C, as gcin's other modules are, and uses only what gcin
// passes in GCIN_module_main_functions, so that gcin-tools can load it too.

#include <rime_api.h>
#include <X11/keysym.h>

#include "gcin.h"
#include "gcin-version.h"
#include "pho.h"
#include "gst.h"
#include "im-client/gcin-im-client-attr.h"
#include "win1.h"
#include "gcin-module.h"
#include "gcin-module-cb.h"

static GCIN_module_main_functions gmf;
static RimeApi *rime;
static RimeSessionId session;
static GtkWidget *win, *label_preedit;
static gint64 shift_press_time;

static void show_state();

// librime is set up once; its deployment, which compiles the schemas, runs in
// a thread of its own, and no session is made until it is over
static gboolean rime_start()
{
  rime = rime_get_api();
  if (!rime)
    return FALSE;

  char *user = g_build_filename(getenv("HOME") ? getenv("HOME") : "", ".gcin", "rime", NULL);
  g_mkdir_with_parents(user, 0700);

  RIME_STRUCT(RimeTraits, traits);
  traits.shared_data_dir = GCIN_RIME_DATA_DIR;
  traits.user_data_dir = user;
  traits.distribution_name = "gcin";
  traits.distribution_code_name = "gcin";
  traits.distribution_version = GCIN_VERSION;
  traits.app_name = "rime.gcin";
  traits.min_log_level = 2;   // errors only
  traits.log_dir = "";        // to stderr, as gcin's own messages
  rime->setup(&traits);
  rime->initialize(&traits);
  rime->start_maintenance(False);
  // user is not freed: librime may keep the pointer
  return TRUE;
}

// NULL while librime is still deploying
static RimeSessionId get_session()
{
  if (session && rime->find_session(session))
    return session;
  if (rime->is_maintenance_mode())
    return 0;
  session = rime->create_session();
  if (session)
    rime->set_option(session, "ascii_mode", False);
  return session;
}

static void send_commit()
{
  RIME_STRUCT(RimeCommit, commit);
  if (rime->get_commit(session, &commit)) {
    if (commit.text && *commit.text)
      gmf.mf_send_text(commit.text);
    rime->free_commit(&commit);
  }
}

static gboolean select_idx(int c)
{
  if (!get_session())
    return FALSE;
  if (RIME_API_AVAILABLE(rime, select_candidate_on_current_page))
    rime->select_candidate_on_current_page(session, c);
  send_commit();
  show_state();
  return TRUE;
}

static void page(Bool backward)
{
  if (!get_session())
    return;
  // the keys librime pages with; change_page is not in librime 1.8
  rime->process_key(session, backward ? XK_Page_Up : XK_Page_Down, 0);
  show_state();
}

static void prev_page()
{
  page(True);
}

static void next_page()
{
  page(False);
}

int module_init_win(GCIN_module_main_functions *funcs)
{
  gmf = *funcs;
  gmf.mf_set_tsin_pho_mode();
  gmf.mf_set_win1_cb((cb_selec_by_idx_t)select_idx, prev_page, next_page);

  if (win)
    return TRUE;

  if (!rime && !rime_start()) {
    gmf.mf_box_warn("Rime cannot be started");
    return FALSE;
  }

  win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_resizable(GTK_WINDOW(win), FALSE);
  gtk_widget_realize(win);
  gmf.mf_set_no_focus(win);
  label_preedit = gtk_label_new(NULL);
  gtk_container_add(GTK_CONTAINER(win), label_preedit);
  gtk_widget_show(label_preedit);

  gmf.mf_init_tsin_selection_win();
  module_change_font_size();
  module_hide_win();
  return TRUE;
}

static gboolean is_composing()
{
  if (!session)
    return FALSE;
  RIME_STRUCT(RimeContext, ctx);
  if (!rime->get_context(session, &ctx))
    return FALSE;
  gboolean composing = ctx.composition.length > 0 || ctx.menu.num_candidates > 0;
  rime->free_context(&ctx);
  return composing;
}

// a byte offset of librime as characters
static int chars_at(const char *s, int bytes)
{
  int len = strlen(s);
  if (bytes < 0)
    bytes = 0;
  if (bytes > len)
    bytes = len;
  return g_utf8_pointer_to_offset(s, s + bytes);
}

// the composition with what is being converted highlighted
static void show_preedit(RimeContext *ctx)
{
  const char *s = ctx->composition.preedit ? ctx->composition.preedit : "";
  int len = strlen(s);
  int b0 = ctx->composition.sel_start, b1 = ctx->composition.sel_end;
  if (b0 < 0 || b0 > len)
    b0 = 0;
  if (b1 < b0 || b1 > len)
    b1 = b0;

  char *head = g_markup_escape_text(s, b0);
  char *sel = g_markup_escape_text(s + b0, b1 - b0);
  char *tail = g_markup_escape_text(s + b1, -1);
  char *markup = g_strdup_printf("%s<span background=\"%s\" foreground=\"%s\">%s</span>%s", head,
                                 *gmf.mf_tsin_cursor_color, *gmf.mf_gcin_win_color_fg, sel, tail);
  gtk_label_set_markup(GTK_LABEL(label_preedit), markup);
  g_free(head);
  g_free(sel);
  g_free(tail);
  g_free(markup);
}

static void show_menu(RimeContext *ctx)
{
  RimeMenu *menu = &ctx->menu;
  gmf.mf_clear_sele();
  if (!menu->num_candidates) {
    gmf.mf_hide_selections_win();
    return;
  }

  int i;
  for (i = 0; i < menu->num_candidates; i++) {
    RimeCandidate *c = &menu->candidates[i];
    char *text = c->comment && *c->comment ? g_strdup_printf("%s %s", c->text, c->comment) : g_strdup(c->text);
    gmf.mf_set_sele_text(i, text, -1);
    g_free(text);
  }
  if (menu->page_no > 0)
    gmf.mf_disp_arrow_up();
  if (!menu->is_last_page)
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
  RIME_STRUCT(RimeContext, ctx);
  if (!session || !rime->get_context(session, &ctx)) {
    module_hide_win();
    return;
  }
  if (!ctx.composition.length && !ctx.menu.num_candidates) {
    rime->free_context(&ctx);
    module_hide_win();
    return;
  }
  show_preedit(&ctx);
  module_show_win();
  show_menu(&ctx);
  rime->free_context(&ctx);
}

static gboolean is_toggle_shift(KeySym key)
{
  int t = *gmf.mf_tsin_chinese_english_toggle_key;
  return t == TSIN_CHINESE_ENGLISH_TOGGLE_KEY_Shift ||
         (t == TSIN_CHINESE_ENGLISH_TOGGLE_KEY_ShiftL && key == XK_Shift_L) ||
         (t == TSIN_CHINESE_ENGLISH_TOGGLE_KEY_ShiftR && key == XK_Shift_R);
}

gboolean module_feedkey(int kv, int kvstate)
{
  if (!rime)
    return FALSE;

  if (kv == XK_Shift_L || kv == XK_Shift_R) {
    // gcin switches between Chinese and English on its release
    shift_press_time = gmf.mf_current_time();
    return FALSE;
  }
  shift_press_time = 0;

  if (!gmf.mf_tsin_pho_mode())
    return FALSE;

  // while librime is deploying, the keys go to the application
  if (!get_session())
    return FALSE;

  gboolean handled = rime->process_key(session, kv, kvstate);
  send_commit();
  show_state();
  return handled;
}

int module_feedkey_release(KeySym xkey, int kbstate)
{
  if (!rime)
    return 0;

  if (xkey == XK_Shift_L || xkey == XK_Shift_R) {
    if (is_toggle_shift(xkey) && shift_press_time && gmf.mf_current_time() - shift_press_time < 300000) {
      shift_press_time = 0;
      module_flush_input();
      gmf.mf_hide_selections_win();
      gmf.mf_tsin_set_eng_ch(!gmf.mf_tsin_pho_mode());
      return 1;
    }
    return 0;
  }

  if (!session || !gmf.mf_tsin_pho_mode())
    return 0;
  // librime has key bindings on releases
  int handled = rime->process_key(session, xkey, kbstate | (1 << 30));  // kReleaseMask
  send_commit();
  show_state();
  return handled;
}

int module_get_preedit(char *str, GCIN_PREEDIT_ATTR attr[], int *pcursor, int *comp_flag)
{
  str[0] = 0;
  *pcursor = 0;
  *comp_flag = 0;
  if (!session)
    return 0;

  RIME_STRUCT(RimeContext, ctx);
  if (!rime->get_context(session, &ctx))
    return 0;

  const char *s = ctx.composition.preedit ? ctx.composition.preedit : "";
  // whole characters that fit
  const char *end = s;
  while (*end && g_utf8_next_char(end) - s < GCIN_PREEDIT_MAX_STR)
    end = g_utf8_next_char(end);
  memcpy(str, s, end - s);
  str[end - s] = 0;

  int n = g_utf8_strlen(str, -1);
  int attrN = 0;
  if (n) {
    attr[0].flag = GCIN_PREEDIT_ATTR_FLAG_UNDERLINE;
    attr[0].ofs0 = 0;
    attr[0].ofs1 = n;
    attrN = 1;
    int c0 = chars_at(str, ctx.composition.sel_start), c1 = chars_at(str, ctx.composition.sel_end);
    if (c1 > c0) {
      attr[1].flag = GCIN_PREEDIT_ATTR_FLAG_REVERSE;
      attr[1].ofs0 = c0;
      attr[1].ofs1 = c1;
      attrN = 2;
    }
    *pcursor = chars_at(str, ctx.composition.cursor_pos);
  }
  rime->free_context(&ctx);
  return attrN;
}

int module_reset()
{
  if (!session)
    return 0;
  int was = is_composing();
  rime->clear_composition(session);
  module_hide_win();
  return was;
}

int module_flush_input()
{
  if (!session)
    return 0;
  // what is being composed goes to the application as librime would commit it
  if (is_composing())
    rime->commit_composition(session);
  send_commit();
  rime->clear_composition(session);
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
  gmf.mf_set_label_font_size(label_preedit, *gmf.mf_gcin_font_size);
}

void module_show_win()
{
  if (!win || gmf.mf_gcin_edit_display_ap_only())
    return;
  if (!is_composing() && !*gmf.mf_force_show)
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
