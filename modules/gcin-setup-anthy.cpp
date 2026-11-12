// gcin-tools' window for Anthy's settings. gcin-tools loads the module for
// module_setup_window_create only, so nothing here uses gmf. gcin picks up what
// is saved at the next key, when nothing is being converted.

#include "gcin.h"
#include "anthy-conf.h"

static GtkWidget *win;
static GtkWidget *opt_punctuation, *opt_kana;

// in ANTHY_PUNCT_* order
static const char *const punctuation[ANTHY_PUNCT_N] = {
  "、。", "，．", "，。",
};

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

static void error_box(const char *text)
{
  GtkWidget *dia = gtk_message_dialog_new(GTK_WINDOW(win), GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR,
    GTK_BUTTONS_OK, "%s", text);
  gtk_dialog_run(GTK_DIALOG(dia));
  gtk_widget_destroy(dia);
}

static void cb_ok(GtkWidget *widget, gpointer data)
{
  AnthyConf conf;
  conf.punctuation = gtk_combo_box_get_active(GTK_COMBO_BOX(opt_punctuation));
  conf.katakana = gtk_combo_box_get_active(GTK_COMBO_BOX(opt_kana)) == 1;
  if (!anthy_conf_save(&conf)) {
    error_box(_(_L("無法儲存 Anthy 的設定")));
    return;
  }
  close_win();
}

static void cb_dictionary(GtkWidget *widget, gpointer data)
{
  if (!anthy_dictionary_tool(FALSE))
    error_box(_(_L("找不到 kasumi，請先安裝 Anthy 的字典工具 kasumi")));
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

void module_setup_window_create()
{
  if (win) {
    gtk_window_present(GTK_WINDOW(win));
    return;
  }

  AnthyConf conf;
  anthy_conf_load(&conf);

  win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_position(GTK_WINDOW(win), GTK_WIN_POS_MOUSE);
  gtk_window_set_has_resize_grip(GTK_WINDOW(win), FALSE);
  g_signal_connect(G_OBJECT(win), "delete_event", G_CALLBACK(cb_delete), NULL);
  gtk_window_set_title(GTK_WINDOW(win), _(_L("gcin 日本anthy設定")));
  gtk_container_set_border_width(GTK_CONTAINER(win), 3);

  GtkWidget *vbox = gtk_vbox_new(FALSE, 3);
  gtk_orientable_set_orientation(GTK_ORIENTABLE(vbox), GTK_ORIENTATION_VERTICAL);
  gtk_container_add(GTK_CONTAINER(win), vbox);

  opt_punctuation = gtk_combo_box_new_text();
  int i;
  for (i = 0; i < ANTHY_PUNCT_N; i++)
    gtk_combo_box_append_text(GTK_COMBO_BOX_TEXT(opt_punctuation), punctuation[i]);
  gtk_combo_box_set_active(GTK_COMBO_BOX(opt_punctuation), conf.punctuation);
  add_row(vbox, _(_L("標點 (, .)")), opt_punctuation);

  opt_kana = gtk_combo_box_new_text();
  gtk_combo_box_append_text(GTK_COMBO_BOX_TEXT(opt_kana), _(_L("平假名")));
  gtk_combo_box_append_text(GTK_COMBO_BOX_TEXT(opt_kana), _(_L("片假名")));
  gtk_combo_box_set_active(GTK_COMBO_BOX(opt_kana), conf.katakana ? 1 : 0);
  add_row(vbox, _(_L("羅馬拼音顯示為")), opt_kana);

  GtkWidget *button_dictionary = gtk_button_new_with_label(_(_L("編輯字典 (kasumi)")));
  gtk_box_pack_start(GTK_BOX(vbox), button_dictionary, FALSE, FALSE, 3);
  g_signal_connect(G_OBJECT(button_dictionary), "clicked", G_CALLBACK(cb_dictionary), NULL);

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
