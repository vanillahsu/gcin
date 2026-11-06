#include <stdio.h>
#include "gcin.h"
#include "pho.h"

int qcmp_str(const void *aa, const void *bb)
{
  PIN_JUYIN	*a=(PIN_JUYIN *)aa, *b=(PIN_JUYIN *)bb;
  
  return strcmp(a->pinyin, b->pinyin);
}

int main(int argc, char **argv)
{
  FILE *fp;
  char *fnamein="pin-juyin.src";
  if (argc > 1)
		fnamein=argv[1];
  PIN_JUYIN pinju[1024];
  short pinjuN=0;

  bzero(pinju, sizeof(pinju));
  if ((fp=fopen(fnamein, "r"))==NULL)
    p_err("cannot open %s", fnamein);

  while (!feof(fp) && !ferror(fp)) {
    char tt[128];

    if (pinjuN >= 1024)
      p_err("%s: too many lines", fnamein);

    tt[0]=0;
    fgets(tt, sizeof(tt), fp);
    if (strlen(tt) < 3)
      break;

    if (!g_utf8_validate(tt, -1, NULL))
      p_err("%s: not UTF-8: %s", fnamein, tt);

    char pin[16], ju[128];
    bzero(pin, sizeof(pin));
    bzero(ju, sizeof(ju));
    sscanf(tt, "%15s %127s",pin, ju);
    phokey_t kk=0;
    int len = strlen(ju);
    int i=0;
    while (i<len) {
      kk |= lookup((u_char *)&ju[i]);
      i+=utf8_sz(&ju[i]);
    }

//    dbg("%s '%s' %d\n", pin, ju, kk);

    memcpy(pinju[pinjuN].pinyin, pin, sizeof(pinju[0].pinyin));
    pinju[pinjuN].key = kk;
    pinjuN++;
  }

  fclose(fp);
  dbg("zz pinjuN:%d\n", pinjuN);
  
  qsort(pinju, pinjuN, sizeof(PIN_JUYIN), qcmp_str);

  char fnameout[512];

  if (strlen(fnamein) > sizeof(fnameout) - 8)
    p_err("file name too long: %s", fnamein);

  strcpy(fnameout, fnamein);
//  "pin-juyin.xlt";
  char *p=strchr(fnameout, '.');
  if (p)
    *p=0;
  strcat(fnameout, ".xlt");

  if ((fp=fopen(fnameout, "wb"))==NULL)
    p_err("cannot create %s", fnameout);

  fwrite(&pinjuN, sizeof(pinjuN), 1, fp);
  fwrite(pinju, sizeof(PIN_JUYIN), pinjuN, fp);
  fclose(fp);

  return 0;
}
