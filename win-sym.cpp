#include <sys/stat.h>
#include "gcin.h"
#include "pho.h"
#include "gtab.h"
#include "win-sym.h"
#include "gtab-buf.h"

static GtkWidget *gwin_sym = NULL;
static GtkWidget *sym_entry = NULL;
static GtkWidget *sym_vbox = NULL;
static int cur_in_method;
gboolean win_sym_enabled=0;

#define SYM_SEARCH_COLS 12

typedef struct {
  char **sym;
  int symN;
} SYM_ROW;

static SYM_ROW *syms;
static int symsN;

typedef struct {
  SYM_ROW *syms;
  int symsN;
} PAGE;

static PAGE *pages;
static int pagesN;
static int idx;

extern char *TableDir;


FILE *watch_fopen(char *filename, time_t *pfile_modify_time)
{
  FILE *fp;
  char fname[GCIN_PATH_MAX];

  get_gcin_user_or_sys_fname(filename, fname);

  if ((fp=fopen(fname, "rb"))==NULL) {
    get_sys_table_file_name(filename, fname);

    if ((fp=fopen(fname, "rb"))==NULL)
     return NULL;
  }

  struct stat st;
  fstat(fileno(fp), &st);

  if (st.st_mtime == *pfile_modify_time) {
    fclose(fp);
    return NULL;
  }

  *pfile_modify_time = st.st_mtime;
  return fp;
}

static void save_page()
{
  if (!symsN)
    return;

  pages=trealloc(pages, PAGE, pagesN+1);
  pages[pagesN].syms = syms;
  pages[pagesN].symsN = symsN;
  pagesN++;
  syms = NULL;
  symsN = 0;
}


static gboolean read_syms()
{
  FILE *fp;
  static char symbol_table[] = "symbol-table";
  static time_t file_modify_time;

  if ((fp=watch_fopen(symbol_table, &file_modify_time))==NULL)
    return FALSE;

  skip_utf8_sigature(fp);

  int pg;
  for(pg=0; pg < pagesN; pg++) {
    syms = pages[pg].syms;
    symsN = pages[pg].symsN;

    int i;
    for(i=0; i < symsN; i++) {
      int j;
      for(j=0; j < syms[i].symN; j++)
        if (syms[i].sym[j])
          free(syms[i].sym[j]);
    }
    free(syms);
  }
  pagesN = 0; pages = NULL;
  syms = NULL; symsN = 0;


  while (!feof(fp) && !ferror(fp)) {
    char tt[1024];

    bzero(tt, sizeof(tt));
    myfgets(tt, sizeof(tt), fp);
//    dbg("%d] %s\n",strlen(tt), tt);

#if 0
    int len=strlen(tt);
    if (!len)
      continue;

    if (tt[len-1]=='\n') {
      tt[len-1]=0;
    }
#endif

    if (tt[0]==0)
      save_page();

    if (tt[0]=='#')
      continue;

    // the symbols are walked as UTF-8 and shown as labels
    if (!g_utf8_validate(tt, -1, NULL))
      continue;

    char *p=tt;

    syms=trealloc(syms, SYM_ROW, symsN+1);
    SYM_ROW *psym = &syms[symsN++];
    bzero(psym, sizeof(SYM_ROW));


    while (*p) {
      char *n = p;

      while (*n && *n!='\t')
        n++;

      gboolean last = !*n;
      *n = 0;

		psym->sym=trealloc(psym->sym, char *, psym->symN+1);
		psym->sym[psym->symN++] = strdup(p);	 
      if (last)
        break;
      p = n + 1;
    }

    if (!psym->symN) {
      free(syms);
      syms=NULL;
      symsN=0;
    }
  }

  if (symsN)
    save_page();

  fclose(fp);

  idx = 0;
  // an empty table has no pages
  if (pagesN) {
    syms = pages[idx].syms;
    symsN = pages[idx].symsN;
  }

  return TRUE;
}


gboolean add_to_tsin_buf(char *str, phokey_t *pho, int len);
void send_text_call_back(char *text);
void tsin_reset_in_pho(), reset_gtab_all(), clr_in_area_pho();
void force_preedit_shift();
gboolean output_gbuf();
void output_buffer_call_back();
gboolean gtab_cursor_end(),gtab_phrase_on();
void flush_tsin_buffer();
gboolean tsin_cursor_end();
void add_to_tsin_buf_str(char *str);

extern int c_len;
extern short gbufN;
static void set_sym_win_accept_focus(gboolean accept)
{
  if (!gwin_sym)
    return;
  gtk_window_set_accept_focus(GTK_WINDOW(gwin_sym), accept);
  if (accept) {
    gtk_window_present(GTK_WINDOW(gwin_sym));
    if (sym_entry)
      gtk_widget_grab_focus(sym_entry);
  }
}

static void cb_button_sym(GtkButton *button, GtkWidget *label)
{
  set_sym_win_accept_focus(FALSE);
//  dbg("cb_button_sym\n");
  char *str = (char *) gtk_label_get_text(GTK_LABEL(label));

#if USE_TSIN
  if (current_method_type() == method_type_TSIN && current_CS->im_state == GCIN_STATE_CHINESE) {
    add_to_tsin_buf_str(str);
    if (gcin_punc_auto_send && tsin_cursor_end()) {
      flush_tsin_buffer();
      output_buffer_call_back();
    } else {
      force_preedit_shift();
    }
  }
  else
#endif
  if (gtab_phrase_on()) {
    insert_gbuf_nokey(str);
    if (gcin_punc_auto_send && gtab_cursor_end()) {
      output_gbuf();
      output_buffer_call_back();
    } else
      force_preedit_shift();
  } else {
    send_text_call_back(str);
  }

  switch (current_method_type()) {
    case method_type_PHO:
       clr_in_area_pho();
       break;
#if USE_TSIN
    case method_type_TSIN:
       tsin_reset_in_pho();
       break;
#endif
    case method_type_MODULE:
       break;
    default:
       reset_gtab_all();
       break;
  }

  if (gcin_win_sym_click_close) {
    win_sym_enabled=0;
    hide_win_sym();
  }
}

void update_active_in_win_geom();
extern int win_status_y;

void move_win_sym()
{
#if 0
  dbg("move_win_sym %d\n", current_CS->in_method);
#endif
  if (!gwin_sym)
    return;

  int wx, wy;
#if 0
  if (gcin_pop_up_win) {
    wx = dpy_xl;
  } else
#endif
  {
  //  dbg("win_y: %d  %d\n", win_y, win_yl);
    update_active_in_win_geom();

    wx = win_x; wy = win_y + win_yl;
  }

  int winsym_xl, winsym_yl;
  get_win_size(gwin_sym, &winsym_xl, &winsym_yl);

  if (wx + winsym_xl > dpy_xl)
    wx = dpy_xl - winsym_xl;
  if (wx < 0)
    wx = 0;

#if 0
  if (gcin_pop_up_win) {
    wy = win_status_y - winsym_yl;
  } else
#endif
  {
    if (wy + winsym_yl > dpy_yl)
      wy = win_y - winsym_yl;
    if (wy < 0)
      wy = 0;
  }

  gtk_window_move(GTK_WINDOW(gwin_sym), wx, wy);
}


void hide_win_sym()
{
  if (!gwin_sym)
    return;
  gtk_widget_hide(gwin_sym);

}

void show_win_sym()
{
  if (!current_CS)
    return;

  if (!gwin_sym || !win_sym_enabled || current_CS->im_state == GCIN_STATE_DISABLED)
    return;
#if 0
  dbg("show_win_sym\n");
#endif
  gtk_widget_show_all(gwin_sym);
  move_win_sym();
}


void lookup_gtab_out(char *ch, char *out);
void str_to_all_phokey_chars(char *b5_str, GString *out);

static void sym_lookup_key(char *instr, GString *outstr)
{
  if (current_method_type() == method_type_PHO || current_method_type() == method_type_TSIN) {
    str_to_all_phokey_chars(instr, outstr);
  } else {
    while (*instr) {
      char tt[512];
      tt[0]=0;
      lookup_gtab_out(instr, tt);
      g_string_append(outstr, tt);

      instr+= utf8_sz(instr);

      if (*instr)
          g_string_append(outstr, " | ");
    }
  }
}

static void destory_win()
{
  if (gwin_sym)
    gtk_widget_destroy(gwin_sym);
  gwin_sym = NULL;
  sym_entry = NULL;
  sym_vbox = NULL;
}

static void clear_container(GtkWidget *container)
{
  GList *children = gtk_container_get_children(GTK_CONTAINER(container));
  GList *iter;

  for (iter = children; iter != NULL; iter = iter->next)
    gtk_widget_destroy(GTK_WIDGET(iter->data));
  g_list_free(children);
}

static void add_sym_button(GtkWidget *hbox_row, const char *str)
{
  GtkWidget *button = gtk_button_new();
  GtkWidget *label = gtk_label_new(str);

  gtk_container_add(GTK_CONTAINER(button), label);
  set_label_font_size(label, gcin_font_size_symbol);

  gtk_container_set_border_width (GTK_CONTAINER (button), 0);
  gtk_box_pack_start (GTK_BOX (hbox_row), button, FALSE, FALSE, 0);

  if (utf8_str_N((char *)str) > 0) {
    GString *phos = g_string_new(NULL);

    sym_lookup_key((char *)str, phos);

    if (phos->len) {
#if GTK_CHECK_VERSION(2,12,0)
      gtk_widget_set_tooltip_text (button, phos->str);
#else
      GtkTooltips *button_pho_tips = gtk_tooltips_new ();
      gtk_tooltips_set_tip (GTK_TOOLTIPS (button_pho_tips), button, phos->str, NULL);
#endif
    }

    g_string_free(phos, TRUE);
  }

  g_signal_connect (G_OBJECT (button), "clicked",  G_CALLBACK (cb_button_sym), label);
}

static gboolean sym_matches_query(const char *str, const char *folded_query, const char *raw_query)
{
  if (folded_query && g_utf8_validate(str, -1, NULL)) {
    gchar *folded_str = g_utf8_casefold(str, -1);
    gboolean matched = (strstr(folded_str, folded_query) != NULL);
    g_free(folded_str);
    return matched;
  }

  return strstr(str, raw_query) != NULL;
}

static void populate_sym_box(const char *query)
{
  if (!sym_vbox)
    return;

  clear_container(sym_vbox);

  if (query && query[0]) {
    gchar *folded_query = NULL;
    if (g_utf8_validate(query, -1, NULL))
      folded_query = g_utf8_casefold(query, -1);

    GtkWidget *hbox_row = NULL;
    int col = 0;
    int pg;
    for (pg = 0; pg < pagesN; pg++) {
      int i;
      for (i = 0; i < pages[pg].symsN; i++) {
        SYM_ROW *psym = &pages[pg].syms[i];
        int j;
        for (j = 0; j < psym->symN; j++) {
          char *str = psym->sym[j];
          if (!str[0] || !sym_matches_query(str, folded_query, query))
            continue;

          if (!hbox_row || col >= SYM_SEARCH_COLS) {
            hbox_row = gtk_hbox_new (FALSE, 0);
            gtk_box_pack_start (GTK_BOX (sym_vbox), hbox_row, FALSE, FALSE, 0);
            gtk_container_set_border_width (GTK_CONTAINER (hbox_row), 0);
            col = 0;
          }

          add_sym_button(hbox_row, str);
          col++;
        }
      }
    }

    g_free(folded_query);
  } else if (pagesN && idx >= 0 && idx < pagesN) {
    syms = pages[idx].syms;
    symsN = pages[idx].symsN;

    int i;
    for (i = 0; i < symsN; i++) {
      SYM_ROW *psym = &syms[i];
      GtkWidget *hbox_row = gtk_hbox_new (FALSE, 0);
      gtk_box_pack_start (GTK_BOX (sym_vbox), hbox_row, FALSE, FALSE, 0);
      gtk_container_set_border_width (GTK_CONTAINER (hbox_row), 0);

      int j;
      for (j = 0; j < psym->symN; j++) {
        char *str = psym->sym[j];
        if (!str[0])
          continue;

        add_sym_button(hbox_row, str);
      }
    }
  }

  if (win_sym_enabled && gwin_sym && GTK_WIDGET_VISIBLE(gwin_sym)) {
    gtk_widget_show_all(sym_vbox);
    move_win_sym();
  }
}

static void cb_search_changed(GtkEditable *editable, gpointer user_data)
{
  (void)user_data;
  const gchar *text = gtk_entry_get_text(GTK_ENTRY(editable));
  populate_sym_box(text);
}

static gboolean cb_search_button_press(GtkWidget *widget, GdkEventButton *event, gpointer user_data)
{
  (void)widget;
  (void)event;
  (void)user_data;
  set_sym_win_accept_focus(TRUE);
  return FALSE;
}

static gboolean cb_search_focus_out(GtkWidget *widget, GdkEventFocus *event, gpointer user_data)
{
  (void)widget;
  (void)event;
  (void)user_data;
  set_sym_win_accept_focus(FALSE);
  return FALSE;
}

static gboolean cb_search_key_press(GtkWidget *widget, GdkEventKey *event, gpointer user_data)
{
  (void)widget;
  (void)user_data;
#ifdef GDK_KEY_Escape
  if (event->keyval == GDK_KEY_Escape) {
#else
  if (event->keyval == GDK_Escape) {
#endif
    set_sym_win_accept_focus(FALSE);
    return TRUE;
  }
  return FALSE;
}

static void disp_win_sym()
{
  syms = pages[idx].syms;
  symsN = pages[idx].symsN;
  if (gwin_sym && sym_vbox) {
    populate_sym_box(sym_entry ? gtk_entry_get_text(GTK_ENTRY(sym_entry)) : NULL);
    return;
  }
  destory_win();
//  win_sym_enabled = 0;
  create_win_sym();
}

gboolean win_sym_page_up()
{
  if (!win_sym_enabled || !pagesN)
	  return FALSE;
  idx--;
  if (idx < 0)
  idx = pagesN - 1;
  disp_win_sym();
  return TRUE;
}

gboolean win_sym_page_down()
{
//  dbg("win_sym_page_down\n");
  if (!win_sym_enabled || !pagesN)
    return FALSE;
  idx = (idx+1) % pagesN;
  disp_win_sym();
  return TRUE;
}


static gboolean button_scroll_event(GtkWidget *widget,GdkEventScroll *event, gpointer user_data)
{
  dbg("button_scroll_event\n");
  if (pagesN < 2)
    return TRUE;

  if (sym_entry && gtk_entry_get_text(GTK_ENTRY(sym_entry))[0])
    return TRUE;

  switch (event->direction) {
    case GDK_SCROLL_UP:
      win_sym_page_up();
      break;
    case GDK_SCROLL_DOWN:
      win_sym_page_down();
      break;
    default:
      break;
  }

  return TRUE;
}



static void mouse_button_callback_up_down( GtkWidget *widget,GdkEventButton *event, gpointer data)
{
  GdkEventScroll sc;
  sc.direction = data ? GDK_SCROLL_UP : GDK_SCROLL_DOWN;
  button_scroll_event(NULL, &sc, NULL);
}

void create_win_sym()
{
  if (!current_CS) {
    dbg("create_win_sym, null CS\n");
    return;
  }

  if (current_CS->in_method < 0) {
    p_err("bad current_CS %d\n", current_CS->in_method);
  }

  if (current_method_type() != method_type_PHO && current_method_type() != method_type_TSIN && current_method_type() != method_type_MODULE && !cur_inmd)
    return;

  if (read_syms() || cur_in_method != current_CS->in_method)
    destory_win();

  if (!syms)
    return;


  if (gwin_sym) {
    if (win_sym_enabled)
      show_win_sym();
    else
      hide_win_sym();

    return;
  }

  gwin_sym = create_no_focus_win();

  cur_in_method = current_CS->in_method;

  GtkWidget *vbox_root = gtk_vbox_new (FALSE, 0);
  gtk_container_add (GTK_CONTAINER (gwin_sym), vbox_root);

  sym_entry = gtk_entry_new();
  gtk_entry_set_width_chars(GTK_ENTRY(sym_entry), 12);
#if GTK_CHECK_VERSION(3,2,0)
  gtk_entry_set_placeholder_text(GTK_ENTRY(sym_entry), _("Search symbols..."));
#endif
  gtk_widget_add_events(sym_entry, GDK_BUTTON_PRESS_MASK | GDK_FOCUS_CHANGE_MASK | GDK_KEY_PRESS_MASK);
  g_signal_connect(G_OBJECT(sym_entry), "changed", G_CALLBACK(cb_search_changed), NULL);
  g_signal_connect(G_OBJECT(sym_entry), "button-press-event", G_CALLBACK(cb_search_button_press), NULL);
  g_signal_connect(G_OBJECT(sym_entry), "focus-out-event", G_CALLBACK(cb_search_focus_out), NULL);
  g_signal_connect(G_OBJECT(sym_entry), "key-press-event", G_CALLBACK(cb_search_key_press), NULL);
  gtk_box_pack_start (GTK_BOX (vbox_root), sym_entry, FALSE, FALSE, 0);

  GtkWidget *hbox_top = gtk_hbox_new (FALSE, 0);
  gtk_box_pack_start (GTK_BOX (vbox_root), hbox_top, TRUE, TRUE, 0);

  sym_vbox = gtk_vbox_new (FALSE, 0);
  gtk_box_pack_start (GTK_BOX (hbox_top), sym_vbox, TRUE, TRUE, 0);

  gtk_container_set_border_width (GTK_CONTAINER (sym_vbox), 0);

  populate_sym_box(NULL);

  gtk_box_pack_start (GTK_BOX (hbox_top), gtk_vseparator_new(), FALSE, FALSE, 0);

  GtkWidget *vbox_arrow = gtk_vbox_new (TRUE, 0);
  gtk_box_pack_start (GTK_BOX (hbox_top), vbox_arrow, TRUE, TRUE, 0);
  GtkWidget *eve_up=gtk_event_box_new(), *eve_down=gtk_event_box_new();
  gtk_event_box_set_visible_window (GTK_EVENT_BOX(eve_up), FALSE);
  gtk_event_box_set_visible_window (GTK_EVENT_BOX(eve_down), FALSE);
  gtk_box_pack_start (GTK_BOX (vbox_arrow), eve_up, TRUE, TRUE, 0);
  gtk_container_add(GTK_CONTAINER(eve_up), gtk_arrow_new(GTK_ARROW_UP, GTK_SHADOW_IN));
  gtk_box_pack_start (GTK_BOX (vbox_arrow), eve_down, TRUE, TRUE, 0);
  gtk_container_add(GTK_CONTAINER(eve_down), gtk_arrow_new(GTK_ARROW_DOWN, GTK_SHADOW_IN));

  g_signal_connect(G_OBJECT(eve_up),"button-press-event", G_CALLBACK(mouse_button_callback_up_down), (gpointer)1);
  g_signal_connect(G_OBJECT(eve_down),"button-press-event", G_CALLBACK(mouse_button_callback_up_down), NULL);


  gtk_widget_realize (gwin_sym);
  GdkWindow *gdkwin_sym = gtk_widget_get_window(gwin_sym);
  set_no_focus(gwin_sym);

  if (win_sym_enabled)
    gtk_widget_show_all(gwin_sym);

  gtk_widget_add_events(gwin_sym, GDK_SCROLL_MASK);
  g_signal_connect (G_OBJECT (gwin_sym), "scroll-event", G_CALLBACK (button_scroll_event), NULL);

  move_win_sym();
#if 0
  dbg("in_method:%d\n", current_CS->in_method);
#endif
  return;
}


void toggle_win_sym()
{
  win_sym_enabled^=1;
  create_win_sym();
}

void change_win_sym_font_size()
{
}
