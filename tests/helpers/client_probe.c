/* Drives the client library against a server the test can stop or kill.
   usage: client_probe type | stop <pid> | kill <pid> | open */
#define UNIX 1
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "gcin-im-client.h"

static int now_ms(void)
{
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static int key(GCIN_client_handle *h, KeySym k, char *out)
{
  char *r = NULL;
  int x = gcin_im_client_forward_key_press(h, k, 0, &r);
  if (r && out)
    strcat(out, r);
  free(r);
  return x;
}

static void type_word(GCIN_client_handle *h)
{
  KeySym k[] = {'e', 'j', '/', ' ', 't', '/', '6', XK_Return};
  char out[256] = "";
  int i;
  for (i = 0; i < 8; i++)
    key(h, k[i], out);
  printf("text=%s connected=%d\n", out, h->fd > 0);
}

int main(int argc, char **argv)
{
  int me = getpid();
  GCIN_client_handle *h = gcin_im_client_open(XOpenDisplay(NULL));

  if (getpid() != me) {
    printf("copy-of-application\n");
    fflush(stdout);
    _exit(0);
  }

  if (!strcmp(argv[1], "open")) {
    printf("opened connected=%d\n", h->fd > 0);
    return 0;
  }

  gcin_im_client_focus_in(h);

  if (!strcmp(argv[1], "type")) {
    type_word(h);
    return 0;
  }

  int pid = atoi(argv[2]);
  key(h, XK_Escape, NULL);

  if (!strcmp(argv[1], "kill")) {
    kill(pid, SIGKILL);
    sleep(1);
    key(h, 'a', NULL);
    printf("survived connected=%d\n", h->fd > 0);
    return 0;
  }

  /* stop */
  kill(pid, SIGSTOP);
  int t = now_ms();
  key(h, 'a', NULL);
  printf("first_key_ms=%d\n", now_ms() - t);
  t = now_ms();
  int i;
  for (i = 0; i < 30; i++)
    key(h, 'b', NULL);
  printf("later_keys_ms=%d\n", now_ms() - t);
  fflush(stdout);
  kill(pid, SIGCONT);
  sleep(12);
  type_word(h);
  return 0;
}
