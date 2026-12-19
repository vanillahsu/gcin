#include "gcin.h"
#include "pho.h"
#include "gst.h"
#include "win1.h"
#include "tsin.h"

extern gboolean test_mode;
GtkWidget *gwin1;
static GtkWidget *frame;
char *wselkey;
int wselkeyN;
//Window xwin1;

#define SELEN (15)
int win1_rowN;
static GtkWidget *labels_sele[SELEN], *labels_seleR[SELEN];
static GtkWidget *eve_sele[SELEN], *eve_seleR[SELEN];
static GtkWidget *arrow_up, *arrow_down;

// Snapshot of the active candidate page for non-X11 frontends (e.g. gcin-wayland).
static char cand_keys[SELEN];
static char cand_texts[SELEN][256];
static int cand_count;
static int cand_highlight = -1;
static int cand_flags;
static gboolean cand_visible;

void hide_selections_win();
static cb_page_ud_t cb_page_up, cb_page_down;
static int c_config;

static int current_config()
{
  return (tsin_tail_select_key<<9) | (pho_candicate_col_N<<5) | wselkeyN << 1|
    pho_candicate_R2L;
}

static int idx_to_y(int i)
{
	return i % win1_rowN;
}
static int idx_to_x(int i)
{
	return i / win1_rowN;
}

static gboolean button_scroll_event_tsin(GtkWidget *widget,GdkEventScroll *event, gpointer user_data)
{
  switch (event->direction) {
    case GDK_SCROLL_UP:
      if (cb_page_up)
        cb_page_up();
      break;
    case GDK_SCROLL_DOWN:
      if (cb_page_down)
        cb_page_down();
      break;
    default:
      break;
  }

  return TRUE;
}



void create_win1()
{
  if (gwin1)
    return;
  dbg("create_win1()\n");
  gwin1 = create_no_focus_win();
  g_signal_connect (G_OBJECT (gwin1), "scroll-event", G_CALLBACK (button_scroll_event_tsin), NULL);
}


void change_win1_font(), force_preedit_shift();


static cb_selec_by_idx_t cb_sele_by_idx;

static void mouse_button_callback( GtkWidget *widget,GdkEventButton *event, gpointer data)
{
  int v;
  switch (event->button) {
    case 1:
      v = GPOINTER_TO_INT(data);
#if 1
      if (cb_sele_by_idx)
        cb_sele_by_idx(v);
      force_preedit_shift();
#else
      send_fake_key_eve(pho_selkey[v]);
#endif
      break;
  }
}


static void cb_arrow_up (GtkWidget *button, gpointer user_data)
{
  if (cb_page_up)
    cb_page_up();
}
static void cb_arrow_down (GtkWidget *button, gpointer user_data)
{
  if (cb_page_down)
   cb_page_down();
}

void set_win1_cb(cb_selec_by_idx_t sele_by_idx, cb_page_ud_t page_up, cb_page_ud_t page_down)
{
  cb_sele_by_idx = sele_by_idx;
  cb_page_up = page_up;
  cb_page_down = page_down;
}

void create_win1_gui()
{
  if (frame)
    return;
//  dbg("create_win1_gui %s\n", wselkey);

  win1_rowN = (wselkeyN + pho_candicate_col_N - 1 ) / pho_candicate_col_N;

  frame = gtk_frame_new(NULL);
  gtk_container_add (GTK_CONTAINER(gwin1), frame);
#if GTK_CHECK_VERSION(3,10,0)
   	gtk_widget_set_vexpand (frame, TRUE);
	gtk_widget_set_hexpand (frame, TRUE);
	gtk_widget_set_valign (frame, GTK_ALIGN_FILL);
  GtkWidget *vbox_top = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
   	gtk_widget_set_vexpand (vbox_top, TRUE);
	gtk_widget_set_hexpand (vbox_top, TRUE);
	gtk_widget_set_valign (vbox_top, GTK_ALIGN_FILL);
#else
  GtkWidget *vbox_top = gtk_vbox_new (FALSE, 0);
#endif  
  gtk_container_add (GTK_CONTAINER(frame), vbox_top);

  GtkWidget *eve_box_up = gtk_event_box_new();
  gtk_event_box_set_visible_window (GTK_EVENT_BOX(eve_box_up), FALSE);
  gtk_box_pack_start (GTK_BOX (vbox_top), eve_box_up, FALSE, FALSE, 0);
  arrow_up = gtk_arrow_new (GTK_ARROW_UP, GTK_SHADOW_IN);
  gtk_container_add(GTK_CONTAINER(eve_box_up), arrow_up);
  g_signal_connect (G_OBJECT (eve_box_up), "button-press-event",
                      G_CALLBACK (cb_arrow_up), NULL);

  int c_rowN = (wselkeyN + pho_candicate_col_N - 1) / pho_candicate_col_N * pho_candicate_col_N;
  int tablecolN = pho_candicate_col_N;

  if (!tsin_tail_select_key)
    tablecolN *= 2;

  c_config = current_config();
#if GTK_CHECK_VERSION(3,10,0)
	GtkWidget *table = gtk_grid_new();
#else
  GtkWidget *table = gtk_table_new(c_rowN, tablecolN, FALSE);
#endif
  gtk_box_pack_start (GTK_BOX (vbox_top), table, FALSE, FALSE, 0);

  int i;
  for(i=0; i < wselkeyN; i++)
  {
	int y = idx_to_y(i);
	int x = idx_to_x(i);
//	dbg("i:%d y:%d x:%d\n", i, y, x);

    if (!tsin_tail_select_key)
      x*=2;

    GtkWidget *event_box_pho = gtk_event_box_new();
    
#if GTK_CHECK_VERSION(3,10,0)	
	gtk_grid_attach(GTK_GRID(table), event_box_pho, x, y, 1, 1);
#else
    GtkWidget *align = gtk_alignment_new(0,0,0,0);
    gtk_table_attach_defaults(GTK_TABLE(table),align, x,x+1,y,y+1);
    gtk_container_add (GTK_CONTAINER (align), event_box_pho);
#endif

    gtk_event_box_set_visible_window (GTK_EVENT_BOX(event_box_pho), FALSE);
    GtkWidget *label = gtk_label_new(NULL);
    gtk_container_add (GTK_CONTAINER (event_box_pho), label);
    labels_sele[i] = label;
#if GTK_CHECK_VERSION(3,10,0)
	gtk_widget_set_halign (label, GTK_ALIGN_START);
#endif
    eve_sele[i] = event_box_pho;    
    gtk_label_set_justify(GTK_LABEL(labels_sele[i]),GTK_JUSTIFY_LEFT);
    set_label_font_size(labels_sele[i], gcin_font_size_tsin_presel);
    g_signal_connect(G_OBJECT(event_box_pho),"button-press-event",
                   G_CALLBACK(mouse_button_callback), GINT_TO_POINTER(i));

    if (!tsin_tail_select_key) {
	  GtkWidget *event_box_phoR = gtk_event_box_new();
#if GTK_CHECK_VERSION(3,10,0)
    gtk_grid_attach(GTK_GRID(table), event_box_phoR, x+1,y, 1,1);
	gtk_widget_set_halign (event_box_phoR, GTK_ALIGN_START);
#else
      GtkWidget *alignR = gtk_alignment_new(0,0,0,0);
      gtk_container_add (GTK_CONTAINER (alignR), event_box_phoR);
      gtk_table_attach_defaults(GTK_TABLE(table), alignR, x+1,x+2,y,y+1);
#endif
      gtk_event_box_set_visible_window (GTK_EVENT_BOX(event_box_phoR), FALSE);
      GtkWidget *labelR = gtk_label_new(NULL);
      gtk_container_add (GTK_CONTAINER (event_box_phoR), labelR);
      labels_seleR[i] = labelR;
      eve_seleR[i] = event_box_phoR;
      gtk_label_set_justify(GTK_LABEL(labels_sele[i]),GTK_JUSTIFY_LEFT);
      set_label_font_size(labels_seleR[i], gcin_font_size_tsin_presel);
      g_signal_connect(G_OBJECT(event_box_phoR),"button-press-event",
                     G_CALLBACK(mouse_button_callback), GINT_TO_POINTER(i));
    }
  }

  GtkWidget *eve_box_down = gtk_event_box_new();
  gtk_event_box_set_visible_window (GTK_EVENT_BOX(eve_box_down), FALSE);
  gtk_box_pack_start (GTK_BOX (vbox_top), eve_box_down, FALSE, FALSE, 0);
  arrow_down = gtk_arrow_new (GTK_ARROW_DOWN, GTK_SHADOW_IN);
  gtk_container_add(GTK_CONTAINER(eve_box_down), arrow_down);
  g_signal_connect (G_OBJECT (eve_box_down), "button-press-event",
                      G_CALLBACK (cb_arrow_down), NULL);

  gtk_widget_show_all(gwin1);
//  gdk_flush();
  gtk_widget_hide(gwin1);

  change_win1_font();
}

void init_tsin_selection_win()
{
  create_win1();
  create_win1_gui();
}

void minimize_win1()
{
  gtk_window_resize(GTK_WINDOW(gwin1), 1, 1);
}

void clear_sele()
{
  int i;

  if (!gwin1)
    return;

  for(i=0; i < wselkeyN; i++) {
    gtk_widget_hide(labels_sele[i]);
    if (labels_seleR[i])
      gtk_widget_hide(labels_seleR[i]);
  }

  gtk_widget_hide(arrow_up);
  gtk_widget_hide(arrow_down);
  cand_count = 0;
  cand_highlight = -1;
  cand_flags = 0;
  cand_visible = FALSE;
  minimize_win1();
#if 0
  hide_selections_win();
#endif
}


void set_sele_text(int i, char *text, int len)
{
  if (len < 0)
    len=strlen(text);

  // a phrase can be 256 bytes, and more once escaped
  char *utf8 = g_strndup(text, len);

  char cc[2];
  cc[0]=wselkey[i];
  cc[1]=0;

  char *ul;
  if (tss.sel_pho && i==tss.pho_menu_idx)
    ul = g_strdup(" foreground=\"yellow\" background=\"black\"");
  else
    ul = g_strdup_printf("foreground=\"%s\"",gcin_sel_key_color);

  char *key_esc = g_markup_escape_text(cc, -1);
  char *selma = g_strdup_printf("<span %s>%s</span>", ul, key_esc);

  int x = idx_to_x(i);
  char *sep= x?" ":"";
  char *tt;

  if (tsin_tail_select_key) {
    char *text_esc = g_markup_escape_text(utf8, -1);
    tt = g_strdup_printf("%s%s%s", sep, text_esc, selma);
    g_free(text_esc);
  } else {
    gtk_label_set_text(GTK_LABEL(labels_seleR[i]), utf8);
    gtk_widget_show(labels_seleR[i]);
    tt = g_strdup_printf("%s%s",sep, selma);
  }

  gtk_widget_show(labels_sele[i]);
//  dbg("tt %s\n", tt);
  gtk_label_set_markup(GTK_LABEL(labels_sele[i]), tt);

  if (i >= 0 && i < SELEN) {
    cand_keys[i] = cc[0];
    snprintf(cand_texts[i], sizeof(cand_texts[i]), "%s", utf8);
    if (i + 1 > cand_count)
      cand_count = i + 1;
    if (tss.sel_pho && i == tss.pho_menu_idx)
      cand_highlight = i;
  }

  g_free(tt);
  g_free(selma);
  g_free(key_esc);
  g_free(ul);
  g_free(utf8);
}

void raise_tsin_selection_win()
{
  if (gwin1 && GTK_WIDGET_VISIBLE(gwin1))
    gtk_window_present(GTK_WINDOW(gwin1));
}


void getRootXY(Window win, int wx, int wy, int *tx, int *ty);
void disp_selections(int x, int y)
{
  dbg("disp_selections %d,%d\n", x, y);
  if (!gwin1)
    p_err("disp_selections !gwin1");

  int tx;

  if (y < 0) {
	 if (gcin_edit_display_ap_only()) {
		getRootXY(current_CS->client_win, current_CS->spot_location.x, current_CS->spot_location.y, &tx, &y);
	 } else
		 y = win_y + win_yl;
  }

  int win1_xl, win1_yl;
  get_win_size(gwin1, &win1_xl, &win1_yl);
  dbg("get_win_size gwin1 %d,%d\n", win1_xl, win1_yl);

  if (x < 0) {
	if (gcin_edit_display_ap_only())  
	  x = tx;
	else {  
		x = win_x + win_xl - win1_xl;
		if (x < win_x)
		x = win_x;
    }  
  }

  if (x + win1_xl > dpy_xl)
    x = dpy_xl - win1_xl;

  if (y + win1_yl > dpy_yl) {
    y = win_y - win1_yl;
	// so that it will not cover AP's text. dirty fix, need the height of text
	if (gcin_edit_display==GCIN_EDIT_DISPLAY_ON_THE_SPOT)
	  y -= 24;
  }

  if (y < 0)
    y = 0;
  dbg("x:%d,%d\n", x, y);

  gtk_window_move(GTK_WINDOW(gwin1), x, y);

  cand_visible = cand_count > 0;
  if (current_CS && current_CS->no_popup) {
    if (GTK_WIDGET_VISIBLE(gwin1))
      gtk_widget_hide(gwin1);
    return;
  }
  if (!GTK_WIDGET_VISIBLE(gwin1)) {
    gtk_widget_show(gwin1);
  }
}

void hide_selections_win()
{
//  dbg("hide_selections_win\n");
  cand_visible = FALSE;
  if (!gwin1)
    return;

  gtk_widget_hide(gwin1);
}

void disp_arrow_up()
{
  cand_flags |= 1;
  gtk_widget_show(arrow_up);
}

void disp_arrow_down()
{
  cand_flags |= 2;
  gtk_widget_show(arrow_down);
}

// Writes the current visible candidate page as "<key>\t<text>\n" lines.
int gcin_get_candidates(char *buf, int buf_size, int *highlight, int *flags)
{
  if (buf && buf_size > 0)
    buf[0] = 0;
  if (highlight)
    *highlight = -1;
  if (flags)
    *flags = 0;

  if (!cand_visible || cand_count <= 0)
    return 0;

  if (highlight)
    *highlight = cand_highlight;
  if (flags)
    *flags = cand_flags;

  int i, off = 0;
  for (i = 0; i < cand_count && off < buf_size - 1; i++) {
    int n = snprintf(buf + off, buf_size - off, "%c\t%s\n",
                     cand_keys[i] ? cand_keys[i] : ' ', cand_texts[i]);
    if (n <= 0 || off + n >= buf_size)
      break;
    off += n;
  }
  return cand_count;
}

void destroy_win1()
{
  if (!gwin1)
    return;
  gtk_widget_destroy(gwin1);
  frame=NULL;
  gwin1 = NULL;
}

void change_win1_font()
{
  int i;
  if (!frame)
    return;

  GdkColor fg;
  gdk_color_parse(gcin_win_color_fg, &fg);
#if GTK_CHECK_VERSION(2,91,6)
  GdkRGBA rgbfg;
  gchar *s;
  gdk_rgba_parse(&rgbfg, s=gdk_color_to_string(&fg));
  g_free(s);
#endif

  for(i=0; i < wselkeyN; i++) {
    set_label_font_size(labels_sele[i], gcin_font_size_tsin_presel);
    set_label_font_size(labels_seleR[i], gcin_font_size_tsin_presel);
#if !GTK_CHECK_VERSION(2,91,6)
    if (labels_sele[i])
      gtk_widget_modify_fg(labels_sele[i], GTK_STATE_NORMAL, gcin_win_color_use?&fg:NULL);
    if (labels_seleR[i])
      gtk_widget_modify_fg(labels_seleR[i], GTK_STATE_NORMAL, gcin_win_color_use?&fg:NULL);
#else
    if (labels_sele[i])
      gtk_widget_override_color(labels_sele[i], GTK_STATE_FLAG_NORMAL, gcin_win_color_use?&rgbfg:NULL);
    if (labels_seleR[i])
      gtk_widget_override_color(labels_seleR[i], GTK_STATE_FLAG_NORMAL, gcin_win_color_use?&rgbfg:NULL);
#endif
    change_win_bg(eve_sele[i]);

    if (eve_seleR[i])
      change_win_bg(eve_seleR[i]);
  }

  change_win_bg(gwin1);
}

void recreate_win1_if_nessary()
{
//  dbg("%x %x\n", current_config(), c_config);

  if (!gwin1)
    return;

  if (current_config() != c_config) {
    c_config = current_config();
//    dbg("destroy frame\n");
    bzero(labels_sele, sizeof(labels_sele));
    bzero(labels_seleR, sizeof(labels_seleR));
    bzero(eve_sele, sizeof(eve_sele));
    bzero(eve_seleR, sizeof(eve_seleR));
    gtk_widget_destroy(frame); frame = NULL;
    create_win1_gui();
  }
}


static void set_wselkey_str(char *s)
{
  if (!wselkey || strcmp(wselkey, s)) {
    if (wselkey)
      free(wselkey);
    wselkey = strdup(s);
    wselkeyN = strlen(s);
    if (wselkeyN > SELEN)   // the labels hold SELEN keys
      wselkey[wselkeyN = SELEN] = 0;
    recreate_win1_if_nessary();
    dbg("set_wselkey %s\n", s);
  }
}

#include "gtab.h"

char *ch_mode_selkey(gboolean is_gtab)
{
  dbg("ch_mode_selkey %d\n", is_gtab);
  char *s;
  if (is_gtab && cur_inmd && cur_inmd->selkey)
    s = cur_inmd->selkey;
  else
    s = pho_selkey;

  return s;
}

char *en_sel_keys(gboolean is_gtab);
void gtab_set_win1_cb(), tsin_set_win1_cb();

void set_wselkey()
{ 
  dbg("set_wselkey\n");
  gboolean is_gtab = current_method_type()==method_type_GTAB;
  char *s;
  if (tsin_pho_mode()) {
    s = ch_mode_selkey(is_gtab);
  } else
    s = en_sel_keys(is_gtab);

  if (s==NULL)
    return;

  set_wselkey_str(s);

  if (is_gtab)
    gtab_set_win1_cb();
  else
    tsin_set_win1_cb();
}
