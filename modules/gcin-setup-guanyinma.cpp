// gcin-tools' window for 好打注音's settings. gcin-tools loads the module for
// module_setup_window_create only, so nothing here uses gmf. gcin picks up what
// is saved at the next key, when nothing is being composed.

#include <glib/gstdio.h>

#include "gcin.h"
#include "guanyinma-conf.h"

static GtkWidget *win;
static GtkWidget *opt_method, *spin_syllables;
static GtkWidget *check_learning, *check_space, *check_cursor_end, *check_return_end, *check_escape;

static void close_win()
{
  gtk_widget_destroy(win);
  win = NULL;
}

static gboolean cb_delete(GtkWidget *widget, GdkEvent *event, gpointer data)
{
  close_win();
  return TRUE;
}

static gboolean active(GtkWidget *check)
{
  return gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(check));
}

static void cb_ok(GtkWidget *widget, gpointer data)
{
  GuanyinmaConf conf;
  conf.traditional = gtk_combo_box_get_active(GTK_COMBO_BOX(opt_method)) == 1;
  conf.learning = active(check_learning);
  conf.space_opens_candidates = active(check_space);
  conf.candidate_cursor_at_end = active(check_cursor_end);
  conf.selection_returns_to_end = active(check_return_end);
  conf.clear_composing_with_escape = active(check_escape);
  conf.max_completed_syllables = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(spin_syllables));
  if (!guanyinma_conf_save(&conf)) {
    GtkWidget *dia = gtk_message_dialog_new(GTK_WINDOW(win), GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR,
      GTK_BUTTONS_OK, "%s", _(_L("無法儲存好打注音的設定")));
    gtk_dialog_run(GTK_DIALOG(dia));
    gtk_widget_destroy(dia);
    return;
  }
  close_win();
}

// The session has the database open, so the module removes it, when it sees the mark.
static void cb_clear_learning(GtkWidget *widget, gpointer data)
{
  GtkWidget *dia = gtk_message_dialog_new(GTK_WINDOW(win), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION,
    GTK_BUTTONS_OK_CANCEL, "%s", _(_L("清除好打注音記住的詞和選字？這無法復原。")));
  gint ret = gtk_dialog_run(GTK_DIALOG(dia));
  gtk_widget_destroy(dia);
  if (ret != GTK_RESPONSE_OK)
    return;

  char *path = guanyinma_home_path(GUANYINMA_RESET_LEARNING);
  char *dir = g_path_get_dirname(path);
  g_mkdir_with_parents(dir, 0700);
  g_free(dir);
  FILE *fp = fopen(path, "w");
  if (fp)
    fclose(fp);
  g_free(path);
}

static GtkWidget *add_row(GtkWidget *vbox, const char *text, GtkWidget *w)
{
  GtkWidget *hbox = gtk_hbox_new(FALSE, 0);
  gtk_box_pack_start(GTK_BOX(vbox), hbox, TRUE, TRUE, 1);
  GtkWidget *label = gtk_label_new(text);
  gtk_box_pack_start(GTK_BOX(hbox), label, TRUE, TRUE, 0);
  gtk_box_pack_start(GTK_BOX(hbox), w, FALSE, FALSE, 0);
  return w;
}

static GtkWidget *add_check(GtkWidget *vbox, const char *text, gboolean on)
{
  GtkWidget *check = gtk_check_button_new();
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(check), on);
  return add_row(vbox, text, check);
}

void module_setup_window_create()
{
  if (win) {
    gtk_window_present(GTK_WINDOW(win));
    return;
  }

  GuanyinmaConf conf;
  guanyinma_conf_load(&conf);

  win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_position(GTK_WINDOW(win), GTK_WIN_POS_MOUSE);
  gtk_window_set_has_resize_grip(GTK_WINDOW(win), FALSE);
  g_signal_connect(G_OBJECT(win), "delete_event", G_CALLBACK(cb_delete), NULL);
  gtk_window_set_title(GTK_WINDOW(win), _(_L("gcin 好打注音設定")));
  gtk_container_set_border_width(GTK_CONTAINER(win), 3);

  GtkWidget *vbox = gtk_vbox_new(FALSE, 3);
  gtk_orientable_set_orientation(GTK_ORIENTABLE(vbox), GTK_ORIENTATION_VERTICAL);
  gtk_container_add(GTK_CONTAINER(win), vbox);

  opt_method = gtk_combo_box_new_text();
  gtk_combo_box_append_text(GTK_COMBO_BOX_TEXT(opt_method), _(_L("智慧選字")));
  gtk_combo_box_append_text(GTK_COMBO_BOX_TEXT(opt_method), _(_L("逐字選字")));
  gtk_combo_box_set_active(GTK_COMBO_BOX(opt_method), conf.traditional ? 1 : 0);
  add_row(vbox, _(_L("輸入方式")), opt_method);

  check_learning = add_check(vbox, _(_L("記住我的詞和選字")), conf.learning);
  check_space = add_check(vbox, _(_L("空白鍵叫出候選字")), conf.space_opens_candidates);
  check_cursor_end = add_check(vbox, _(_L("候選字取游標前的字")), conf.candidate_cursor_at_end);
  check_return_end = add_check(vbox, _(_L("選字後游標回到最後")), conf.selection_returns_to_end);
  check_escape = add_check(vbox, _(_L("ESC 鍵清空編輯區")), conf.clear_composing_with_escape);

  GtkAdjustment *adj = (GtkAdjustment *)gtk_adjustment_new(conf.max_completed_syllables,
    GUANYINMA_SYLLABLES_MIN, GUANYINMA_SYLLABLES_MAX, 1.0, 1.0, 0.0);
  spin_syllables = gtk_spin_button_new(adj, 0, 0);
  add_row(vbox, _(_L("編輯區最多幾個字")), spin_syllables);

  GtkWidget *button_clear = gtk_button_new_with_label(_(_L("清除學習資料")));
  gtk_box_pack_start(GTK_BOX(vbox), button_clear, FALSE, FALSE, 3);
  g_signal_connect(G_OBJECT(button_clear), "clicked", G_CALLBACK(cb_clear_learning), NULL);

  GtkWidget *hbox_cancel_ok = gtk_hbox_new(FALSE, 10);
  gtk_box_pack_start(GTK_BOX(vbox), hbox_cancel_ok, FALSE, FALSE, 5);
  GtkWidget *button_cancel = gtk_button_new_from_stock(GTK_STOCK_CANCEL);
  GtkWidget *button_ok = gtk_button_new_from_stock(GTK_STOCK_OK);
  gboolean button_order;
  g_object_get(gtk_settings_get_default(), "gtk-alternative-button-order", &button_order, NULL);
  if (button_order) {
    gtk_box_pack_end(GTK_BOX(hbox_cancel_ok), button_cancel, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(hbox_cancel_ok), button_ok, TRUE, TRUE, 5);
  } else {
    gtk_box_pack_start(GTK_BOX(hbox_cancel_ok), button_cancel, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hbox_cancel_ok), button_ok, TRUE, TRUE, 5);
  }
  g_signal_connect(G_OBJECT(button_cancel), "clicked", G_CALLBACK(close_win), NULL);
  g_signal_connect(G_OBJECT(button_ok), "clicked", G_CALLBACK(cb_ok), NULL);

  gtk_widget_show_all(win);
}
