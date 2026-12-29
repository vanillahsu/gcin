/*
	Copyright (C) 2004-2008	Edward Der-Hua Liu, Hsin-Chu, Taiwan
*/

#include <sys/stat.h>
#include <regex.h>
#include "gcin.h"
#include "gtab.h"
#include "pho.h"
#include "gcin-conf.h"
#include "gcin-endian.h"
#include "gtab-buf.h"
#include "tsin.h"
#include "gst.h"

GTAB_space_pressed_E _gtab_space_auto_first;
char **seltab;
extern gboolean test_mode;
extern char *fullchar[];
INMD *cur_inmd;
GTAB_ST ggg = {.sel1st_i=MAX_SELKEY - 1};

/* for array30-like quick code */
static char keyrow[]=
	      "qwertyuiop"
	      "asdfghjkl;"
	      "zxcvbnm,./";

gboolean gtab_phrase_on_()
{
  gboolean val = cur_inmd && cur_inmd->DefChars >500 &&
(gtab_auto_select_by_phrase==GTAB_OPTION_YES||
(gtab_auto_select_by_phrase==GTAB_OPTION_AUTO&&(cur_inmd->flag&FLAG_AUTO_SELECT_BY_PHRASE)));
return val;
}

gboolean gtab_phrase_on()
{
  gboolean val = gtab_phrase_on_();
  if (en_pre_select)
	val = TRUE;
return val;
}



gboolean gtab_pre_select_on()
{
  int val = cur_inmd &&
(gtab_pre_select==GTAB_OPTION_YES||
(gtab_pre_select==GTAB_OPTION_AUTO&&(cur_inmd->flag&FLAG_GTAB_DISP_FULL_MATCH)));

return val;
}


gboolean gtab_disp_partial_match_on()
{
  int val = cur_inmd &&
(gtab_disp_partial_match==GTAB_OPTION_YES||
(gtab_disp_partial_match==GTAB_OPTION_AUTO&&(cur_inmd->flag&FLAG_GTAB_DISP_PARTIAL_MATCH)));

return val;
}


gboolean gtab_vertical_select_on()
{
  int val = cur_inmd &&
(gtab_vertical_select==GTAB_OPTION_YES||
(gtab_vertical_select==GTAB_OPTION_AUTO&&(cur_inmd->flag&FLAG_GTAB_VERTICAL_SELECTION)));

return val;
}


gboolean gtab_press_full_auto_send_on()
{
  int val = cur_inmd &&
(gtab_press_full_auto_send==GTAB_OPTION_YES||
(gtab_press_full_auto_send==GTAB_OPTION_AUTO&&(cur_inmd->flag&FLAG_GTAB_PRESS_FULL_AUTO_SEND)));

return val;
}


gboolean gtab_unique_auto_send_on()
{
  int val = cur_inmd &&
(gtab_unique_auto_send==GTAB_OPTION_YES||
(gtab_unique_auto_send==GTAB_OPTION_AUTO&&(cur_inmd->flag&FLAG_GTAB_UNIQUE_AUTO_SEND)));

return val;
}

int key_col(char cha)
{
  char *p = strchr(keyrow, cha);
  if (!p)
    return 0;
  return (p - keyrow)%10;
}

void init_seltab(char ***p)
{
  if (!*p) {
    *p = tmalloc(char *, MAX_SELKEY);
    int i;
    for(i=0; i < MAX_SELKEY; i++)
      (*p)[i]=(char *)zmalloc(MAX_CIN_PHR);
  }
}

time_t file_mtime(char *fname)
{
  struct stat st;

  if (stat(fname, &st) < 0)
    return 0;

  return st.st_mtime;
}


// out_file holds GCIN_PATH_MAX bytes
time_t find_tab_file(char *fname, char *out_file)
{
  get_gcin_user_fname_(fname, out_file);
  time_t mtime = file_mtime(out_file);

  if (!mtime) {
    get_sys_table_file_name_(fname, out_file);
    if (!(mtime = file_mtime(out_file))) {
      dbg("init_tab:1 err open %s\n", out_file);
      return 0;
    }
  }

  return mtime;
}

// a character of the table, in CH_SZ bytes that need not end in a terminator
static gboolean utf8_ch_ok(u_char *ch)
{
  gunichar c = g_utf8_get_char_validated((char *)ch, CH_SZ);
  return c != (gunichar)-1 && c != (gunichar)-2;
}

// The rest of the code indexes with these values without checking them.
static gboolean gtab_head_ok(struct TableHead *th, gint64 file_size)
{
  // WILD_QUES and WILD_STAR, KeyS+1 and KeyS+2, must fit a signed char
  if (th->KeyS < 1 || th->KeyS > 125 || th->KeyS > (1 << th->keybits))
    return FALSE;
  if (th->MaxPress < 1 || th->MaxPress > MAX_TAB_KEY_NUM64_6 || th->DefC < 0)
    return FALSE;

  gint64 item_sz = th->MaxPress * th->keybits > 32 ? sizeof(ITEM64):sizeof(ITEM);
  gint64 need = (gint64)sizeof(*th) + th->KeyS + (gint64)th->KeyS * CH_SZ +
    (gint64)(th->KeyS + 1) * sizeof(gtab_idx1_t) + th->DefC * item_sz;  // the phrase count is optional
  return need <= file_size;
}

static gboolean gtab_tables_ok(INMD *inp, struct TableHead *th)
{
  int i;
  gtab_idx1_t prev = 0;

  for(i=0; i <= th->KeyS; i++) {
    if (inp->idx1[i] < prev || inp->idx1[i] > (gtab_idx1_t)th->DefC)
      return FALSE;
    prev = inp->idx1[i];
  }

  for(i=1; i < inp->phrnum; i++)
    if (inp->phridx[i] < inp->phridx[i-1])
      return FALSE;

  for(i=0; i < th->DefC; i++) {
    u_char *ch = tblch2(inp, i);

    if (ch[0] < 0x80) { // a phrase number
      int phrno = ((int)ch[0]<<16)|((int)ch[1]<<8)|ch[2];
      if (phrno + 1 >= inp->phrnum)
        return FALSE;
    } else
    if (!utf8_ch_ok(ch))
      return FALSE;
  }

  return TRUE;
}

void init_gtab(int inmdno)
{
  FILE *fp;
  char ttt[GCIN_PATH_MAX],uuu[GCIN_PATH_MAX];
  int i;
  INMD *inp=&inmd[inmdno];
  struct TableHead th;

  ggg.sel1st_i=MAX_SELKEY - 1;
  init_seltab(&seltab);

//  current_CS->b_half_full_char = FALSE;
  if (!inp->filename || !strcmp(inp->filename,"-")) {
//    dbg("filename is empty\n");
    return;
  }

  time_t mtime;

  if (!(mtime = find_tab_file(inp->filename, ttt)))
    return;


  char append[64], append_user[GCIN_PATH_MAX];
  snprintf(append, sizeof(append), "%s.append", inp->filename);
  get_gcin_user_fname(append, append_user);
  time_t mtime_append = file_mtime(append_user);

  if (mtime_append) {
    char append_user_gtab[GCIN_PATH_MAX];

    gcin_path_suffix(append_user_gtab, append_user, ".gtab");
    time_t mtime_append_gtab = file_mtime(append_user_gtab);

    if (mtime_append_gtab < mtime || mtime_append_gtab < mtime_append) {
      // a mistake in the user's file must not leave a dialog that blocks the daemon
      char *argv[] = {GCIN_BIN_DIR"/gtab-merge", ttt, append_user, append_user_gtab, NULL};
      gcin_spawn_wait(argv, TRUE);

      mtime_append_gtab = file_mtime(append_user_gtab);
    }

    if (mtime_append_gtab) {
      strcpy(ttt, append_user_gtab);
      mtime = mtime_append_gtab;
      free(inmd[inmdno].filename_append);
      inmd[inmdno].filename_append = strdup(append_user_gtab);
    }
  }

  if (mtime == inp->file_modify_time) {
//    dbg("unchanged\n");
//    set_gtab_input_method_name(inp->cname);
    cur_inmd=inp;

    if (gtab_space_auto_first == GTAB_space_auto_first_none)
      _gtab_space_auto_first = cur_inmd->space_style;
    else
      _gtab_space_auto_first = (GTAB_space_pressed_E)gtab_space_auto_first;

    if (gtab_phrase_on_() && _gtab_space_auto_first == GTAB_space_auto_first_any)
      _gtab_space_auto_first = GTAB_space_auto_first_nofull;

    return;    /* table is already loaded */
  }

  inp->file_modify_time = mtime;

  if ((fp=fopen(ttt, "rb"))==NULL)
    p_err("init_tab:2 err open %s", ttt);

  dbg("gtab file %s\n", ttt);

  strcpy(uuu,ttt);

  // The table may come from anywhere. Refuse a bad one, as if it had no characters,
  // so that selecting it cannot take down the input method for every application.
  gint64 file_size = 0;
  int nbuf = 0;
  long rest;

  if (fread(&th,1,sizeof(th),fp) != sizeof(th))
    goto bad_table;

  fseek(fp, 0, SEEK_END);
  file_size = ftell(fp);
  fseek(fp, sizeof(th), SEEK_SET);

  if (th.keybits<6 || th.keybits>7)
    th.keybits = 6;

  if (!gtab_head_ok(&th, file_size))
    goto bad_table;

  th.cname[sizeof(th.cname)-1] = 0;
  th.endkey[sizeof(th.endkey)-1] = 0;
  th.selkey2[sizeof(th.selkey2)-1] = 0;

  inp->keybits = th.keybits;
  dbg("keybits:%d\n", th.keybits);

#if NEED_SWAP
  swap_byte_4(&th.version);
  swap_byte_4(&th.flag);
  swap_byte_4(&th.space_style);
  swap_byte_4(&th.KeyS);
  swap_byte_4(&th.MaxPress);
  swap_byte_4(&th.M_DUP_SEL);
  swap_byte_4(&th.DefC);
#endif

  if (th.MaxPress*th.keybits > 32) {
    inp->max_keyN = 64 / th.keybits;
    inp->key64 = TRUE;
    dbg("it's a 64-bit .gtab\n");
  } else {
    inp->max_keyN = 32 / th.keybits;
  }

  free(inp->endkey);
  inp->endkey = strdup(th.endkey);

  if (th.flag & FLAG_GTAB_SYM_KBM)
    dbg("symbol kbm\n");

  if (th.flag & FLAG_PHRASE_AUTO_SKIP_ENDKEY)
    dbg("PHRASE_AUTO_SKIP_ENDKEY\n");

  if (fread(ttt, 1, th.KeyS, fp) != (size_t)th.KeyS)
    goto bad_table;
  dbg("KeyS %d\n", th.KeyS);

  if (inp->keyname)
    free(inp->keyname);
  inp->keyname = tmalloc(char, (th.KeyS + 3) * CH_SZ);
  if (fread(inp->keyname, CH_SZ, th.KeyS, fp) != (size_t)th.KeyS)
    goto bad_table;

  for(i=0; i < th.KeyS; i++)
    if (ttt[i] < 0 || !utf8_ch_ok((u_char *)&inp->keyname[i*CH_SZ]))
      goto bad_table;

  inp->WILD_QUES=th.KeyS+1;
  inp->WILD_STAR=th.KeyS+2;
  utf8cpy(&inp->keyname[inp->WILD_QUES*CH_SZ], "?");  /* for wild card */
  utf8cpy(&inp->keyname[inp->WILD_STAR*CH_SZ], "*");

  // for boshiamy
  gboolean all_full_ascii = TRUE;
  char keyname_lookup[256];

  bzero(keyname_lookup, sizeof(keyname_lookup));
  for(i=1; i < th.KeyS; i++) {
    char *keyname = &inp->keyname[i*CH_SZ];
    int len = utf8_sz(keyname);
    int j;

    if (len==1 && utf8_sz(keyname + 1)) { // array30
      all_full_ascii = FALSE;
      break;
    }

#define FULLN (127 - ' ')

    for(j=0; j < FULLN; j++)
      if (!memcmp(fullchar[j], keyname, len)) {
        break;
      }

    if (j==FULLN) {
      dbg("all_full_ascii %d\n", j);
      all_full_ascii = FALSE;
      break;
    }

    keyname_lookup[i] = ' ' + j;
  }


  if (all_full_ascii) {
    dbg("all_full_ascii\n");
    int mkeys = 1<< th.keybits;
    free(inp->keyname_lookup);
    inp->keyname_lookup = (char *)malloc(sizeof(char) * mkeys);
    memcpy(inp->keyname_lookup, keyname_lookup, mkeys);
  }

  inp->KeyS=th.KeyS;
  inp->MaxPress=th.MaxPress;
  inp->DefChars=th.DefC;
  free(inp->selkey);

  {
  // selkey2 continues selkey when it is full; neither has to end in the file
  char tt[sizeof(th.selkey) + sizeof(th.selkey2) + 1];
  bzero(tt, sizeof(tt));
  memcpy(tt, th.selkey, sizeof(th.selkey));
  if (th.selkey[sizeof(th.selkey)-1])
    memcpy(tt + sizeof(th.selkey), th.selkey2, sizeof(th.selkey2));
  tt[MAX_TABLE_SELKEY] = 0;
  inp->selkey = strdup(tt);

  dbg("selkey %s\n", inp->selkey);

  // the candidate arrays hold MAX_SELKEY entries, and pages divide by it
  int selkeyN = strlen(inp->selkey);
  if (!selkeyN)
    goto bad_table;
  inp->M_DUP_SEL = th.M_DUP_SEL < 1 || th.M_DUP_SEL > selkeyN ? selkeyN : th.M_DUP_SEL;
  }
  inp->space_style=th.space_style;
  inp->flag=th.flag;
  free(inp->cname);
  inp->cname = strdup(th.cname);

//  dbg("MaxPress:%d  M_DUP_SEL:%d\n", th.MaxPress, th.M_DUP_SEL);

  int maxv = 0;
  for(i=0;i<th.KeyS;i++)
	if (maxv < ttt[i])
		maxv = ttt[i];
  maxv++;

  free(inp->keymap);

  inp->keymap = tzmalloc(char, 128);

  if (!(th.flag & FLAG_GTAB_SYM_KBM)) {
    inp->keymap[(int)'?']=inp->WILD_QUES;
    if (!strchr(th.selkey, '*'))
      inp->keymap[(int)'*']=inp->WILD_STAR;
  }

  free(inp->keycol);
  inp->keycol=tzmalloc(char, th.KeyS+1);
  for(i=0;i<th.KeyS;i++) {
    dbg("%c", ttt[i]);
    inp->keymap[(int)ttt[i]]=i;
//    dbg("%d %d %c\n", i, inp->keymap[(int)ttt[i]], ttt[i]);
    if (!BITON(inp->flag, FLAG_KEEP_KEY_CASE))
      inp->keymap[toupper(ttt[i])]=i;
    inp->keycol[i]=key_col(ttt[i]);
  }
  dbg("\n");

  free(inp->idx1);
  inp->idx1 = tmalloc(gtab_idx1_t, th.KeyS+1);
  if (fread(inp->idx1, sizeof(gtab_idx1_t), th.KeyS+1, fp) != (size_t)(th.KeyS+1))
    goto bad_table;
#if NEED_SWAP
  for(i=0; i <= th.KeyS+1; i++)
    swap_byte_4(&inp->idx1[i]);
#endif
  /* printf("chars: %d\n",th.DefC); */
  dbg("inmdno: %d th.KeyS:%d  MaxPress:%d\n", inmdno, th.KeyS, th.MaxPress);

  if (inp->key64) {
    if (inp->tbl64) {
      dbg("free %x\n", inp->tbl64);
      free(inp->tbl64);
    }

    if ((inp->tbl64=tmalloc(ITEM64, th.DefC))==NULL) {
      p_err("malloc err");
    }

    if (fread(inp->tbl64, sizeof(ITEM64), th.DefC, fp) != (size_t)th.DefC)
      goto bad_table;
#if NEED_SWAP
    for(i=0; i < th.DefC; i++) {
      swap_byte_8(&inp->tbl64[i].key);
    }
#endif
  } else {
    if (inp->tbl) {
      dbg("free %x\n", inp->tbl);
      free(inp->tbl);
    }

    if ((inp->tbl=tmalloc(ITEM, th.DefC))==NULL) {
      p_err("malloc err");
    }

    if (fread(inp->tbl, sizeof(ITEM), th.DefC, fp) != (size_t)th.DefC)
      goto bad_table;
#if NEED_SWAP
    for(i=0; i < th.DefC; i++) {
      swap_byte_4(&inp->tbl[i].key);
    }
#endif
  }

  dbg("chars %d\n", th.DefC);

  free(inp->qkeys);
  inp->use_quick= th.qkeys.quick1[1][0][0] != 0;  // only array 30 use this
  if (inp->use_quick) {
    inp->qkeys = tmalloc(QUICK_KEYS, 1);
    memcpy(inp->qkeys, &th.qkeys, sizeof(th.qkeys));
  }

  // gcin2tab writes no phrase section for a table without phrases
  if (fread(&inp->phrnum, sizeof(int), 1, fp) != 1)
    inp->phrnum = 0;
#if NEED_SWAP
  swap_byte_4(&inp->phrnum);
#endif

  rest = file_size - ftell(fp);
  if (inp->phrnum < 0 || inp->phrnum > rest / (long)sizeof(int)) {
    inp->phrnum = 0;
    goto bad_table;
  }
  dbg("inp->phrnum: %d\n", inp->phrnum);
  free(inp->phridx);
  inp->phridx = tmalloc(int, inp->phrnum + 1);
  if (inp->phrnum && fread(inp->phridx, sizeof(int), inp->phrnum, fp) != (size_t)inp->phrnum)
    goto bad_table;
#if NEED_SWAP
    for(i=0; i < inp->phrnum; i++) {
      swap_byte_4(&inp->phridx[i]);
    }
#endif

#if 0
  for(i=0; i < inp->phrnum; i++)
    dbg("inp->phridx %d %d\n", i, inp->phridx[i]);
#endif

  if (inp->phrnum)
    nbuf = inp->phridx[inp->phrnum-1];

  rest = file_size - ftell(fp);
  if (nbuf < 0 || nbuf > rest || (inp->phrnum && inp->phridx[0] < 0))
    goto bad_table;

  free(inp->phrbuf);
  inp->phrbuf = (char *)malloc(nbuf + 1);
  if (nbuf && fread(inp->phrbuf, 1, nbuf, fp) != (size_t)nbuf)
    goto bad_table;

  if (!gtab_tables_ok(inp, &th))
    goto bad_table;

  fclose(fp);

  cur_inmd=inp;
//    reset_inp();
//  set_gtab_input_method_name(inp->cname);
//  DispInArea();

  dbg("key64: %d\n", inp->key64);

  if (gtab_space_auto_first == GTAB_space_auto_first_none)
    _gtab_space_auto_first = th.space_style;
  else
    _gtab_space_auto_first = (GTAB_space_pressed_E) gtab_space_auto_first;

  if (gtab_phrase_on_() && _gtab_space_auto_first == GTAB_space_auto_first_any)
    _gtab_space_auto_first = GTAB_space_auto_first_nofull;

  inp->last_k_bitn = (((cur_inmd->key64 ? 64:32) / inp->keybits) - 1) * inp->keybits;
  inp->kmask = (1 << th.keybits) - 1;

#if 0
  for(i='A'; i < 127; i++)
    printf("%d] %c %d\n", i, i, inp->keymap[i]);
#endif
#if 0
  for(i=0; i < Min(100,th.DefC) ; i++) {
    u_char *ch = tblch(i);
    dbg("%d] %x %c%c%c\n", i, *((int *)inp->tbl[i].key), ch[0], ch[1], ch[2]);
  }
#endif
  return;

bad_table:
  fprintf(stderr, "gcin: ignoring bad table %s\n", uuu);
  fclose(fp);
  inp->DefChars = 0;
  inp->file_modify_time = 0;
}
