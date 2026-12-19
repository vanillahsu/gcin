#include "chewing.h"

// gcin-chewing funcs
static gboolean select_idx (int c);
static void prev_page (void);
static void next_page (void);
static gboolean chewing_initialize (void);
static gboolean is_empty (void);
static gboolean gcin_label_show (char *pszPho, int nPos);
static gboolean gcin_label_clear (int nCount);
static gboolean gcin_label_cand_show (char *pszWord, int nCount);
static gboolean gtk_pango_font_pixel_size_get (int *pnFontWidth, int *pnFontHeight);

static GCIN_module_main_functions g_gcinModMainFuncs;
static GtkWidget *g_pWinChewing      = NULL;
static ChewingContext *g_pChewingCtx = NULL;
static GtkWidget *g_pEvBoxChewing    = NULL;
static GtkWidget *g_pHBoxChewing     = NULL;
static SEG *g_pSeg = NULL;
static int g_nCurrentCursorPos = 0;

// FIXME: impl
static gboolean
select_idx (int c)
{
    return TRUE;
}

// FIXME: impl
static void
prev_page (void)
{
}

// FIXME: impl
static void
next_page (void)
{
}

static gboolean
gcin_label_show (char *pszPho, int nPos)
{
    if (!pszPho)
        return FALSE;

    if (nPos != g_nCurrentCursorPos) {
        gtk_label_set_text (GTK_LABEL (g_pSeg[nPos].label), pszPho);
        return TRUE;
    }

    char *esc = g_markup_escape_text (pszPho, -1);
    char *markup = g_strdup_printf ("<span background=\"%s\" foreground=\"%s\">%s</span>",
                                    *g_gcinModMainFuncs.mf_tsin_cursor_color,
                                    *g_gcinModMainFuncs.mf_gcin_win_color_fg,
                                    esc);
    gtk_label_set_markup (GTK_LABEL (g_pSeg[nPos].label), markup);
    g_free (markup);
    g_free (esc);

    return TRUE;
}

static gboolean
gcin_label_clear (int nCount)
{
    while (nCount--)
        gtk_label_set_text (GTK_LABEL (g_pSeg[nCount].label), NULL);

    return TRUE;
}

static gboolean
gtk_pango_font_pixel_size_get (int *pnFontWidth, int *pnFontHeight)
{
    PangoLayout *pPangoLayout;
    PangoContext *pPangoContext;
    PangoFontDescription *pPangoFontDesc;

    pPangoLayout = gtk_widget_create_pango_layout (g_pWinChewing, "中");
    //pPangoLayout = gtk_widget_create_pango_layout (
    //                   g_pWinChewing,
    //                   (char *)gtk_label_get_text (GTK_LABEL (g_pSeg[g_nCurrentCursorPos].label)));
    pPangoContext = gtk_widget_get_pango_context (g_pWinChewing);
    pPangoFontDesc = pango_context_get_font_description (pPangoContext);

    pango_layout_set_font_description (pPangoLayout, pPangoFontDesc);
    pango_layout_get_pixel_size (pPangoLayout, pnFontWidth, pnFontHeight);

    g_object_unref (pPangoLayout);
    return TRUE;
}

// FIXME: the pos of g_pSeg[].label is not correct
static gboolean
gcin_label_cand_show (char *pszWord, int nIdx)
{
    int nX, nY;
    int nFontWidth, nFontHeight;

    g_gcinModMainFuncs.mf_set_sele_text (nIdx,
                                         pszWord,
                                         -1);

    // find the position of the cand win
    g_gcinModMainFuncs.mf_get_widget_xy (g_pWinChewing,
                                         g_pSeg[g_nCurrentCursorPos].label,
                                         &nX, &nY);

    gtk_pango_font_pixel_size_get (&nFontWidth, &nFontHeight);
    nX += g_nCurrentCursorPos * nFontWidth;

    nY = g_gcinModMainFuncs.mf_gcin_edit_display_ap_only () ?
         *g_gcinModMainFuncs.mf_win_y :
         *g_gcinModMainFuncs.mf_win_y + *g_gcinModMainFuncs.mf_win_yl;

    g_gcinModMainFuncs.mf_disp_selections (nX, nY);

    return TRUE;
}

static gboolean
chewing_initialize (void)
{
    ChewingConfigData dummyConfig;

    // the system dictionary, and ~/.chewing or CHEWING_USER_PATH for what is learnt
    g_pChewingCtx = chewing_new ();
    if (!g_pChewingCtx)
        return FALSE;

    memset (&dummyConfig, 0x00, sizeof (ChewingConfigData));

    chewing_config_open (FALSE);

    chewing_config_load (&dummyConfig);

    chewing_config_set (g_pChewingCtx);

    chewing_config_close ();

    return TRUE;
}

static gboolean
is_empty (void)
{
    if (!g_pChewingCtx)
        return TRUE;
    return !chewing_buffer_Check (g_pChewingCtx) && !chewing_bopomofo_Check (g_pChewingCtx);
}

int
module_init_win (GCIN_module_main_functions *pFuncs)
{
    GtkWidget *pErrDialog = NULL;
    int nIdx;
    int nSegSize = 0;

    if (!pFuncs)
        return FALSE;

    g_gcinModMainFuncs = *pFuncs;

    g_gcinModMainFuncs.mf_set_tsin_pho_mode ();
    g_gcinModMainFuncs.mf_set_win1_cb ((cb_selec_by_idx_t)select_idx,
                                        prev_page,
                                        next_page);

    if (g_pWinChewing)
        return TRUE;

    if (!chewing_initialize ())
    {
        pErrDialog = gtk_message_dialog_new (NULL,
                         GTK_DIALOG_MODAL,
                         GTK_MESSAGE_ERROR,
                         GTK_BUTTONS_CLOSE,
                         "chewing init failed");
        gtk_dialog_run (GTK_DIALOG (pErrDialog));
        gtk_widget_destroy (pErrDialog);
        return FALSE;
    }

    g_pWinChewing = gtk_window_new (GTK_WINDOW_TOPLEVEL);
    gtk_window_set_has_resize_grip (GTK_WINDOW (g_pWinChewing), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(g_pWinChewing), FALSE);

    gtk_window_set_default_size (GTK_WINDOW (g_pWinChewing), 32, 12);

    gtk_widget_realize (g_pWinChewing);
    g_gcinModMainFuncs.mf_set_no_focus (g_pWinChewing);

    g_pEvBoxChewing = gtk_event_box_new ();
    gtk_event_box_set_visible_window (GTK_EVENT_BOX(g_pEvBoxChewing), FALSE);

    if (!g_pEvBoxChewing)
        return FALSE;
    gtk_container_add (GTK_CONTAINER (g_pWinChewing), g_pEvBoxChewing);

    g_pHBoxChewing = gtk_hbox_new (FALSE, 0);
    if (!g_pHBoxChewing)
        return FALSE;
    gtk_container_add (GTK_CONTAINER (g_pEvBoxChewing), g_pHBoxChewing);

    // TODO: not sure if we need the mouse CB or not...
    //        if we add the CB here, then it seems that we have to use gdk
    //        it seems not so important...? do it later
    //g_signal_connect (G_OBJECT (g_pEvBoxChewing), "button-press-event",
    //                  G_CALLBACK (mouse_button_callback), NULL);

    if (!g_pSeg)
    {
        nSegSize = sizeof (SEG) * MAX_SEG_NUM;
        g_pSeg = malloc (nSegSize);
        memset (g_pSeg, 0, nSegSize);
    }

    for (nIdx = 0; nIdx < MAX_SEG_NUM; nIdx++)
    {
        g_pSeg[nIdx].label = gtk_label_new (NULL);
        gtk_widget_show (g_pSeg[nIdx].label);
        gtk_box_pack_start (GTK_BOX (g_pHBoxChewing),
                            g_pSeg[nIdx].label,
                            FALSE,
                            FALSE,
                            0);
    }

    if (!g_gcinModMainFuncs.mf_phkbm->selkeyN)
        g_gcinModMainFuncs.mf_load_tab_pho_file();

    gtk_widget_show_all (g_pWinChewing);

    g_gcinModMainFuncs.mf_init_tsin_selection_win ();

    module_change_font_size ();

    module_hide_win ();

    return TRUE;
}

// FIXME: impl
void
module_get_win_geom (void)
{
    return;
}

int
module_reset (void)
{
    if (!g_pChewingCtx)
        return 0;
    int was = !is_empty ();
    chewing_Reset (g_pChewingCtx);
    gcin_label_clear (MAX_SEG_NUM);
    module_hide_win ();
    return was;
}

static size_t
append_utf8_clamped (char *dst, size_t dst_size, size_t off, const char *src, size_t src_len)
{
    const char *p = src, *end = src + src_len;
    while (p < end && *p) {
        const char *next = g_utf8_find_next_char (p, end);
        size_t n = next ? (size_t)(next - p) : (size_t)(end - p);
        if (off + n >= dst_size)
            break;
        memcpy (dst + off, p, n);
        off += n;
        p += n;
    }
    dst[off] = 0;
    return off;
}

int
module_get_preedit (char *pszStr, GCIN_PREEDIT_ATTR gcinPreeditAttr[],
                    int *pnCursor, int *pCompFlag)
{
    pszStr[0] = 0;
    *pnCursor = 0;
    *pCompFlag = 0;

    if (!g_pChewingCtx)
        return 0;

    const char *pszBuf  = chewing_buffer_String_static (g_pChewingCtx);
    const char *pszBopo = chewing_bopomofo_String_static (g_pChewingCtx);
    int nBufLen = g_utf8_strlen (pszBuf, -1);
    int nCursor = chewing_cursor_Current (g_pChewingCtx);

    if (nCursor < 0 || nCursor > nBufLen)
        nCursor = nBufLen;

    const char *pszSplit = g_utf8_offset_to_pointer (pszBuf, nCursor);
    size_t off = 0;
    off = append_utf8_clamped (pszStr, GCIN_PREEDIT_MAX_STR, off, pszBuf, (size_t)(pszSplit - pszBuf));
    off = append_utf8_clamped (pszStr, GCIN_PREEDIT_MAX_STR, off, pszBopo, strlen (pszBopo));
    append_utf8_clamped (pszStr, GCIN_PREEDIT_MAX_STR, off, pszSplit, strlen (pszSplit));

    int nTotalLen = g_utf8_strlen (pszStr, -1);
    if (!nTotalLen)
        return 0;

    *pnCursor = nCursor + g_utf8_strlen (pszBopo, -1);
    if (*pnCursor > nTotalLen)
        *pnCursor = nTotalLen;

    gcinPreeditAttr[0].flag = GCIN_PREEDIT_ATTR_FLAG_UNDERLINE;
    gcinPreeditAttr[0].ofs0 = 0;
    gcinPreeditAttr[0].ofs1 = nTotalLen;
    return 1;
}

// the characters of the buffer one to a label, then the bopomofo being typed
static void
show_buffer (void)
{
    const char *p = chewing_buffer_String_static (g_pChewingCtx);
    char szWord[8];
    int nIdx = 0;

    gcin_label_clear (MAX_SEG_NUM);

    for (; *p && nIdx < MAX_SEG_NUM - 1; p = g_utf8_next_char (p), nIdx++)
    {
        int nLen = g_utf8_next_char (p) - p;
        memcpy (szWord, p, nLen);
        szWord[nLen] = 0;
        gcin_label_show (szWord, nIdx);
    }

    const char *pszBopo = chewing_bopomofo_String_static (g_pChewingCtx);
    if (*pszBopo)
        gcin_label_show ((char *)pszBopo, nIdx);
}

static void
show_candidates (void)
{
    int nIdx = 0;

    g_gcinModMainFuncs.mf_clear_sele ();

    if (!chewing_cand_TotalChoice (g_pChewingCtx))
    {
        g_gcinModMainFuncs.mf_hide_selections_win ();
        return;
    }

    chewing_cand_Enumerate (g_pChewingCtx);
    while (chewing_cand_hasNext (g_pChewingCtx) && nIdx < chewing_cand_ChoicePerPage (g_pChewingCtx))
        gcin_label_cand_show ((char *)chewing_cand_String_static (g_pChewingCtx), nIdx++);
}

gboolean
module_feedkey (int nKeyVal, int nKeyState)
{
    if (!g_pChewingCtx)
        return FALSE;

    if (!g_gcinModMainFuncs.mf_tsin_pho_mode ())
        return FALSE;

    // shortcuts belong to the application
    if (nKeyState & (ControlMask | Mod1Mask))
        return FALSE;

    switch (nKeyVal)
    {
        case XK_space:
            chewing_handle_Space (g_pChewingCtx);
            break;

        case XK_Escape:
            chewing_handle_Esc (g_pChewingCtx);
            break;

        case XK_Return:
        case XK_KP_Enter:
            chewing_handle_Enter (g_pChewingCtx);
            break;

        case XK_Delete:
        case XK_KP_Delete:
            chewing_handle_Del (g_pChewingCtx);
            break;

        case XK_BackSpace:
            chewing_handle_Backspace (g_pChewingCtx);
            break;

        case XK_Up:
        case XK_KP_Up:
            chewing_handle_Up (g_pChewingCtx);
            break;

        case XK_Down:
        case XK_KP_Down:
            chewing_handle_Down (g_pChewingCtx);
            break;

        case XK_Left:
        case XK_KP_Left:
            chewing_handle_Left (g_pChewingCtx);
            break;

        case XK_Right:
        case XK_KP_Right:
            chewing_handle_Right (g_pChewingCtx);
            break;

#if 0
        case XK_Shift_L:
            chewing_handle_ShiftLeft (g_pChewingCtx);
            break;

        case XK_Shift_R:
            chewing_handle_ShiftRight (g_pChewingCtx);
            break;
#endif

        case XK_Tab:
            chewing_handle_Tab (g_pChewingCtx);
            break;

        default:
            if (nKeyVal <= 32 || nKeyVal >= 127)
                return FALSE;
            chewing_handle_Default (g_pChewingCtx, nKeyVal);
            break;
    }

    // an Enter or a Backspace with nothing being typed, for one
    if (chewing_keystroke_CheckIgnore (g_pChewingCtx))
        return FALSE;

    g_nCurrentCursorPos = chewing_cursor_Current (g_pChewingCtx);

    if (chewing_commit_Check (g_pChewingCtx))
        g_gcinModMainFuncs.mf_send_text ((char *)chewing_commit_String_static (g_pChewingCtx));

    show_buffer ();
    show_candidates ();

    if (is_empty ())
        module_hide_win ();
    else
        module_show_win ();

    return TRUE;
}

// FIXME: impl
int
module_feedkey_release (KeySym xkey, int nKbState)
{
    return 0;
}

void
module_move_win (int nX, int nY)
{
    gtk_window_get_size (GTK_WINDOW (g_pWinChewing),
                         g_gcinModMainFuncs.mf_win_xl,
                         g_gcinModMainFuncs.mf_win_yl);

    if (nX + *g_gcinModMainFuncs.mf_win_xl > *g_gcinModMainFuncs.mf_dpy_xl)
        nX = *g_gcinModMainFuncs.mf_dpy_xl - *g_gcinModMainFuncs.mf_win_xl;
    if (nX < 0)
        nX = 0;

    if (nY + *g_gcinModMainFuncs.mf_win_yl > *g_gcinModMainFuncs.mf_dpy_yl)
        nY = *g_gcinModMainFuncs.mf_dpy_yl - *g_gcinModMainFuncs.mf_win_yl;
    if (nY < 0)
        nY = 0;

    gtk_window_move (GTK_WINDOW(g_pWinChewing), nX, nY);

    *g_gcinModMainFuncs.mf_win_x = nX;
    *g_gcinModMainFuncs.mf_win_y = nY;

    g_gcinModMainFuncs.mf_move_win_sym ();
}

void
module_change_font_size (void)
{
    GdkColor colorFG;
    GtkWidget *pLabel;
    int n;

    gdk_color_parse (*g_gcinModMainFuncs.mf_gcin_win_color_fg, &colorFG);
    g_gcinModMainFuncs.mf_change_win_bg (g_pWinChewing);
    g_gcinModMainFuncs.mf_change_win_bg (g_pEvBoxChewing);

    for (n = 0; n < MAX_SEG_NUM; n++)
    {
        pLabel = g_pSeg[n].label;
        g_gcinModMainFuncs.mf_set_label_font_size (pLabel,
            *g_gcinModMainFuncs.mf_gcin_font_size);

        if (*g_gcinModMainFuncs.mf_gcin_win_color_use) {
#if !GTK_CHECK_VERSION(2,91,6)
            gtk_widget_modify_fg (pLabel, GTK_STATE_NORMAL, &colorFG);
#else
            GdkRGBA rgbfg;
            gchar *color_str = gdk_color_to_string(&colorFG);
            gdk_rgba_parse(&rgbfg, color_str);
            g_free(color_str);
            gtk_widget_override_color(pLabel, GTK_STATE_FLAG_NORMAL, &rgbfg);
#endif
        }
    }
}

void
module_show_win (void)
{
    if (g_gcinModMainFuncs.mf_gcin_edit_display_ap_only ())
        return;

    if (is_empty ())
        return;

    gtk_window_resize (GTK_WINDOW (g_pWinChewing),
                       32 * (chewing_buffer_Check (g_pChewingCtx) + 1),
                       12);
    gtk_widget_show (g_pWinChewing);

    g_gcinModMainFuncs.mf_show_win_sym ();
}

void
module_hide_win (void)
{
    gtk_widget_hide (g_pWinChewing);
    g_gcinModMainFuncs.mf_hide_selections_win ();
    g_gcinModMainFuncs.mf_hide_win_sym ();
}

// FIXME: chk
int
module_win_visible (void)
{
    return g_pWinChewing && gtk_widget_get_visible (g_pWinChewing);
}

void
module_win_geom (void)
{
    if (!g_pWinChewing)
        return;

    gtk_window_get_position(GTK_WINDOW(g_pWinChewing),
                            g_gcinModMainFuncs.mf_win_x,
                            g_gcinModMainFuncs.mf_win_y);

    g_gcinModMainFuncs.mf_get_win_size(g_pWinChewing,
                                       g_gcinModMainFuncs.mf_win_xl,
                                       g_gcinModMainFuncs.mf_win_yl);
}

int
module_flush_input (void)
{
    if (!g_pChewingCtx)
        return 0;

    // what is still being composed goes to the application as it is
    if (chewing_buffer_Check (g_pChewingCtx))
        g_gcinModMainFuncs.mf_send_text ((char *)chewing_buffer_String_static (g_pChewingCtx));

    chewing_Reset (g_pChewingCtx);
    gcin_label_clear (MAX_SEG_NUM);
    module_hide_win ();
    return 0;
}
