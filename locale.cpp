#include "gcin.h"

#if !GCIN_IME && !TSF && !GCIN_EXIT
void utf8_big5_n(char *s, int len, char out[])
{
  out[0]=0;

  GError *err = NULL;
  gsize rn, wn;
  char *big5 = g_locale_from_utf8 (s, len, &rn, &wn, &err);

  if (err || !big5) {
    dbg("utf8_big5 convert error\n");
//    abort();
    return;
  }

  strcpy(out, big5);
  g_free(big5);
}


void utf8_big5(char *s, char out[])
{
  utf8_big5_n(s, strlen(s), out);
}
#endif


// The length of the character at s. A byte that does not start a whole
// character counts as one, so walking a string never passes its end, and
// text a user edited cannot stop the daemon. The character need not be
// followed by a terminator, as in the CH_SZ fields of the tables.
int utf8_sz(char *s)
{
  gunichar c = g_utf8_get_char_validated(s, -1);

  if (c == (gunichar)-1 || c == (gunichar)-2)
    return 1;

  return g_utf8_skip[*(guchar *)s];
}


// The length a lead byte announces, for readers that have only that byte
// yet; 1 for a byte that cannot start a character.
int utf8_lead_sz(char *s)
{
  u_char c = *(u_char *)s;

  return c < 0xc0 || c >= 0xf8 ? 1 : g_utf8_skip[c];
}

int utf8cpy(char *t, char *s)
{
  int utf8sz = utf8_sz(s);

  memcpy(t, s, utf8sz);
  t[utf8sz] = 0;
  return utf8sz;
}

// copy N utf-8 chars
void utf8cpyN(char *t, char *s, int N)
{
  int len = utf8_tlen(s, N);

  memcpy(t, s, len);

  t[len] = 0;
}


int u8cpy(char *t, char *s)
{
  int utf8sz = utf8_sz(s);
  memcpy(t, s, utf8sz);
  return utf8sz;
}

int u8cpy4(char *t, char *s)
{
  int utf8sz = utf8_sz(s);
  if (utf8sz > 4)
    utf8sz=4;
  memcpy(t, s, utf8sz);
  return utf8sz;
}

int utf8_tlen(char *s, int N)
{
  int i;
  char *p = s;

  for(i=0; i < N && *p; i++)
    p += utf8_sz(p);

  return p - s;
}

int utf8_to_big5(char *in, char *out, int outN);
void utf8_putchar_fp(FILE *fp, char *s)
{
  int i;
  int len = utf8_sz(s);
  for(i=0;i<len;i++)
    fputc(s[i], fp);
}

void utf8_dbg(char *s)
{
  int i;
  int len = utf8_sz(s);
  char tt[5];
  utf8cpy(tt, s);
  dbg("%s", tt);
}


void utf8_putchar(char *s)
{
#if WIN32
  char tt[CH_SZ+1], vv[CH_SZ+1];
  utf8cpy(tt, s);
  int len = utf8_to_big5(tt, vv, sizeof(vv));
  for(int i=0;i<len;i++)
    fputc(vv[i], stdout);
#else
	utf8_putchar_fp(stdout, s);
#endif
}

void utf8_putcharn(char *s, int n)
{
  int i, ofs;

  for(ofs=i=0; i < n && s[ofs]; i++) {
    utf8_putchar(&s[ofs]);
    ofs+= utf8_sz(&s[ofs]);
  }
}

gboolean utf8_eq(char *a, char *b)
{
  int ta = utf8_sz(a);
  int tb = utf8_sz(b);

  if (ta != tb)
    return FALSE;

  return !memcmp(a,b, ta);
}

gboolean utf8_str_eq(char *a, char *b, int len)
{
  int ta = utf8_tlen(a, len);
  int tb = utf8_tlen(b, len);

  if (ta != tb)
    return FALSE;

  return !memcmp(a, b, ta);
}

int utf8_str_N(char *str)
{
  int N=0;

  while (*str) {
    str+= utf8_sz(str);
    N++;
  }

  return N;
}

// copy at most n utf-8 chars
void utf8cpyn(char *t, char *s, int n)
{
  int tn=0;
  int i;

  for (i=0; i < n && *s; i++) {
    int sz = utf8_sz(s);

    memcpy(t+tn, s, sz);
    tn+=sz;
    s+=sz;
  }

  t[tn]=0;
}


// copy at most n bytes of whole utf-8 chars; t holds n+1
void utf8cpy_bytes(char *t, char *s, int n)
{
  int tn=0;

  while (*s) {
    int sz = utf8_sz(s);

    if (tn + sz > n)
      break;
    memcpy(t+tn, s, sz);
    tn+=sz;
    s+=sz;
  }

  t[tn]=0;
}

#if WIN32
int utf8_to_16(char *text, wchar_t *wtext, int wlen)
{
  return MultiByteToWideChar( CP_UTF8, 0, text, -1, wtext, wlen/sizeof(wchar_t)) -1;
}

int utf16_to_8(wchar_t *in, char *out, int outN)
{
  return WideCharToMultiByte( CP_UTF8, 0, in, -1, out, outN, NULL, NULL) - 1;
}

int utf8_to_big5(char *in, char *out, int outN)
{
	wchar_t tt[512];
	utf8_to_16(in, tt, sizeof(tt));
	return WideCharToMultiByte( 950, 0, tt, -1, out, outN, NULL, NULL) - 1;
}


char *__utf16_8(wchar_t *s)
{
  static char tt[512];
  utf16_to_8(s, tt, sizeof(tt));
  return tt;
}

#endif


char utf8_sigature[]="\xef\xbb\xbf";

void skip_utf8_sigature(FILE *fp)
{
  char tt[3];

  tt[0]=0;
  fread(tt, 1, 3, fp);
  if (memcmp(tt, utf8_sigature, 3)) {
    rewind(fp);
  }
}
