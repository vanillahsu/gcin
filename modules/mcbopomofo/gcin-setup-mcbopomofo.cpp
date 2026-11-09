// gcin-tools' window for McBopomofo's settings. gcin-tools loads the module for
// module_setup_window_create only, so nothing here uses gmf. gcin picks up what
// is saved at the next key, when nothing is being composed.

#include "gcin.h"
#include "mcbopomofo-conf.h"

static GtkWidget *win;
static GtkWidget *opt_ctrl_enter;

// the check buttons, in the order of McbOptions' fields
static struct {
  const char *label;
  size_t offset;
  GtkWidget *check;
} checks[] = {
  { "空白鍵叫出候選字", G_STRUCT_OFFSET(McbOptions, choose_candidate_using_space) },
  { "候選字取游標後的詞", G_STRUCT_OFFSET(McbOptions, select_phrase_after_cursor) },
  { "選字後游標移到詞後", G_STRUCT_OFFSET(McbOptions, move_cursor_after_selection) },
  { "ESC 鍵清空編輯區", G_STRUCT_OFFSET(McbOptions, esc_clears_buffer) },
  { "保留打錯的注音以便修改", G_STRUCT_OFFSET(McbOptions, keep_invalid_syllable) },
  { "Shift + 字母以小寫放進編輯區", G_STRUCT_OFFSET(McbOptions, put_lowercase_to_buffer) },
  { "半形標點", G_STRUCT_OFFSET(McbOptions, half_width_punctuation) },
  { "重複按標點鍵選下一個候選字", G_STRUCT_OFFSET(McbOptions, repeated_punctuation_selects) },
};
#define CHECKS_N (sizeof(checks) / sizeof(checks[0]))

// in MCB_CTRL_ENTER_* order
static const char *const ctrl_enter[MCB_CTRL_ENTER_N] = {
  "不使用", "注音", "HTML Ruby", "漢語拼音", "點字 (Unicode)", "點字 (ASCII)",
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

static void cb_ok(GtkWidget *widget, gpointer data)
{
  McbOptions o;
  mcb_default_options(&o);
  size_t i;
  for (i = 0; i < CHECKS_N; i++)
    G_STRUCT_MEMBER(int, &o, checks[i].offset) = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(checks[i].check));
  o.ctrl_enter = gtk_combo_box_get_active(GTK_COMBO_BOX(opt_ctrl_enter));
  if (!mcbopomofo_conf_save(&o)) {
    GtkWidget *dia = gtk_message_dialog_new(GTK_WINDOW(win), GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR,
      GTK_BUTTONS_OK, "%s", _(_L("無法儲存小麥注音的設定")));
    gtk_dialog_run(GTK_DIALOG(dia));
    gtk_widget_destroy(dia);
    return;
  }
  close_win();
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

  McbOptions o;
  mcbopomofo_conf_load(&o);

  win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_position(GTK_WINDOW(win), GTK_WIN_POS_MOUSE);
  gtk_window_set_has_resize_grip(GTK_WINDOW(win), FALSE);
  g_signal_connect(G_OBJECT(win), "delete_event", G_CALLBACK(cb_delete), NULL);
  gtk_window_set_title(GTK_WINDOW(win), _(_L("gcin 小麥注音設定")));
  gtk_container_set_border_width(GTK_CONTAINER(win), 3);

  GtkWidget *vbox = gtk_vbox_new(FALSE, 3);
  gtk_orientable_set_orientation(GTK_ORIENTABLE(vbox), GTK_ORIENTATION_VERTICAL);
  gtk_container_add(GTK_CONTAINER(win), vbox);

  size_t i;
  for (i = 0; i < CHECKS_N; i++) {
    checks[i].check = gtk_check_button_new();
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(checks[i].check), G_STRUCT_MEMBER(int, &o, checks[i].offset));
    add_row(vbox, _(checks[i].label), checks[i].check);
  }

  opt_ctrl_enter = gtk_combo_box_new_text();
  for (i = 0; i < MCB_CTRL_ENTER_N; i++)
    gtk_combo_box_append_text(GTK_COMBO_BOX_TEXT(opt_ctrl_enter), _(ctrl_enter[i]));
  gtk_combo_box_set_active(GTK_COMBO_BOX(opt_ctrl_enter), o.ctrl_enter);
  add_row(vbox, _(_L("Ctrl + Enter 送出")), opt_ctrl_enter);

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
