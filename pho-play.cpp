#include "gcin.h"
#include "pho.h"
extern gboolean test_mode;
void load_tab_pho_file();

#include <signal.h>
gboolean test_mode;

int pho_play(phokey_t key)
{
  if (!phonetic_speak)
    return 0;

  static char ogg123[]="/usr/bin/ogg123";
  if (access(ogg123, R_OK)) {
    box_warn("gcin speech needs 'ogg123' in 'vorbis-tools'");
    phonetic_speak = 0;
    return 0;
  }

  if (access(GCIN_OGG_DIR, R_OK)) {
	box_warn("You have to install the speech data:'ogg.tgz'");
    phonetic_speak = 0;
    return 0;
  }

  static int pid;
  static time_t last_time;
  time_t t = time(NULL);
  if (!gcin_sound_play_overlap) {
    if (pid && t - last_time < 2)
      kill(pid, 9);
  }
  char *ph = phokey_to_str2(key, 1);

  static char tt[128];
  snprintf(tt, sizeof(tt), GCIN_OGG_DIR"/%s/%s", ph, phonetic_speak_sel);
  last_time = t;

  if (pid = fork()) {
    if (pid < 0)
      dbg("cannot fork ?");
    return 1;
  }

#if 0
  close(1);
  close(2);
#endif

  execl(ogg123, "ogg123", tt, NULL);
  exit(1);
}

void char_play(char *utf8)
{
  dbg("char_play %s\n", utf8);
  if (!phonetic_speak || !(utf8[0]&128))
    return;

  if (!ch_pho)
    load_tab_pho_file();

  phokey_t phos[16];
  int phosN = utf8_pho_keys((char *)utf8, phos);
  dbg("phosN:%d\n");
  if (!phosN)
    return;

#if 0
  int i;
  for(i=0; i < phosN; i++)
    pho_play(phos[i]);
#else
  pho_play(phos[0]);
#endif
}
