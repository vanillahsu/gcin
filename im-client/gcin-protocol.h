#include <X11/Xlib.h>
#include "../gcin-endian.h"

typedef enum {
  GCIN_req_key_press = 1,
  GCIN_req_key_release = 2,
  GCIN_req_focus_in = 4,
  GCIN_req_focus_out = 8,
  GCIN_req_set_cursor_location = 0x10,
  GCIN_req_set_flags = 0x20,
  GCIN_req_get_preedit = 0x40,
  GCIN_req_reset = 0x80,
  GCIN_req_focus_out2 = 0x100,
  GCIN_req_message = 0x200,
  GCIN_req_test_key_press = 0x400,
  GCIN_req_test_key_release = 0x800,
  GCIN_req_set_tsin_pho_mode = 0x1000,
  GCIN_req_get_candidates = 0x2000,
} GCIN_req_t;

#define GCIN_CAND_MAX_N 15
#define GCIN_CAND_MAX_STR 4096
#define GCIN_CAND_FLAG_ARROW_UP 1
#define GCIN_CAND_FLAG_ARROW_DOWN 2


typedef struct {
#if 0
    KeySym key;
#else
    u_int key;
#endif
    u_int state;
} KeyEvent;

typedef struct {
    short x, y;
} GCINpoint;


typedef struct {
  u_int req_no;  // to make the im server stateless, more is better
  u_int client_win;
  u_int flag;
  u_int input_style;
  GCINpoint spot_location;

  union {
    KeyEvent keyeve;
    char dummy[32];   // for future expansion
  };
} GCIN_req;


enum {
  GCIN_reply_key_processed = 1,
  GCIN_reply_key_state_disabled = 2,
};


typedef struct {
  u_int flag;
  u_int datalen;    // '\0' shoule be counted if data is string
} GCIN_reply;


#define __GCIN_PASSWD_N_ (31)

typedef struct GCIN_PASSWD {
  u_int seed;
  u_char passwd[__GCIN_PASSWD_N_];
} GCIN_PASSWD;

typedef struct {
  u_int ip;
  u_short port;
  GCIN_PASSWD passwd;
} Server_IP_port;

typedef struct {
  char sock_path[80];
} Server_sock_path;
void __gcin_enc_mem(u_char *p, int n, GCIN_PASSWD *passwd, u_int *seed);

#define SHARED_MEMORY 0

