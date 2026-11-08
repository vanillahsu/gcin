#include "gcin.h"
#include "gtab.h"
#include "gcin-conf.h"
#include "gcin-endian.h"
#include "pho.h"
#include "tsin.h"
#include "tsin-parse.h"
#if WIN32
#include <io.h>
#endif


// fname holds GCIN_PATH_MAX bytes
gboolean init_tsin_table_fname(INMD *p, char *fname)
{
  char fname_idx[GCIN_PATH_MAX], gtab_phrase_src[GCIN_PATH_MAX], gtabfname[GCIN_PATH_MAX];
  if (p->filename_append) {
//    dbg("filename_append %s\n",p->filename_append);
    g_strlcpy(gtabfname, p->filename_append, sizeof(gtabfname));
    gcin_path_suffix_(fname, gtabfname, ".tsin-db");
  } else
  if (p->filename) {
    get_gcin_user_fname_(p->filename, fname);
    gcin_path_suffix_(fname, fname, ".tsin-db");
    get_gcin_user_or_sys_fname(p->filename, gtabfname);
  } else {
    dbg("no file name\n");
    return FALSE;
  }

  gcin_path_suffix(fname_idx, fname, ".idx");
  gcin_path_suffix(gtab_phrase_src, fname, ".src");
//  dbg("init_tsin_table %s\n", fname);

#if UNIX
  putenv("GCIN_NO_RELOAD=");
#else
  _putenv("GCIN_NO_RELOAD=Y");
#endif

#if UNIX
  if (access(fname, W_OK) < 0 || access(fname_idx, W_OK) < 0)
#else
  if (_access(fname, 02) < 0 || _access(fname, 02) < 0)
#endif
  {
#if UNIX
    if (p->phrase_txt) {
      char phrase_txt[GCIN_PATH_MAX];
      get_gcin_user_or_sys_fname(p->phrase_txt, phrase_txt);
      unix_exec("txt2gtab-phrase", phrase_txt, gtabfname, gtab_phrase_src, NULL);     
    } else {
      unix_exec("tsin2gtab-phrase", gtabfname, gtab_phrase_src, NULL);
    }
        
    unix_exec("tsa2d32", gtab_phrase_src, fname, NULL);
#else
    if (p->phrase_txt) {
      char phrase_txt[GCIN_PATH_MAX];
      get_gcin_user_or_sys_fname(p->phrase_txt, phrase_txt);
      win32exec_va("txt2gtab-phrase", phrase_txt, gtabfname, gtab_phrase_src, NULL);
    } else {
      win32exec_va("tsin2gtab-phrase", gtabfname, gtab_phrase_src, NULL);
    }
    
    win32exec_va("tsa2d32", gtab_phrase_src, fname, NULL);
#endif
  }

  return TRUE;
}
