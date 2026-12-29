#include "gcin.h"
#include "pho.h"
#include <sys/stat.h>
#include <stdlib.h>


char phofname[GCIN_PATH_MAX]="";
extern char *TableDir;
u_short idxnum_pho;
PHO_IDX *idx_pho;
int ch_pho_ofs;
PHO_ITEM *ch_pho;
int ch_phoN;
char *pho_phrase_area;
int pho_phrase_area_sz;
static char pho_normal_tab[]="pho.tab2";
static char pho_huge_tab[]="pho-huge.tab2";
static char s_pho_normal_tab[]="s-pho.tab2";
static char s_pho_huge_tab[]="s-pho-huge.tab2";
void update_table_file(char *name, int version);
extern gboolean is_chs;

// Lookups index these tables without further checks.
static gboolean pho_file_ok(char *fname)
{
  gchar *buf = NULL;
  gsize size = 0;
  gboolean ok = FALSE;

  if (!g_file_get_contents(fname, &buf, &size, NULL))
    return FALSE;

  u_short idxN;
  int itemN, areaN;
  const gsize head = 2 * sizeof(u_short) + 2 * sizeof(int);

  if (size < head)
    goto done;

  memcpy(&idxN, buf + sizeof(u_short), sizeof(idxN));
  memcpy(&itemN, buf + 2 * sizeof(u_short), sizeof(itemN));
  memcpy(&areaN, buf + 2 * sizeof(u_short) + sizeof(int), sizeof(areaN));

  if (!idxN || itemN < 0 || areaN < 0)
    goto done;
  if ((gint64)size < (gint64)head + (gint64)idxN * (gint64)sizeof(PHO_IDX) + (gint64)itemN * (gint64)sizeof(PHO_ITEM) + (gint64)areaN)
    goto done;

  {
    char *area = buf + head + idxN * sizeof(PHO_IDX) + itemN * sizeof(PHO_ITEM);
    if (areaN && area[areaN-1])
      goto done;

    int i;
    for(i=0; i < idxN; i++) {
      PHO_IDX idx;
      memcpy(&idx, buf + head + i * sizeof(PHO_IDX), sizeof(idx));
      if (idx.start > itemN)
        goto done;
    }

    for(i=0; i < itemN; i++) {
      PHO_ITEM item;
      memcpy(&item, buf + head + idxN * sizeof(PHO_IDX) + i * sizeof(PHO_ITEM), sizeof(item));
      u_char *p = (u_char *)item.ch;

      if (*p == PHO_PHRASE_ESCAPE) {
        if ((p[1] | p[2]<<8 | p[3]<<16) >= areaN)
          goto done;
      } else
      if (*p >= 0x80 && (*p & 0xe0)!=0xc0 && (*p & 0xf0)!=0xe0 && (*p & 0xf8)!=0xf0)
        goto done;
    }
  }

  ok = TRUE;

done:
  g_free(buf);
  return ok;
}

void pho_load()
{
  char *pho_tab;

  if (is_chs) {
    pho_tab = phonetic_huge_tab ? s_pho_huge_tab:s_pho_normal_tab;
  } else
    pho_tab = phonetic_huge_tab ? pho_huge_tab:pho_normal_tab;

  if (!getenv("GCIN_TABLE_DIR") && phonetic_char_dynamic_sequence) {
    get_gcin_user_fname(pho_tab, phofname);

    // A bad copy would stop every use of phonetic input until it is removed.
    // Keep it for the user; the system's table is copied in below.
    if (!access(phofname, R_OK) && !pho_file_ok(phofname)) {
      char bad[GCIN_PATH_MAX];
      gcin_path_suffix(bad, phofname, ".corrupt");
      fprintf(stderr, "gcin: %s is corrupt, moving it to %s\n", phofname, bad);
      rename(phofname, bad);
    }

    if (access(phofname, W_OK) < 0){
      char sys_file[GCIN_PATH_MAX];

      get_sys_table_file_name(pho_tab, sys_file);
      gcin_copy_file(sys_file, phofname);
    }
  } else {
    get_sys_table_file_name(pho_tab, phofname);
    dbg("use system's pho, no dynamic adj\n");
  }

  update_table_file(pho_tab, 4);

  if (!pho_file_ok(phofname))
    p_err("phonetic table %s is missing or corrupt", phofname);

  FILE *fr;

  if ((fr=fopen(phofname,"rb"))==NULL) {
//	char cwd[256];
//	dbg("cwd %s\n", getcwd(cwd, sizeof(cwd)));
    p_err("err fopen %s:%s\n", phofname, sys_err_strA());
  }

  if (fread(&idxnum_pho, sizeof(u_short), 1, fr) != 1 ||
      fread(&idxnum_pho, sizeof(u_short), 1, fr) != 1 ||
      fread(&ch_phoN, sizeof(int), 1, fr) != 1 ||
      fread(&pho_phrase_area_sz, sizeof(pho_phrase_area_sz), 1, fr) != 1) {
    fclose(fr);
    p_err("corrupt phonetic table %s", phofname);
  }

  if (idx_pho)
    free(idx_pho);
  idx_pho = tmalloc(PHO_IDX, idxnum_pho + 1);
  if (fread(idx_pho, sizeof(PHO_IDX), idxnum_pho, fr) != (size_t)idxnum_pho) {
    fclose(fr);
    p_err("corrupt phonetic table %s", phofname);
  }
  dbg("idxnum_pho:%d ch_phoN:%d pho_phrase_area_sz:%d\n", idxnum_pho, ch_phoN, pho_phrase_area_sz);

  ch_pho_ofs = ftell(fr);

  if (ch_pho)
    free(ch_pho);

  if (!(ch_pho=tmalloc(PHO_ITEM, ch_phoN)))
    p_err("malloc error");

  if (fread(ch_pho, sizeof(PHO_ITEM), ch_phoN, fr) != (size_t)ch_phoN) {
    fclose(fr);
    p_err("corrupt phonetic table %s", phofname);
  }
//  dbg("ch_phoN:%d  %d\n", ch_phoN, idxnum_pho);
  if (pho_phrase_area) {
    free(pho_phrase_area);
    pho_phrase_area = NULL;
  }
  if (pho_phrase_area_sz) {
    pho_phrase_area = tmalloc(char, pho_phrase_area_sz);
    if (fread(pho_phrase_area, 1, pho_phrase_area_sz, fr) != (size_t)pho_phrase_area_sz) {
      fclose(fr);
      p_err("corrupt phonetic table %s", phofname);
    }
#if 0
    dbg("pho_phrase loaded %d\n", pho_phrase_area_sz);
    int i;
    for(i=0; i <pho_phrase_area_sz; i+=strlen(pho_phrase_area+i)+1) {
      dbg("  %s\n", pho_phrase_area+i);
    }
#endif
  }

  fclose(fr);

  idx_pho[idxnum_pho].key=0xffff;
  idx_pho[idxnum_pho].start=ch_phoN;

#if 0
  int i;
  for(i=0; i <ch_phoN; i++) {
    char tt[5];

    utf8cpy(tt, ch_pho[i].ch);
    dbg("oooo %s\n", tt);
  }
#endif
}


char *pho_idx_str2(int idx, int *is_phrase)
{
  static char tt[CH_SZ+1];
  tt[0]=0;
  if (idx>=ch_phoN)
	  return tt;
  unsigned char *p = (u_char *)ch_pho[idx].ch;

  if (*p==PHO_PHRASE_ESCAPE) {
    p++;
    int ofs = (*p) | *(p+1)<<8 | *(p+2)<<16;

//    dbg("idx:%d ofs:%d %s\n", idx, ofs, pho_phrase_area+ofs);
    *is_phrase = TRUE;
    return pho_phrase_area+ofs;
  } else {
    *is_phrase = FALSE;
    utf8cpy(tt, (char *)p);
    return tt;
  }
}

char *pho_idx_str(int idx)
{
  int is_phrase;
  return pho_idx_str2(idx, &is_phrase);
}

int pho_idx_use_count(int idx)
{
  return ch_pho[idx].count;
}

void free_pho_mem()
{
  if (ch_pho) {
    free(ch_pho);
    ch_pho = NULL;
  }  
}

typedef struct {
  phokey_t key;
  short count;
} PH_COUNT;

static int qcmp_pho_count(const void *aa, const void *bb)
{
  PH_COUNT *a = (PH_COUNT *)aa;
  PH_COUNT *b = (PH_COUNT *)bb;

  return b->count - a->count;
}


int utf8_pho_keys(char *utf8, phokey_t *phkeys)
{
  int i;
  int ofs=0;
  int phkeysN=0;
  PH_COUNT phcou[256];

  do {
    for(; ofs < ch_phoN; ofs++)
      if (utf8_eq(utf8, pho_idx_str(ofs)))
        break;

    if (ofs==ch_phoN)
      goto ret;

    for(i=0; i < idxnum_pho; i++) {
      if (idx_pho[i].start<= ofs && ofs < idx_pho[i+1].start) {
//        dbg("ofs:%d %d  %d %d\n", ofs, i, idx_pho[i].start, idx_pho[i+1].start);
        phcou[phkeysN].count = ch_pho[ofs].count;
        phcou[phkeysN++].key = idx_pho[i].key;
        break;
      }
    }

    ofs++;
  } while (ofs < ch_phoN);

ret:

#if 0
    utf8_putchar(utf8);
    dbg("n %d\n", phkeysN);
#endif
  qsort(phcou, phkeysN, sizeof(PH_COUNT), qcmp_pho_count);

  for(i=0; i < phkeysN; i++)
    phkeys[i] = phcou[i].key;

  return phkeysN;
}

char *phokey_to_str2(phokey_t kk, int last_number)
{
  u_int k1,k2,k3,k4;
  static char phchars[PHO_CHAR_LEN * 4 + 1];
  int phcharsN=0;

  phokey_t okk = kk;
  k4=(kk&7);
  kk>>=3;
  k3=(kk&15) * PHO_CHAR_LEN;
  kk>>=4;
  k2=(kk&3) * PHO_CHAR_LEN;
  kk>>=2;
  k1=(kk&31) * PHO_CHAR_LEN;

  if (k1==BACK_QUOTE_NO * PHO_CHAR_LEN) {
    strcpy(phchars, _(_L("、")));
    int len=strlen(phchars);
    phchars[len++]=okk & 0x7f;
    phchars[len]=0;
    return phchars;
  }

  // not every key is a real syllable: a phrase can hold a symbol's key
  if (k1 && k1 < strlen(pho_chars[0])) {
    phcharsN+=u8cpy(phchars, &pho_chars[0][k1]);
  }

  if (k2 && k2 < strlen(pho_chars[1])) {
    phcharsN+=u8cpy(&phchars[phcharsN], &pho_chars[1][k2]);
  }

  if (k3 && k3 < strlen(pho_chars[2]))  {
    phcharsN+=u8cpy(&phchars[phcharsN], &pho_chars[2][k3]);
  }

  if (k4) {
//    dbg("k4 %d\n", k4);
    if (last_number)
      phchars[phcharsN++] = k4 + '0';
    else
    if (k4 * PHO_CHAR_LEN < strlen(pho_chars[3]))
      phcharsN+=u8cpy(&phchars[phcharsN], &pho_chars[3][k4 * PHO_CHAR_LEN]);
  }

  phchars[phcharsN] = 0;

  return phchars;
}


char *phokey_to_str(phokey_t kk)
{
  return phokey_to_str2(kk, 0);
}

void str_to_all_phokey_chars(char *u8_str, GString *out)
{
  while (*u8_str) {
    phokey_t phos[32];

    int n=utf8_pho_keys(u8_str, phos);
#if 0
    utf8_putchar(u8_str);
    dbg("n %d\n", n);
#endif
    int i;
    for(i=0; i < n; i++) {
      g_string_append(out, phokey_to_str(phos[i]));
      if (i < n -1)
        g_string_append(out, " ");
    }

    u8_str+=utf8_sz(u8_str);

    if (*u8_str)
      g_string_append(out, " | ");
  }
}
